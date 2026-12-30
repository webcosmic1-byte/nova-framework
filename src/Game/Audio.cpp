// ============================================================
//  nova::Audio — software mixer + WAV codec (koi OS audio device nahi)
//
//  Yahan teen hisse hain:
//   1. AudioClip  — float PCM samples (mono / stereo) + helpers
//   2. AudioLoader — RIFF/WAVE PCM decode (8/16/24/32-bit) + 16-bit encode
//   3. AudioMixer — voices, volume, equal-power pan, loop, 3D attenuation
//
//  Koi external library nahi, sirf C++17. Deterministic: same input ->
//  same output bytes.
// ============================================================

#include <nova/Game/Audio.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>

namespace nova {

namespace {

constexpr float kPi = 3.14159265358979323846f;

std::uint16_t readU16(const std::uint8_t* p)
{
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[0]) |
                                      (static_cast<std::uint16_t>(p[1]) << 8));
}

std::uint32_t readU32(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

void pushU16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
}

void pushU32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
}

void pushTag(std::vector<std::uint8_t>& out, const char* tag)
{
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(tag[i]));
}

float clampFloat(float value, float low, float high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

} // namespace

// ============================================================
//  AudioClip
// ============================================================

AudioClip::AudioClip(std::vector<float> data, int rate, int channelCount)
    : samples(std::move(data)), sampleRate(rate), channels(channelCount < 1 ? 1 : channelCount)
{
}

int AudioClip::frameCount() const
{
    if (channels <= 0) return 0;
    return static_cast<int>(samples.size() / static_cast<std::size_t>(channels));
}

bool AudioClip::valid() const
{
    if (sampleRate <= 0) return false;
    if (channels != 1 && channels != 2) return false;
    if (samples.empty()) return false;
    return samples.size() % static_cast<std::size_t>(channels) == 0;
}

float AudioClip::duration() const
{
    if (sampleRate <= 0) return 0.0f;
    return static_cast<float>(frameCount()) / static_cast<float>(sampleRate);
}

float AudioClip::sample(int frame, int channel) const
{
    if (channel < 0 || channel >= channels) return 0.0f;
    if (frame < 0 || frame >= frameCount()) return 0.0f;
    return samples[static_cast<std::size_t>(frame) * static_cast<std::size_t>(channels) +
                   static_cast<std::size_t>(channel)];
}

void AudioClip::setSample(int frame, int channel, float value)
{
    if (channel < 0 || channel >= channels) return;
    if (frame < 0 || frame >= frameCount()) return;
    samples[static_cast<std::size_t>(frame) * static_cast<std::size_t>(channels) +
            static_cast<std::size_t>(channel)] = value;
}

AudioClip AudioClip::fromSamples(std::vector<float> data, int rate, int channelCount)
{
    return AudioClip(std::move(data), rate, channelCount);
}

AudioClip AudioClip::silence(float seconds, int rate, int channelCount)
{
    AudioClip clip;
    clip.sampleRate = rate;
    clip.channels = channelCount < 1 ? 1 : channelCount;
    if (rate <= 0 || seconds <= 0.0f) return clip;

    int frames = static_cast<int>(std::lround(seconds * static_cast<float>(rate)));
    if (frames < 1) frames = 1;
    clip.samples.assign(static_cast<std::size_t>(frames) * static_cast<std::size_t>(clip.channels),
                        0.0f);
    return clip;
}

AudioClip AudioClip::tone(float frequency, float seconds, int rate, float amplitude)
{
    AudioClip clip;
    clip.sampleRate = rate;
    clip.channels = 1;
    if (rate <= 0 || seconds <= 0.0f) return clip;

    int frames = static_cast<int>(std::lround(seconds * static_cast<float>(rate)));
    if (frames < 1) frames = 1;
    clip.samples.resize(static_cast<std::size_t>(frames));
    const float twoPiF = 2.0f * kPi * frequency;
    for (int i = 0; i < frames; ++i) {
        clip.samples[static_cast<std::size_t>(i)] =
            amplitude * std::sin(twoPiF * static_cast<float>(i) / static_cast<float>(rate));
    }
    return clip;
}

AudioClip AudioClip::resampled(int newSampleRate) const
{
    if (!valid() || newSampleRate <= 0 || newSampleRate == sampleRate) return *this;

    const int frames = frameCount();
    const double ratio = static_cast<double>(newSampleRate) / static_cast<double>(sampleRate);
    int newFrames = static_cast<int>(std::lround(static_cast<double>(frames) * ratio));
    if (newFrames < 1) newFrames = 1;

    AudioClip out;
    out.sampleRate = newSampleRate;
    out.channels = channels;
    out.samples.resize(static_cast<std::size_t>(newFrames) * static_cast<std::size_t>(channels));

    for (int i = 0; i < newFrames; ++i) {
        const double source = static_cast<double>(i) / ratio;
        int f0 = static_cast<int>(source);
        if (f0 < 0) f0 = 0;
        if (f0 >= frames) f0 = frames - 1;
        const int f1 = (f0 + 1 < frames) ? f0 + 1 : f0;
        const float t = static_cast<float>(source - static_cast<double>(f0));
        for (int ch = 0; ch < channels; ++ch) {
            const float s0 = sample(f0, ch);
            const float s1 = sample(f1, ch);
            out.samples[static_cast<std::size_t>(i) * static_cast<std::size_t>(channels) +
                        static_cast<std::size_t>(ch)] = s0 + (s1 - s0) * t;
        }
    }
    return out;
}

// ============================================================
//  AudioLoader — WAV decode / encode
// ============================================================

bool AudioLoader::fail(const std::string& message)
{
    lastError_ = message;
    return false;
}

bool AudioLoader::loadWav(const std::vector<std::uint8_t>& bytes, AudioClip& out)
{
    clearError();

    if (bytes.size() < 12) return fail("wav: data bahut chhota hai (12 bytes se kam)");
    if (bytes[0] != 'R' || bytes[1] != 'I' || bytes[2] != 'F' || bytes[3] != 'F')
        return fail("wav: RIFF magic nahi mila");
    if (bytes[8] != 'W' || bytes[9] != 'A' || bytes[10] != 'V' || bytes[11] != 'E')
        return fail("wav: WAVE magic nahi mila");

    bool haveFormat = false;
    bool haveData = false;
    std::uint16_t formatTag = 0;
    std::uint16_t channels = 0;
    std::uint16_t bitsPerSample = 0;
    std::uint32_t sampleRate = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;

    std::size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        const std::uint8_t* header = bytes.data() + pos;
        std::uint32_t chunkSize = readU32(header + 4);
        const std::size_t body = pos + 8;

        // file chhoti hai / chunk ka size galat hai -> jo hai usi tak clamp
        const std::size_t remaining = bytes.size() - body;
        if (chunkSize > remaining) chunkSize = static_cast<std::uint32_t>(remaining);

        const bool isFormat = header[0] == 'f' && header[1] == 'm' && header[2] == 't' &&
                              header[3] == ' ';
        const bool isData = header[0] == 'd' && header[1] == 'a' && header[2] == 't' &&
                            header[3] == 'a';

        if (isFormat) {
            if (chunkSize < 16) return fail("wav: fmt chunk 16 bytes se chhota hai");
            const std::uint8_t* p = bytes.data() + body;
            formatTag = readU16(p + 0);
            channels = readU16(p + 2);
            sampleRate = readU32(p + 4);
            bitsPerSample = readU16(p + 14);
            haveFormat = true;
        } else if (isData) {
            dataOffset = body;
            dataSize = chunkSize;
            haveData = true;
        }

        // chunks even boundary par hote hain (odd size -> ek pad byte)
        pos = body + chunkSize + (chunkSize & 1u);
    }

    if (!haveFormat) return fail("wav: fmt chunk nahi mila");
    if (!haveData) return fail("wav: data chunk nahi mila");
    if (formatTag != 1)
        return fail("wav: sirf PCM (format tag 1) support hai, mila " +
                    std::to_string(static_cast<int>(formatTag)));
    if (channels != 1 && channels != 2)
        return fail("wav: sirf mono ya stereo support hai, mila " +
                    std::to_string(static_cast<int>(channels)));
    if (sampleRate == 0) return fail("wav: sampleRate 0 hai");
    // AudioClip::sampleRate int hai — uint32 se seedha cast karne par INT_MAX se bada
    // rate negative ho jata tha aur "loaded" clip ka sampleRate invalid rehta tha.
    if (sampleRate > 2147483647u)
        return fail("wav: sampleRate " + std::to_string(sampleRate) + " int range se bahar hai");
    if (bitsPerSample != 8 && bitsPerSample != 16 && bitsPerSample != 24 && bitsPerSample != 32)
        return fail("wav: bitsPerSample " + std::to_string(static_cast<int>(bitsPerSample)) +
                    " support nahi (8/16/24/32 chahiye)");

    const std::size_t bytesPerSample = bitsPerSample / 8u;
    const std::size_t bytesPerFrame = bytesPerSample * channels;
    const std::size_t frames = dataSize / bytesPerFrame;
    if (frames == 0) return fail("wav: data chunk me koi frame nahi");

    AudioClip result;
    result.sampleRate = static_cast<int>(sampleRate);
    result.channels = static_cast<int>(channels);
    result.samples.resize(frames * channels);

    for (std::size_t frame = 0; frame < frames; ++frame) {
        for (std::size_t ch = 0; ch < channels; ++ch) {
            const std::uint8_t* s =
                bytes.data() + dataOffset + (frame * channels + ch) * bytesPerSample;
            float value = 0.0f;
            if (bitsPerSample == 8) {
                // 8-bit WAV unsigned hota hai (128 = silence)
                value = (static_cast<float>(s[0]) - 128.0f) / 128.0f;
            } else if (bitsPerSample == 16) {
                const std::int32_t v = static_cast<std::int16_t>(readU16(s));
                value = static_cast<float>(v) / 32768.0f;
            } else if (bitsPerSample == 24) {
                std::int32_t v = static_cast<std::int32_t>(s[0]) |
                                 (static_cast<std::int32_t>(s[1]) << 8) |
                                 (static_cast<std::int32_t>(s[2]) << 16);
                if ((v & 0x800000) != 0) v |= ~0xFFFFFF;
                value = static_cast<float>(v) / 8388608.0f;
            } else {
                const std::int32_t v = static_cast<std::int32_t>(readU32(s));
                value = static_cast<float>(v) / 2147483648.0f;
            }
            result.samples[frame * channels + ch] = value;
        }
    }

    out = std::move(result);
    return true;
}

bool AudioLoader::loadWavFile(const std::string& path, AudioClip& out)
{
    clearError();
    if (path.empty()) return fail("wav: file path khaali hai");

    std::ifstream file(path, std::ios::binary);
    if (!file) return fail("wav: file nahi khuli: " + path);

    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());
    if (bytes.empty()) return fail("wav: file khaali hai: " + path);

    return loadWav(bytes, out);
}

bool AudioLoader::writeWav(const AudioClip& clip, std::vector<std::uint8_t>& out)
{
    clearError();
    if (!clip.valid())
        return fail("wav: clip valid nahi (samples / sampleRate / channels check karo)");

    const std::uint32_t channels = static_cast<std::uint32_t>(clip.channels);
    const std::uint32_t frames = static_cast<std::uint32_t>(clip.frameCount());
    const std::uint32_t dataSize = frames * channels * 2u;
    const std::uint32_t byteRate = static_cast<std::uint32_t>(clip.sampleRate) * channels * 2u;

    std::vector<std::uint8_t> bytes;
    bytes.reserve(44u + dataSize);

    pushTag(bytes, "RIFF");
    pushU32(bytes, 36u + dataSize);
    pushTag(bytes, "WAVE");
    pushTag(bytes, "fmt ");
    pushU32(bytes, 16u);
    pushU16(bytes, 1u);                                   // PCM
    pushU16(bytes, static_cast<std::uint16_t>(channels));
    pushU32(bytes, static_cast<std::uint32_t>(clip.sampleRate));
    pushU32(bytes, byteRate);
    pushU16(bytes, static_cast<std::uint16_t>(channels * 2u));   // blockAlign
    pushU16(bytes, static_cast<std::uint16_t>(kWavBits));
    pushTag(bytes, "data");
    pushU32(bytes, dataSize);

    for (std::size_t i = 0; i < clip.samples.size(); ++i) {
        const float clamped = clampFloat(clip.samples[i], -1.0f, 1.0f);
        long rounded = std::lround(clamped * 32767.0f);
        if (rounded > 32767) rounded = 32767;
        if (rounded < -32768) rounded = -32768;
        pushU16(bytes, static_cast<std::uint16_t>(static_cast<std::int16_t>(rounded)));
    }

    out = std::move(bytes);
    return true;
}

bool AudioLoader::writeWavFile(const AudioClip& clip, const std::string& path)
{
    clearError();
    if (path.empty()) return fail("wav: file path khaali hai");

    std::vector<std::uint8_t> bytes;
    if (!writeWav(clip, bytes)) return false;

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return fail("wav: file nahi likhi ja saki: " + path);
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    if (!file) return fail("wav: likhne me error: " + path);
    return true;
}

// ============================================================
//  AudioMixer
// ============================================================

AudioMixer::AudioMixer(int sampleRate)
{
    if (sampleRate > 0) sampleRate_ = sampleRate;
}

void AudioMixer::setSampleRate(int rate)
{
    if (rate <= 0) return;
    sampleRate_ = rate;
}

int AudioMixer::play(const AudioClip& clip, float volume, float pan, bool loop)
{
    if (!clip.valid()) return kInvalidVoice;

    AudioVoice voice;
    voice.id = nextId_++;
    voice.clip = std::make_shared<const AudioClip>(clip);
    voice.baseVolume = volume < 0.0f ? 0.0f : volume;
    voice.volume = voice.baseVolume;
    voice.pan = clampFloat(pan, -1.0f, 1.0f);
    voice.loop = loop;

    const int id = voice.id;
    voices_.push_back(std::move(voice));
    return id;
}

int AudioMixer::playAt(const AudioClip& clip, const Vec3& position, float volume, bool loop,
                       float minDistance, float maxDistance)
{
    if (!clip.valid()) return kInvalidVoice;

    AudioVoice voice;
    voice.id = nextId_++;
    voice.clip = std::make_shared<const AudioClip>(clip);
    voice.baseVolume = volume < 0.0f ? 0.0f : volume;
    voice.loop = loop;
    voice.spatial = true;
    voice.position = position;
    voice.minDistance = minDistance < 0.0f ? 0.0f : minDistance;
    voice.maxDistance = maxDistance;

    // shuru me hi ek baar 3D hisaab laga lo (listener ki current jagah se)
    const float distance = listener_.position.distance(voice.position);
    voice.volume = voice.baseVolume *
                   distanceAttenuation(distance, voice.minDistance, voice.maxDistance);
    voice.pan = panFromDirection(voice.position, listener_.position, listener_.right);

    const int id = voice.id;
    voices_.push_back(std::move(voice));
    return id;
}

bool AudioMixer::stop(int id)
{
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        if (voices_[i].id != id) continue;
        voices_.erase(voices_.begin() + static_cast<std::ptrdiff_t>(i));
        return true;
    }
    return false;
}

void AudioMixer::stopAll()
{
    voices_.clear();
}

AudioVoice* AudioMixer::findMutable(int id)
{
    for (AudioVoice& voice : voices_) {
        if (voice.id == id) return &voice;
    }
    return nullptr;
}

const AudioVoice* AudioMixer::findVoice(int id) const
{
    for (const AudioVoice& voice : voices_) {
        if (voice.id == id) return &voice;
    }
    return nullptr;
}

bool AudioMixer::setVoiceVolume(int id, float volume)
{
    AudioVoice* voice = findMutable(id);
    if (voice == nullptr) return false;
    voice->baseVolume = volume < 0.0f ? 0.0f : volume;
    // spatial voice ka volume = baseVolume * attenuation (update3D() jaisa hi).
    // Pehle seedha baseVolume daal dete the, isliye attenuation ud jaati thi.
    if (voice->spatial) {
        const float distance = listener_.position.distance(voice->position);
        voice->volume = voice->baseVolume
                        * distanceAttenuation(distance, voice->minDistance, voice->maxDistance);
    } else {
        voice->volume = voice->baseVolume;
    }
    return true;
}

bool AudioMixer::setVoicePan(int id, float pan)
{
    AudioVoice* voice = findMutable(id);
    if (voice == nullptr) return false;
    voice->pan = clampFloat(pan, -1.0f, 1.0f);
    return true;
}

bool AudioMixer::setVoicePosition(int id, const Vec3& position)
{
    AudioVoice* voice = findMutable(id);
    if (voice == nullptr) return false;
    voice->position = position;
    return true;
}

void AudioMixer::setMasterVolume(float volume)
{
    masterVolume_ = clampFloat(volume, 0.0f, 1.0f);
}

void AudioMixer::setListenerPosition(const Vec3& position)
{
    listener_.position = position;
}

void AudioMixer::setListenerRight(const Vec3& right)
{
    if (right.lengthSquared() < 1e-12f) return;   // zero vector -> ignore
    listener_.right = right.normalized();
}

void AudioMixer::setListenerOrientation(const Vec3& position, const Vec3& right)
{
    setListenerPosition(position);
    setListenerRight(right);
}

void AudioMixer::update3D()
{
    for (AudioVoice& voice : voices_) {
        if (!voice.spatial) continue;
        const float distance = listener_.position.distance(voice.position);
        const float attenuation = distanceAttenuation(distance, voice.minDistance,
                                                      voice.maxDistance);
        voice.volume = voice.baseVolume * attenuation;
        voice.pan = panFromDirection(voice.position, listener_.position, listener_.right);
    }
}

int AudioMixer::activeVoices() const
{
    int count = 0;
    for (const AudioVoice& voice : voices_) {
        if (!voice.finished) ++count;
    }
    return count;
}

void AudioMixer::mix(float* out, int frames)
{
    if (out == nullptr || frames <= 0) return;

    const std::size_t total = static_cast<std::size_t>(frames) * 2u;
    std::fill(out, out + total, 0.0f);
    if (sampleRate_ <= 0) return;

    for (AudioVoice& voice : voices_) {
        if (voice.finished) continue;
        if (!voice.clip || !voice.clip->valid()) {
            voice.finished = true;
            continue;
        }

        const AudioClip& clip = *voice.clip;
        const int clipFrames = clip.frameCount();
        if (clipFrames <= 0) {
            voice.finished = true;
            continue;
        }

        // clip ka rate mixer se alag ho to linear interpolation se resample
        const double step = static_cast<double>(clip.sampleRate) / static_cast<double>(sampleRate_);
        const bool clipStereo = clip.channels >= 2;

        float leftGain = 0.0f;
        float rightGain = 0.0f;
        equalPowerGains(voice.pan, leftGain, rightGain);
        const float volume = voice.volume * masterVolume_;
        leftGain *= volume;
        rightGain *= volume;

        for (int i = 0; i < frames; ++i) {
            if (voice.cursor >= static_cast<double>(clipFrames)) {
                if (voice.loop) {
                    voice.cursor = std::fmod(voice.cursor, static_cast<double>(clipFrames));
                } else {
                    voice.finished = true;
                    break;
                }
            }
            if (voice.cursor < 0.0) voice.cursor = 0.0;

            const double pos = voice.cursor;
            int f0 = static_cast<int>(pos);
            if (f0 >= clipFrames) f0 = clipFrames - 1;
            const int f1 = (f0 + 1 < clipFrames) ? f0 + 1 : f0;
            const float t = static_cast<float>(pos - static_cast<double>(f0));

            float left = 0.0f;
            float right = 0.0f;
            if (clipStereo) {
                const float l0 = clip.samples[static_cast<std::size_t>(f0) * 2u];
                const float l1 = clip.samples[static_cast<std::size_t>(f1) * 2u];
                const float r0 = clip.samples[static_cast<std::size_t>(f0) * 2u + 1u];
                const float r1 = clip.samples[static_cast<std::size_t>(f1) * 2u + 1u];
                left = l0 + (l1 - l0) * t;
                right = r0 + (r1 - r0) * t;
            } else {
                const float s0 = clip.samples[static_cast<std::size_t>(f0)];
                const float s1 = clip.samples[static_cast<std::size_t>(f1)];
                const float value = s0 + (s1 - s0) * t;
                left = value;
                right = value;
            }

            out[static_cast<std::size_t>(i) * 2u] += left * leftGain;
            out[static_cast<std::size_t>(i) * 2u + 1u] += right * rightGain;
            voice.cursor += step;
        }
    }

    // output [-1, 1] me
    for (std::size_t i = 0; i < total; ++i) {
        out[i] = clampFloat(out[i], -1.0f, 1.0f);
    }

    // jo voice khatam ho gayi wo hat jaye
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
                                 [](const AudioVoice& voice) { return voice.finished; }),
                  voices_.end());
}

void AudioMixer::mix(std::vector<float>& out, int frames)
{
    if (frames <= 0) {
        out.clear();
        return;
    }
    out.assign(static_cast<std::size_t>(frames) * 2u, 0.0f);
    mix(out.data(), frames);
}

float AudioMixer::distanceAttenuation(float distance, float minDistance, float maxDistance)
{
    // pehle hi check: min > max ka matlab koi audible range hi nahi -> hamesha 0.
    // (pehle ye guard neeche tha aur unreachable tha -> min > max par full volume milta tha)
    if (maxDistance < minDistance) return 0.0f;
    if (distance <= minDistance) return 1.0f;
    if (distance >= maxDistance) return 0.0f;
    // yahan tak pahunche to maxDistance > minDistance pakka hai -> span > 0
    const float span = maxDistance - minDistance;
    return 1.0f - (distance - minDistance) / span;
}

float AudioMixer::panFromDirection(const Vec3& source, const Vec3& listenerPosition,
                                   const Vec3& listenerRight)
{
    const Vec3 offset = source - listenerPosition;
    const float distance = offset.length();
    if (distance < 1e-6f) return 0.0f;
    if (listenerRight.lengthSquared() < 1e-12f) return 0.0f;

    const Vec3 right = listenerRight.normalized();
    return clampFloat(offset.dot(right) / distance, -1.0f, 1.0f);
}

void AudioMixer::equalPowerGains(float pan, float& left, float& right)
{
    const float clamped = clampFloat(pan, -1.0f, 1.0f);
    const float angle = (clamped + 1.0f) * 0.25f * kPi;
    left = std::cos(angle);
    right = std::sin(angle);
}

} // namespace nova
