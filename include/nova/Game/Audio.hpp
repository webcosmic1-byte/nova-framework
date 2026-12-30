#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include <nova/Game/Vec3.hpp>

namespace nova {

// ============================================================
//  nova::Audio — SOFTWARE audio (koi OS audio device nahi)
//
//  Sab kuch samples par chalta hai — buffer banao, mix karo, jo chaaho
//  karo (file par likho, test me check karo, apne device par bhejo).
//  Koi external library nahi, koi audio API nahi, sirf C++17.
//
//      nova::AudioClip clip = nova::AudioClip::tone(440.0f, 0.5f);
//
//      nova::AudioMixer mixer;                 // 44100 Hz stereo out
//      mixer.play(clip, 0.8f, 0.0f, false);    // volume, pan, loop
//      mixer.playAt(clip, nova::Vec3(3, 0, 0));// 3D position
//      mixer.setListenerPosition(nova::Vec3(0, 0, 0));
//      mixer.update3D();
//
//      std::vector<float> out;
//      mixer.mix(out, 512);                    // interleaved L,R (512 frames)
//
//  Format support:
//   * WAV (RIFF/WAVE) PCM decode — 8-bit unsigned, 16/24/32-bit signed,
//     mono + stereo. `AudioLoader::loadWav(bytes, clip)` /
//     `loadWavFile(path, clip)`, fail par `lastError()`.
//   * `AudioLoader::writeWav(clip, bytes)` — 16-bit PCM WAV likhta hai
//     (test / export ke liye).
//   * OGG aur MP3 decode NAHI hote — unke liye decoder library chahiye
//     hoti hai, aur Nova me koi external library nahi hai. API pluggable
//     hai: `AudioClip` bas float samples hai, isliye koi bhi decoder (ya
//     apna codec) samples bhar ke clip bana sakta hai, mixer ko farq nahi.
//   * Sample rate badal sakta hai — mixer linear interpolation se resample
//     karta hai (neeche detail me).
//
//  Sab deterministic hai: same input -> same output bytes, isliye test me
//  sample values seedha check hote hain.
// ============================================================

// ---- ek sound clip: float PCM samples, interleaved ----
// mono   -> samples = [f0, f1, f2 ...]
// stereo -> samples = [L0, R0, L1, R1 ...]
// values -1.0 .. +1.0
struct AudioClip {
    std::vector<float> samples;
    int sampleRate = 0;
    int channels = 1;

    AudioClip() = default;
    AudioClip(std::vector<float> data, int rate, int channelCount = 1);

    int frameCount() const;        // samples / channels
    bool valid() const;            // rate > 0, channels 1 ya 2, samples theek
    bool stereo() const { return channels == 2; }
    float duration() const;        // seconds = frames / sampleRate

    float sample(int frame, int channel) const;                 // out of range -> 0
    void setSample(int frame, int channel, float value);        // out of range -> ignore

    // ---- banane ke helpers ----
    static AudioClip fromSamples(std::vector<float> data, int rate, int channelCount = 1);
    static AudioClip silence(float seconds, int rate = 44100, int channelCount = 1);
    static AudioClip tone(float frequency, float seconds, int rate = 44100, float amplitude = 0.5f);

    // linear interpolation se naye sample rate par (channel count wahi)
    AudioClip resampled(int newSampleRate) const;
};

// "Sound" bhi wahi cheez hai
using Sound = AudioClip;

// ---- WAV decode / encode ----
// Har call ka result bool hai; fail par `lastError()` me wajah, aur `out`
// (load me) chhua bhi nahi jaata — purana clip safe rehta hai.
class AudioLoader {
public:
    // RIFF/WAVE PCM bytes -> clip
    bool loadWav(const std::vector<std::uint8_t>& bytes, AudioClip& out);
    bool loadWavFile(const std::string& path, AudioClip& out);

    // clip -> 16-bit PCM WAV bytes (samples [-1,1] clamp hote hain)
    bool writeWav(const AudioClip& clip, std::vector<std::uint8_t>& out);
    bool writeWavFile(const AudioClip& clip, const std::string& path);

    const std::string& lastError() const { return lastError_; }
    void clearError() { lastError_.clear(); }

    static constexpr int kWavBits = 16;

private:
    bool fail(const std::string& message);

    std::string lastError_;
};

// ---- ek awaaz (voice) mixer ke andar ----
struct AudioVoice {
    int id = 0;
    std::shared_ptr<const AudioClip> clip;
    float volume = 1.0f;        // abhi jo volume lag raha hai (spatial me update3D se)
    float baseVolume = 1.0f;    // play ke waqt diya volume (attenuation isi par lagta hai)
    float pan = 0.0f;           // -1 = poora left, 0 = beech, +1 = poora right
    bool loop = false;
    bool spatial = false;       // playAt() se bana voice
    Vec3 position;              // 3D source ki jagah (spatial only)
    float minDistance = 1.0f;
    float maxDistance = 50.0f;
    double cursor = 0.0;        // clip me frame position (clip ke frames me)
    bool finished = false;
};

// sunne wala (listener) — position + right vector (kaunsi taraf "right" hai)
struct AudioListener {
    Vec3 position = Vec3::zero();
    Vec3 right = Vec3::right();
};

// ============================================================
//  nova::AudioMixer — voices ko stereo buffer me mix karta hai
//
//  * output interleaved stereo hai: out[0] = L, out[1] = R, out[2] = L ...
//  * `mix()` buffer ko OVERWRITE karta hai (pehle zero, phir sab voices).
//    Aakhir me [-1, 1] par clamp hota hai.
//  * pan EQUAL-POWER hai: left = cos(a), right = sin(a) jahan
//    a = (pan + 1) * pi / 4. Beech (pan = 0) par dono 0.7071, poora left
//    par (1, 0), poora right par (0, 1).
//  * clip ka sampleRate mixer se alag ho sakta hai — mixer linear
//    interpolation se resample karta hai (step = clipRate / mixerRate
//    output frames ke hisaab se). Koi error nahi, koi restriction nahi.
//  * jo voice khatam ho gayi wo mix ke ant me list se hat jaati hai.
//  * `play()`/`playAt()` clip ki COPY rakhta hai (shared_ptr), isliye
//    original clip variable mar bhi jaye to voice chalta rehta hai.
// ============================================================
class AudioMixer {
public:
    static constexpr int kDefaultSampleRate = 44100;
    static constexpr int kInvalidVoice = 0;

    explicit AudioMixer(int sampleRate = kDefaultSampleRate);

    int sampleRate() const { return sampleRate_; }
    void setSampleRate(int rate);          // <= 0 par ignore

    // ---- voices ----
    // invalid clip -> kInvalidVoice (kuch add nahi hota)
    int play(const AudioClip& clip, float volume = 1.0f, float pan = 0.0f, bool loop = false);

    // 3D: position se volume (distance attenuation) + pan (listener ke right
    // vector se) nikalta hai. minDistance ke andar poora volume, maxDistance
    // par 0 (linear falloff).
    int playAt(const AudioClip& clip, const Vec3& position, float volume = 1.0f,
               bool loop = false, float minDistance = 1.0f, float maxDistance = 50.0f);

    bool stop(int id);
    void stopAll();

    bool setVoiceVolume(int id, float volume);
    bool setVoicePan(int id, float pan);
    bool setVoicePosition(int id, const Vec3& position);   // spatial voice ko hilaao

    // ---- master ----
    void setMasterVolume(float volume);    // 0..1 (clamp)
    float masterVolume() const { return masterVolume_; }

    // ---- listener (3D) ----
    void setListenerPosition(const Vec3& position);
    void setListenerRight(const Vec3& right);              // zero vector -> ignore
    void setListenerOrientation(const Vec3& position, const Vec3& right);
    const AudioListener& listener() const { return listener_; }

    // saare spatial voices ka volume + pan dobara nikaalo (listener / source
    // hilne ke baad call karo)
    void update3D();

    // ---- info ----
    int activeVoices() const;
    // deque hai, isliye voices() / findVoice() ka reference voice add/remove
    // hone par bhi stable rehta hai (vector me realloc ho jaata tha)
    const std::deque<AudioVoice>& voices() const { return voices_; }
    const AudioVoice* findVoice(int id) const;

    // ---- mix ----
    // out: kam se kam frames*2 float ka buffer (interleaved L,R)
    void mix(float* out, int frames);
    // vector ko frames*2 par resize karke mix karta hai
    void mix(std::vector<float>& out, int frames);

    // ---- 3D ke pure helpers (test / apna hisaab) ----
    // distance <= minDistance -> 1, distance >= maxDistance -> 0, beech me linear
    static float distanceAttenuation(float distance, float minDistance, float maxDistance);
    // source - listener ko listener ke right par project karke pan (-1..+1)
    static float panFromDirection(const Vec3& source, const Vec3& listenerPosition,
                                  const Vec3& listenerRight);
    // equal-power: left = cos(a), right = sin(a), a = (pan+1)*pi/4
    static void equalPowerGains(float pan, float& left, float& right);

private:
    AudioVoice* findMutable(int id);

    int sampleRate_ = kDefaultSampleRate;
    float masterVolume_ = 1.0f;
    int nextId_ = 1;
    AudioListener listener_;
    std::deque<AudioVoice> voices_;
};

} // namespace nova
