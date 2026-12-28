// ============================================================
//  nova::Audio — chhota example (software mixer, koi audio device nahi)
//  (AudioClip, WAV round trip, AudioMixer: volume/pan/loop/3D, buffer stats)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_audio_example
// ============================================================

#include <nova/Game.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

namespace {

// buffer ka peak (left / right alag) — dekhne ke liye ki kuch baj raha hai
void printPeaks(const std::vector<float>& buffer, const std::string& title)
{
    float peakLeft = 0.0f;
    float peakRight = 0.0f;
    for (std::size_t i = 0; i + 1 < buffer.size(); i += 2) {
        if (std::fabs(buffer[i]) > peakLeft) peakLeft = std::fabs(buffer[i]);
        if (std::fabs(buffer[i + 1]) > peakRight) peakRight = std::fabs(buffer[i + 1]);
    }
    std::cout << title << ": frames = " << (buffer.size() / 2) << ", peak L = " << peakLeft
              << ", peak R = " << peakRight << "\n";
}

} // namespace

int main()
{
    // ---- 1. AudioClip: samples se ya built-in helpers se ----
    const nova::AudioClip beep = nova::AudioClip::tone(440.0f, 0.5f, 44100, 0.6f);
    std::cout << "tone clip        : " << beep.frameCount() << " frames, "
              << beep.sampleRate << " Hz, " << beep.channels << " channel, "
              << beep.duration() << " s, valid = " << beep.valid() << "\n";

    const nova::AudioClip quiet = nova::AudioClip::silence(0.25f, 22050, 2);
    std::cout << "silence clip     : " << quiet.frameCount() << " frames, "
              << quiet.channels << " channels\n";

    // ---- 2. WAV: clip -> bytes -> clip (16-bit PCM) ----
    nova::AudioLoader loader;
    std::vector<std::uint8_t> wav;
    if (!loader.writeWav(beep, wav)) {
        std::cout << "writeWav fail   : " << loader.lastError() << "\n";
        return 1;
    }
    std::cout << "wav bytes        : " << wav.size() << " (44 header + 16-bit PCM data)\n";

    nova::AudioClip decoded;
    if (!loader.loadWav(wav, decoded)) {
        std::cout << "loadWav fail    : " << loader.lastError() << "\n";
        return 1;
    }
    std::cout << "decoded          : " << decoded.frameCount() << " frames, "
              << decoded.sampleRate << " Hz, sample[0] = " << decoded.sample(0, 0)
              << ", sample[10] = " << decoded.sample(10, 0) << "\n";

    // galat bytes par lastError()
    const std::vector<std::uint8_t> garbage(6, 0xAB);
    nova::AudioClip bad;
    const bool badOk = loader.loadWav(garbage, bad);
    std::cout << "garbage wav      : ok = " << badOk << ", lastError = \"" << loader.lastError()
              << "\"\n";

    // ---- 3. AudioMixer: volume + equal-power pan ----
    nova::AudioMixer mixer;                       // 44100 Hz stereo out
    mixer.play(beep, 1.0f, 0.0f, false);          // beech me
    std::vector<float> out;
    mixer.mix(out, 256);
    printPeaks(out, "pan = 0 (beech)  ");

    mixer.stopAll();
    mixer.play(beep, 1.0f, -1.0f, false);         // poora left
    mixer.mix(out, 256);
    printPeaks(out, "pan = -1 (left)  ");

    mixer.stopAll();
    mixer.play(beep, 0.5f, 1.0f, false);          // poora right, aadha volume
    mixer.setMasterVolume(0.8f);
    mixer.mix(out, 256);
    printPeaks(out, "pan = +1, vol .5 ");

    // ---- 4. loop + voice khatam hona ----
    mixer.stopAll();
    mixer.setMasterVolume(1.0f);
    const nova::AudioClip shortClip = nova::AudioClip::tone(660.0f, 0.01f, 44100, 0.5f);
    mixer.play(shortClip, 1.0f, 0.0f, true);      // loop
    mixer.mix(out, 1000);                         // clip se ~2x lamba
    std::cout << "loop ke baad     : activeVoices = " << mixer.activeVoices() << "\n";

    mixer.stopAll();
    mixer.play(shortClip, 1.0f, 0.0f, false);     // loop nahi
    mixer.mix(out, 1000);
    std::cout << "non-loop ke baad : activeVoices = " << mixer.activeVoices() << "\n";

    // ---- 5. 3D: listener + source ki jagah ----
    mixer.stopAll();
    mixer.setListenerPosition(nova::Vec3(0.0f, 0.0f, 0.0f));
    const nova::Vec3 source(3.0f, 0.0f, 0.0f);    // sunne wale ke right me
    const int voiceId = mixer.playAt(beep, source, 1.0f, false, 1.0f, 12.0f);

    const nova::AudioVoice* voice = mixer.findVoice(voiceId);
    std::cout << "\n3D voice         : volume = " << voice->volume << " (min 1, max 12, dist 3), pan = "
              << voice->pan << "\n";

    mixer.setListenerPosition(nova::Vec3(2.5f, 0.0f, 0.0f));   // paas chale gaye
    mixer.update3D();
    std::cout << "paas jaane par   : volume = " << mixer.findVoice(voiceId)->volume
              << ", pan = " << mixer.findVoice(voiceId)->pan << "\n";

    mixer.setListenerPosition(nova::Vec3(50.0f, 0.0f, 0.0f));  // bahut door
    mixer.update3D();
    std::cout << "door jaane par   : volume = " << mixer.findVoice(voiceId)->volume
              << " (voice phir bhi active = " << mixer.activeVoices() << ")\n";

    // ---- 6. sample rate alag: mixer resample kar leta hai ----
    mixer.stopAll();
    mixer.setListenerPosition(nova::Vec3(0.0f, 0.0f, 0.0f));
    const nova::AudioClip lowRate = nova::AudioClip::tone(440.0f, 0.1f, 22050, 0.5f);
    nova::AudioMixer fastMixer(44100);
    fastMixer.play(lowRate, 1.0f, 0.0f, false);
    fastMixer.mix(out, 4410);                     // 0.1 s @ 44100 = 4410 frames
    std::cout << "\n22050 Hz clip in 44100 Hz mixer: activeVoices = " << fastMixer.activeVoices()
              << " (4410 frames ke baad bhi zinda = linear resample)\n";

    // ---- 7. ek chhoti "engine tick": har frame mix ----
    nova::AudioMixer game;
    game.play(beep, 0.3f, 0.0f, true);            // background loop
    float totalPeak = 0.0f;
    for (int frame = 0; frame < 10; ++frame) {
        game.mix(out, 128);
        for (float value : out) {
            if (std::fabs(value) > totalPeak) totalPeak = std::fabs(value);
        }
    }
    std::cout << "10 frames mix    : peak = " << totalPeak << ", activeVoices = "
              << game.activeVoices() << "\n";

    // ek WAV file par likh ke wapas padh lo (tmp file)
    const std::string path = "nova_audio_example_out.wav";
    if (loader.writeWavFile(beep, path)) {
        nova::AudioClip fromFile;
        const bool fileOk = loader.loadWavFile(path, fromFile);
        std::cout << "file round trip  : " << path << " ok = " << fileOk
                  << ", frames = " << fromFile.frameCount() << "\n";
        std::remove(path.c_str());
    } else {
        std::cout << "file write fail  : " << loader.lastError() << "\n";
    }

    return 0;
}
