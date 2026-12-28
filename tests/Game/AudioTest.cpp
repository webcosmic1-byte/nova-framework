// ============================================================
//  nova::Audio self-check — WAV decode/encode, software mixer, 3D pan
//
//  Sab kuch buffer par test hota hai (koi audio device nahi): sample
//  values seedha check hote hain — volume, equal-power pan, loop,
//  voice khatam hona, sample-rate resample, 3D attenuation + pan.
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace nova;

namespace {

constexpr float kEps = 1e-4f;
constexpr float kRoot2 = 0.70710678f;    // equal-power pan ka beech (pan = 0)

// chhota WAV builder — header + data bytes
struct WavBuilder {
    std::vector<std::uint8_t> bytes;

    void tag(const char* text)
    {
        for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<std::uint8_t>(text[i]));
    }
    void u16(unsigned value)
    {
        bytes.push_back(static_cast<std::uint8_t>(value & 0xFFu));
        bytes.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    }
    void u32(unsigned value)
    {
        bytes.push_back(static_cast<std::uint8_t>(value & 0xFFu));
        bytes.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
        bytes.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
        bytes.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
    }
};

std::vector<std::uint8_t> buildWav(int channels, int rate, int bits,
                                   const std::vector<std::uint8_t>& data)
{
    WavBuilder b;
    b.tag("RIFF");
    b.u32(static_cast<unsigned>(36 + data.size()));
    b.tag("WAVE");
    b.tag("fmt ");
    b.u32(16);
    b.u16(1);                                     // PCM
    b.u16(static_cast<unsigned>(channels));
    b.u32(static_cast<unsigned>(rate));
    b.u32(static_cast<unsigned>(rate * channels * (bits / 8)));
    b.u16(static_cast<unsigned>(channels * (bits / 8)));
    b.u16(static_cast<unsigned>(bits));
    b.tag("data");
    b.u32(static_cast<unsigned>(data.size()));
    for (std::uint8_t byte : data) b.bytes.push_back(byte);
    return b.bytes;
}

// constant value wala mono clip (test ke liye)
AudioClip constantClip(float value, int frames, int rate = 44100)
{
    std::vector<float> samples(static_cast<std::size_t>(frames), value);
    return AudioClip::fromSamples(samples, rate, 1);
}

// 16-bit LE sample ke 2 bytes
void appendS16(std::vector<std::uint8_t>& out, int value)
{
    const unsigned v = static_cast<unsigned>(static_cast<short>(value));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
}

} // namespace

NOVA_TEST_MAIN("audio")

    // ============================================================
    //  AudioClip — khaali / basic
    // ============================================================
    {
        AudioClip empty;
        NOVA_CHECK_FALSE(empty.valid());
        NOVA_CHECK_EQ(empty.frameCount(), 0);
        NOVA_CHECK_EQ(empty.channels, 1);
        NOVA_CHECK_EQ(empty.sampleRate, 0);
        NOVA_CHECK_NEAR(empty.duration(), 0.0, 1e-9);
        NOVA_CHECK_NEAR(empty.sample(0, 0), 0.0, 1e-9);
        NOVA_CHECK_NEAR(empty.sample(-5, 0), 0.0, 1e-9);     // out of range -> 0
        empty.setSample(0, 0, 1.0f);                         // out of range -> ignore
        NOVA_CHECK_EQ(empty.samples.size(), 0);
    }

    {
        std::vector<float> data;
        data.push_back(0.1f);
        data.push_back(0.2f);
        data.push_back(0.3f);
        data.push_back(0.4f);
        AudioClip clip = AudioClip::fromSamples(data, 4, 1);

        NOVA_CHECK_TRUE(clip.valid());
        NOVA_CHECK_FALSE(clip.stereo());
        NOVA_CHECK_EQ(clip.frameCount(), 4);
        NOVA_CHECK_EQ(clip.sampleRate, 4);
        NOVA_CHECK_NEAR(clip.duration(), 1.0, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(0, 0), 0.1, kEps);
        NOVA_CHECK_NEAR(clip.sample(3, 0), 0.4, kEps);
        NOVA_CHECK_NEAR(clip.sample(4, 0), 0.0, 1e-9);       // bahar -> 0
        NOVA_CHECK_NEAR(clip.sample(0, 1), 0.0, 1e-9);       // mono me channel 1 nahi

        clip.setSample(1, 0, -0.9f);
        NOVA_CHECK_NEAR(clip.sample(1, 0), -0.9, kEps);
        clip.setSample(99, 0, 1.0f);                         // bahar -> ignore
        NOVA_CHECK_EQ(clip.samples.size(), 4);
    }

    {
        // stereo: interleaved L,R
        std::vector<float> data;
        data.push_back(0.5f);    // frame 0 L
        data.push_back(-0.5f);   // frame 0 R
        data.push_back(0.25f);   // frame 1 L
        data.push_back(-0.25f);  // frame 1 R
        const AudioClip clip = AudioClip::fromSamples(data, 1000, 2);

        NOVA_CHECK_TRUE(clip.valid());
        NOVA_CHECK_TRUE(clip.stereo());
        NOVA_CHECK_EQ(clip.frameCount(), 2);
        NOVA_CHECK_NEAR(clip.duration(), 0.002, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(0, 0), 0.5, kEps);
        NOVA_CHECK_NEAR(clip.sample(0, 1), -0.5, kEps);
        NOVA_CHECK_NEAR(clip.sample(1, 0), 0.25, kEps);
        NOVA_CHECK_NEAR(clip.sample(1, 1), -0.25, kEps);
        NOVA_CHECK_NEAR(clip.sample(2, 0), 0.0, 1e-9);
    }

    {
        // galat clip: 3 channel, rate 0, khaali samples
        const AudioClip threeChannel = AudioClip::fromSamples(std::vector<float>(6, 0.5f), 44100, 3);
        NOVA_CHECK_FALSE(threeChannel.valid());

        const AudioClip zeroRate = AudioClip::fromSamples(std::vector<float>(4, 0.5f), 0, 1);
        NOVA_CHECK_FALSE(zeroRate.valid());

        const AudioClip noSamples = AudioClip::fromSamples(std::vector<float>(), 44100, 1);
        NOVA_CHECK_FALSE(noSamples.valid());

        // samples ka size channels se divide nahi hota
        std::vector<float> odd;
        odd.push_back(0.1f);
        odd.push_back(0.2f);
        odd.push_back(0.3f);
        const AudioClip ragged = AudioClip::fromSamples(odd, 44100, 2);
        NOVA_CHECK_FALSE(ragged.valid());
    }

    // ============================================================
    //  AudioClip::silence / tone
    // ============================================================
    {
        const AudioClip quiet = AudioClip::silence(0.5f, 1000, 1);
        NOVA_CHECK_TRUE(quiet.valid());
        NOVA_CHECK_EQ(quiet.frameCount(), 500);
        NOVA_CHECK_NEAR(quiet.sample(0, 0), 0.0, 1e-9);
        NOVA_CHECK_NEAR(quiet.sample(499, 0), 0.0, 1e-9);
        NOVA_CHECK_NEAR(quiet.duration(), 0.5, 1e-6);

        const AudioClip quietStereo = AudioClip::silence(0.1f, 1000, 2);
        NOVA_CHECK_TRUE(quietStereo.stereo());
        NOVA_CHECK_EQ(quietStereo.frameCount(), 100);
        NOVA_CHECK_EQ(quietStereo.samples.size(), 200u);
    }

    {
        const AudioClip sine = AudioClip::tone(100.0f, 0.01f, 1000, 0.5f);
        NOVA_CHECK_TRUE(sine.valid());
        NOVA_CHECK_EQ(sine.frameCount(), 10);
        NOVA_CHECK_EQ(sine.sampleRate, 1000);
        NOVA_CHECK_NEAR(sine.sample(0, 0), 0.0, 1e-6);      // sin(0) = 0

        // sample 1 = 0.5 * sin(2*pi*100/1000)
        const float expected = 0.5f * std::sin(2.0f * 3.14159265f * 100.0f * 1.0f / 1000.0f);
        NOVA_CHECK_NEAR(sine.sample(1, 0), expected, 1e-5);

        // peak amplitude ~ 0.5 se zyada nahi
        float peak = 0.0f;
        for (float value : sine.samples) {
            if (value > peak) peak = value;
            if (-value > peak) peak = -value;
        }
        NOVA_CHECK_LE(peak, 0.5001);
        NOVA_CHECK_GE(peak, 0.45);

        // 0 second -> khaali clip (invalid)
        const AudioClip zeroLength = AudioClip::tone(440.0f, 0.0f, 44100);
        NOVA_CHECK_FALSE(zeroLength.valid());
    }

    // ============================================================
    //  resampled — linear interpolation
    // ============================================================
    {
        const AudioClip sine = AudioClip::tone(440.0f, 0.1f, 44100);
        const AudioClip half = sine.resampled(22050);
        NOVA_CHECK_EQ(half.sampleRate, 22050);
        NOVA_CHECK_EQ(half.frameCount(), 2205);              // aadhe frames
        NOVA_CHECK_NEAR(half.duration(), sine.duration(), 1e-4);
        NOVA_CHECK_TRUE(half.valid());

        const AudioClip same = sine.resampled(44100);
        NOVA_CHECK_EQ(same.frameCount(), sine.frameCount());  // same rate -> copy

        const AudioClip badRate = sine.resampled(0);
        NOVA_CHECK_EQ(badRate.frameCount(), sine.frameCount());   // ignore

        // ramp par interpolation check: 0.0, 0.1, 0.2, 0.3 @ 1000 Hz
        std::vector<float> ramp;
        ramp.push_back(0.0f);
        ramp.push_back(0.1f);
        ramp.push_back(0.2f);
        ramp.push_back(0.3f);
        const AudioClip source = AudioClip::fromSamples(ramp, 1000, 1);
        const AudioClip doubled = source.resampled(2000);
        NOVA_CHECK_EQ(doubled.frameCount(), 8);
        NOVA_CHECK_NEAR(doubled.sample(0, 0), 0.0, kEps);
        NOVA_CHECK_NEAR(doubled.sample(1, 0), 0.05, kEps);    // beech me lerp
        NOVA_CHECK_NEAR(doubled.sample(2, 0), 0.1, kEps);
        NOVA_CHECK_NEAR(doubled.sample(3, 0), 0.15, kEps);
        NOVA_CHECK_NEAR(doubled.sample(6, 0), 0.3, kEps);
    }

    // ============================================================
    //  WAV — writeWav header + 16-bit round trip
    // ============================================================
    {
        const AudioClip clip = constantClip(0.5f, 4);
        std::vector<std::uint8_t> bytes;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.writeWav(clip, bytes));
        NOVA_CHECK_TRUE(loader.lastError().empty());

        NOVA_CHECK_EQ(bytes.size(), 44u + 8u);            // 4 frames * 2 bytes + header
        NOVA_CHECK_EQ(bytes[0], 'R');
        NOVA_CHECK_EQ(bytes[1], 'I');
        NOVA_CHECK_EQ(bytes[2], 'F');
        NOVA_CHECK_EQ(bytes[3], 'F');
        NOVA_CHECK_EQ(bytes[8], 'W');
        NOVA_CHECK_EQ(bytes[9], 'A');
        NOVA_CHECK_EQ(bytes[10], 'V');
        NOVA_CHECK_EQ(bytes[11], 'E');
        NOVA_CHECK_EQ(bytes[12], 'f');
        NOVA_CHECK_EQ(bytes[16], 16);                     // fmt chunk size
        NOVA_CHECK_EQ(bytes[20], 1);                      // PCM
        NOVA_CHECK_EQ(bytes[22], 1);                      // mono
        NOVA_CHECK_EQ(bytes[34], 16);                     // bits
        NOVA_CHECK_EQ(bytes[36], 'd');                    // data chunk

        AudioClip back;
        NOVA_CHECK_TRUE(loader.loadWav(bytes, back));
        NOVA_CHECK_TRUE(loader.lastError().empty());
        NOVA_CHECK_TRUE(back.valid());
        NOVA_CHECK_EQ(back.channels, 1);
        NOVA_CHECK_EQ(back.sampleRate, 44100);
        NOVA_CHECK_EQ(back.frameCount(), 4);
        NOVA_CHECK_NEAR(back.sample(0, 0), 0.5, 1e-4);
        NOVA_CHECK_NEAR(back.sample(3, 0), 0.5, 1e-4);
    }

    {
        // stereo round trip + clamping
        std::vector<float> data;
        data.push_back(1.5f);     // clamp -> ~1.0
        data.push_back(-1.5f);    // clamp -> ~-1.0
        data.push_back(0.25f);
        data.push_back(-0.75f);
        const AudioClip clip = AudioClip::fromSamples(data, 8000, 2);

        std::vector<std::uint8_t> bytes;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.writeWav(clip, bytes));

        AudioClip back;
        NOVA_CHECK_TRUE(loader.loadWav(bytes, back));
        NOVA_CHECK_EQ(back.channels, 2);
        NOVA_CHECK_EQ(back.sampleRate, 8000);
        NOVA_CHECK_EQ(back.frameCount(), 2);
        NOVA_CHECK_NEAR(back.sample(0, 0), 1.0, 1e-3);
        NOVA_CHECK_NEAR(back.sample(0, 1), -1.0, 1e-3);
        NOVA_CHECK_NEAR(back.sample(1, 0), 0.25, 1e-3);
        NOVA_CHECK_NEAR(back.sample(1, 1), -0.75, 1e-3);
    }

    // ============================================================
    //  WAV — hand-built 8-bit / 16-bit / 24-bit / 32-bit decode
    // ============================================================
    {
        // 8-bit unsigned: 0 -> -1, 128 -> 0, 255 -> ~0.992
        std::vector<std::uint8_t> data;
        data.push_back(0);
        data.push_back(64);
        data.push_back(128);
        data.push_back(192);
        data.push_back(255);
        const std::vector<std::uint8_t> bytes = buildWav(1, 8000, 8, data);

        AudioClip clip;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.loadWav(bytes, clip));
        NOVA_CHECK_EQ(clip.frameCount(), 5);
        NOVA_CHECK_EQ(clip.sampleRate, 8000);
        NOVA_CHECK_EQ(clip.channels, 1);
        NOVA_CHECK_NEAR(clip.sample(0, 0), -1.0, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(1, 0), -0.5, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(2, 0), 0.0, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(3, 0), 0.5, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(4, 0), 0.9921875, 1e-6);
    }

    {
        // 16-bit signed mono, hand-built
        std::vector<std::uint8_t> data;
        appendS16(data, -32768);
        appendS16(data, 0);
        appendS16(data, 32767);
        appendS16(data, 16384);
        const std::vector<std::uint8_t> bytes = buildWav(1, 44100, 16, data);

        AudioClip clip;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.loadWav(bytes, clip));
        NOVA_CHECK_EQ(clip.frameCount(), 4);
        NOVA_CHECK_NEAR(clip.sample(0, 0), -1.0, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(1, 0), 0.0, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(2, 0), 0.99997, 1e-4);
        NOVA_CHECK_NEAR(clip.sample(3, 0), 0.5, 1e-6);
    }

    {
        // 16-bit stereo, hand-built: (L=0.5, R=-0.5) ek frame
        std::vector<std::uint8_t> data;
        appendS16(data, 16384);
        appendS16(data, -16384);
        const std::vector<std::uint8_t> bytes = buildWav(2, 22050, 16, data);

        AudioClip clip;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.loadWav(bytes, clip));
        NOVA_CHECK_EQ(clip.channels, 2);
        NOVA_CHECK_EQ(clip.frameCount(), 1);
        NOVA_CHECK_EQ(clip.sampleRate, 22050);
        NOVA_CHECK_NEAR(clip.sample(0, 0), 0.5, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(0, 1), -0.5, 1e-6);
    }

    {
        // 24-bit signed: -8388608 -> -1.0, 0 -> 0.0
        std::vector<std::uint8_t> data;
        data.push_back(0x00);
        data.push_back(0x00);
        data.push_back(0x80);
        data.push_back(0x00);
        data.push_back(0x00);
        data.push_back(0x00);
        const std::vector<std::uint8_t> bytes = buildWav(1, 44100, 24, data);

        AudioClip clip;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.loadWav(bytes, clip));
        NOVA_CHECK_EQ(clip.frameCount(), 2);
        NOVA_CHECK_NEAR(clip.sample(0, 0), -1.0, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(1, 0), 0.0, 1e-6);
    }

    {
        // 32-bit signed: 0x80000000 -> -1.0
        std::vector<std::uint8_t> data;
        data.push_back(0x00);
        data.push_back(0x00);
        data.push_back(0x00);
        data.push_back(0x80);
        data.push_back(0x00);
        data.push_back(0x00);
        data.push_back(0x00);
        data.push_back(0x40);   // 0x40000000 -> 0.5
        const std::vector<std::uint8_t> bytes = buildWav(1, 44100, 32, data);

        AudioClip clip;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.loadWav(bytes, clip));
        NOVA_CHECK_EQ(clip.frameCount(), 2);
        NOVA_CHECK_NEAR(clip.sample(0, 0), -1.0, 1e-6);
        NOVA_CHECK_NEAR(clip.sample(1, 0), 0.5, 1e-6);
    }

    // ============================================================
    //  WAV — extra chunk skip (odd size + pad byte), truncated data
    // ============================================================
    {
        // fmt ke baad ek LIST chunk (5 bytes = odd, 1 pad byte), phir data
        WavBuilder b;
        b.tag("RIFF");
        b.u32(0);                       // size galat hai — loader chalta rahe
        b.tag("WAVE");
        b.tag("fmt ");
        b.u32(16);
        b.u16(1);
        b.u16(1);
        b.u32(8000);
        b.u32(16000);
        b.u16(2);
        b.u16(16);
        b.tag("LIST");
        b.u32(5);
        for (int i = 0; i < 5; ++i) b.bytes.push_back(static_cast<std::uint8_t>('x'));
        b.bytes.push_back(0);           // pad byte (odd chunk)
        b.tag("data");
        b.u32(4);
        appendS16(b.bytes, 16384);
        appendS16(b.bytes, 16384);

        AudioClip clip;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.loadWav(b.bytes, clip));
        NOVA_CHECK_EQ(clip.frameCount(), 2);
        NOVA_CHECK_NEAR(clip.sample(0, 0), 0.5, 1e-6);
    }

    {
        // data chunk ka size file se bada bataya gaya hai -> clamp hoke chalta hai
        std::vector<std::uint8_t> data;
        appendS16(data, 16384);
        appendS16(data, 16384);
        std::vector<std::uint8_t> bytes = buildWav(1, 44100, 16, data);
        bytes[40] = 200;                // data size 200 (asli me 4 bytes hain)

        AudioClip clip;
        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.loadWav(bytes, clip));
        NOVA_CHECK_EQ(clip.frameCount(), 2);
    }

    // ============================================================
    //  WAV — galat input par fail + lastError
    // ============================================================
    {
        AudioLoader loader;
        AudioClip clip;
        const AudioClip sentinel = constantClip(0.25f, 3);

        NOVA_CHECK_FALSE(loader.loadWav(std::vector<std::uint8_t>(), clip));
        NOVA_CHECK_FALSE(loader.lastError().empty());
        NOVA_CHECK_FALSE(clip.valid());              // out chhua nahi

        std::vector<std::uint8_t> tiny(8, 0);
        NOVA_CHECK_FALSE(loader.loadWav(tiny, clip));
        NOVA_CHECK_FALSE(loader.lastError().empty());

        std::vector<std::uint8_t> badMagic = buildWav(1, 44100, 16, std::vector<std::uint8_t>(2, 0));
        badMagic[0] = 'X';
        NOVA_CHECK_FALSE(loader.loadWav(badMagic, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("RIFF") != std::string::npos);

        std::vector<std::uint8_t> badWave = buildWav(1, 44100, 16, std::vector<std::uint8_t>(2, 0));
        badWave[8] = 'X';
        NOVA_CHECK_FALSE(loader.loadWav(badWave, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("WAVE") != std::string::npos);

        // fmt chunk hi nahi
        WavBuilder noFmt;
        noFmt.tag("RIFF");
        noFmt.u32(0);
        noFmt.tag("WAVE");
        noFmt.tag("data");
        noFmt.u32(2);
        noFmt.u16(0);
        NOVA_CHECK_FALSE(loader.loadWav(noFmt.bytes, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("fmt") != std::string::npos);

        // data chunk hi nahi (36 bytes par kat gaya)
        std::vector<std::uint8_t> noData = buildWav(1, 44100, 16, std::vector<std::uint8_t>(2, 0));
        noData.resize(36);
        NOVA_CHECK_FALSE(loader.loadWav(noData, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("data") != std::string::npos);

        // PCM nahi (format tag 3 = float)
        std::vector<std::uint8_t> floatWav = buildWav(1, 44100, 16, std::vector<std::uint8_t>(2, 0));
        floatWav[20] = 3;
        NOVA_CHECK_FALSE(loader.loadWav(floatWav, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("PCM") != std::string::npos);

        // channels = 3
        std::vector<std::uint8_t> threeCh = buildWav(1, 44100, 16, std::vector<std::uint8_t>(6, 0));
        threeCh[22] = 3;
        NOVA_CHECK_FALSE(loader.loadWav(threeCh, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("mono") != std::string::npos);

        // channels = 0
        std::vector<std::uint8_t> zeroCh = buildWav(1, 44100, 16, std::vector<std::uint8_t>(2, 0));
        zeroCh[22] = 0;
        NOVA_CHECK_FALSE(loader.loadWav(zeroCh, clip));
        NOVA_CHECK_FALSE(loader.lastError().empty());

        // sampleRate = 0
        std::vector<std::uint8_t> zeroRate = buildWav(1, 44100, 16, std::vector<std::uint8_t>(2, 0));
        zeroRate[24] = 0;
        zeroRate[25] = 0;
        zeroRate[26] = 0;
        zeroRate[27] = 0;
        NOVA_CHECK_FALSE(loader.loadWav(zeroRate, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("sampleRate") != std::string::npos);

        // bitsPerSample = 12
        std::vector<std::uint8_t> badBits = buildWav(1, 44100, 16, std::vector<std::uint8_t>(2, 0));
        badBits[34] = 12;
        NOVA_CHECK_FALSE(loader.loadWav(badBits, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("bitsPerSample") != std::string::npos);

        // data chunk me ek frame bhi nahi (1 byte, 16-bit mono = 2 bytes/frame)
        const std::vector<std::uint8_t> oneByte = buildWav(1, 44100, 16, std::vector<std::uint8_t>(1, 0));
        NOVA_CHECK_FALSE(loader.loadWav(oneByte, clip));
        NOVA_CHECK_TRUE(loader.lastError().find("frame") != std::string::npos);

        // fail ke baad bhi out clip waisa hi rehta hai
        AudioClip kept = sentinel;
        const std::vector<std::uint8_t> garbage(4, 7);
        NOVA_CHECK_FALSE(loader.loadWav(garbage, kept));
        NOVA_CHECK_EQ(kept.frameCount(), 3);
        NOVA_CHECK_NEAR(kept.sample(0, 0), 0.25, kEps);

        loader.clearError();
        NOVA_CHECK_TRUE(loader.lastError().empty());
    }

    // ============================================================
    //  writeWav — invalid clip par fail
    // ============================================================
    {
        AudioLoader loader;
        std::vector<std::uint8_t> bytes;
        const AudioClip invalid;
        NOVA_CHECK_FALSE(loader.writeWav(invalid, bytes));
        NOVA_CHECK_FALSE(loader.lastError().empty());
        NOVA_CHECK_EQ(bytes.size(), 0u);
    }

    // ============================================================
    //  WAV file — writeWavFile / loadWavFile
    // ============================================================
    {
        const std::string path = "nova_audio_test_tmp.wav";
        const AudioClip clip = AudioClip::tone(220.0f, 0.05f, 8000, 0.4f);

        AudioLoader loader;
        NOVA_CHECK_TRUE(loader.writeWavFile(clip, path));

        AudioClip loaded;
        NOVA_CHECK_TRUE(loader.loadWavFile(path, loaded));
        NOVA_CHECK_TRUE(loaded.valid());
        NOVA_CHECK_EQ(loaded.sampleRate, 8000);
        NOVA_CHECK_EQ(loaded.channels, 1);
        NOVA_CHECK_EQ(loaded.frameCount(), clip.frameCount());
        NOVA_CHECK_NEAR(loaded.sample(0, 0), clip.sample(0, 0), 1e-4);
        NOVA_CHECK_NEAR(loaded.sample(25, 0), clip.sample(25, 0), 1e-3);

        NOVA_CHECK_FALSE(loader.loadWavFile("nova_audio_test_missing_file.wav", loaded));
        NOVA_CHECK_FALSE(loader.lastError().empty());

        NOVA_CHECK_FALSE(loader.writeWavFile(clip, ""));
        NOVA_CHECK_FALSE(loader.lastError().empty());

        std::remove(path.c_str());
    }

    // ============================================================
    //  AudioMixer — play / activeVoices / stop
    // ============================================================
    {
        AudioMixer mixer;
        NOVA_CHECK_EQ(mixer.sampleRate(), 44100);
        NOVA_CHECK_EQ(mixer.activeVoices(), 0);
        NOVA_CHECK_EQ(mixer.voices().size(), 0u);
        NOVA_CHECK_NEAR(mixer.masterVolume(), 1.0, 1e-6);

        const AudioClip clip = constantClip(0.5f, 100);
        const int id = mixer.play(clip, 1.0f, 0.0f, false);
        NOVA_CHECK_NE(id, AudioMixer::kInvalidVoice);
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);
        NOVA_CHECK_EQ(mixer.voices().size(), 1u);

        const AudioVoice* voice = mixer.findVoice(id);
        NOVA_CHECK_TRUE(voice != nullptr);
        NOVA_CHECK_EQ(voice->id, id);
        NOVA_CHECK_FALSE(voice->spatial);
        NOVA_CHECK_FALSE(voice->loop);
        NOVA_CHECK_NEAR(voice->volume, 1.0, 1e-6);
        NOVA_CHECK_NEAR(voice->pan, 0.0, 1e-6);
        NOVA_CHECK_TRUE(voice->clip != nullptr);
        NOVA_CHECK_EQ(voice->clip->frameCount(), 100);

        NOVA_CHECK_TRUE(mixer.findVoice(99999) == nullptr);

        // invalid clip -> voice nahi banti
        const AudioClip invalid;
        NOVA_CHECK_EQ(mixer.play(invalid), AudioMixer::kInvalidVoice);
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);

        // do voice
        const int second = mixer.play(clip, 0.5f, 0.0f, false);
        NOVA_CHECK_NE(second, id);
        NOVA_CHECK_EQ(mixer.activeVoices(), 2);

        NOVA_CHECK_TRUE(mixer.stop(id));
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);
        NOVA_CHECK_FALSE(mixer.stop(id));              // dobara -> false
        NOVA_CHECK_FALSE(mixer.stop(4242));

        mixer.stopAll();
        NOVA_CHECK_EQ(mixer.activeVoices(), 0);
        NOVA_CHECK_EQ(mixer.voices().size(), 0u);
    }

    // ============================================================
    //  mix — volume + equal-power pan (mono clip)
    // ============================================================
    {
        AudioMixer mixer;
        const AudioClip clip = constantClip(0.5f, 100);
        mixer.play(clip, 1.0f, 0.0f, false);

        std::vector<float> out;
        mixer.mix(out, 4);
        NOVA_CHECK_EQ(out.size(), 8u);
        NOVA_CHECK_NEAR(out[0], 0.5f * kRoot2, kEps);     // L
        NOVA_CHECK_NEAR(out[1], 0.5f * kRoot2, kEps);     // R
        NOVA_CHECK_NEAR(out[6], 0.5f * kRoot2, kEps);     // frame 3 L
        NOVA_CHECK_NEAR(out[7], 0.5f * kRoot2, kEps);
    }

    {
        // poora left / poora right
        AudioMixer mixer;
        const AudioClip clip = constantClip(0.5f, 100);
        mixer.play(clip, 1.0f, -1.0f, false);

        std::vector<float> out;
        mixer.mix(out, 2);
        NOVA_CHECK_NEAR(out[0], 0.5, kEps);               // left poora
        NOVA_CHECK_NEAR(out[1], 0.0, kEps);               // right khaali
        mixer.stopAll();

        mixer.play(clip, 1.0f, 1.0f, false);
        mixer.mix(out, 2);
        NOVA_CHECK_NEAR(out[0], 0.0, kEps);
        NOVA_CHECK_NEAR(out[1], 0.5, kEps);
        mixer.stopAll();

        // pan bahar -> clamp
        mixer.play(clip, 1.0f, 5.0f, false);
        mixer.mix(out, 2);
        NOVA_CHECK_NEAR(out[1], 0.5, kEps);
        mixer.stopAll();

        // beech ke pan par equal-power: pan -0.5 -> angle = 0.5*pi/4
        mixer.play(clip, 1.0f, -0.5f, false);
        mixer.mix(out, 2);
        const float angle = (0.5f) * 0.25f * 3.14159265f;
        NOVA_CHECK_NEAR(out[0], 0.5f * std::cos(angle), kEps);
        NOVA_CHECK_NEAR(out[1], 0.5f * std::sin(angle), kEps);
    }

    {
        // volume + master volume
        AudioMixer mixer;
        const AudioClip clip = constantClip(1.0f, 100);
        mixer.play(clip, 0.5f, -1.0f, false);

        std::vector<float> out;
        mixer.mix(out, 2);
        NOVA_CHECK_NEAR(out[0], 0.5, kEps);               // 1.0 * 0.5 * 1.0

        mixer.setMasterVolume(0.5f);
        NOVA_CHECK_NEAR(mixer.masterVolume(), 0.5, 1e-6);
        mixer.mix(out, 2);
        NOVA_CHECK_NEAR(out[0], 0.25, kEps);              // master ne aadha kiya

        mixer.setMasterVolume(0.0f);
        mixer.mix(out, 2);
        NOVA_CHECK_NEAR(out[0], 0.0, kEps);               // master 0 -> chup
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);           // voice zinda hai

        mixer.setMasterVolume(7.0f);                      // clamp 1.0
        NOVA_CHECK_NEAR(mixer.masterVolume(), 1.0, 1e-6);
        mixer.setMasterVolume(-3.0f);                     // clamp 0.0
        NOVA_CHECK_NEAR(mixer.masterVolume(), 0.0, 1e-6);
    }

    // ============================================================
    //  mix — stereo clip, kai voices ka sum, clamping
    // ============================================================
    {
        AudioMixer mixer;
        std::vector<float> data;
        data.push_back(1.0f);     // L
        data.push_back(-1.0f);    // R
        data.push_back(1.0f);
        data.push_back(-1.0f);
        const AudioClip stereo = AudioClip::fromSamples(data, 44100, 2);
        mixer.play(stereo, 1.0f, 0.0f, false);

        std::vector<float> out;
        mixer.mix(out, 2);
        NOVA_CHECK_NEAR(out[0], kRoot2, kEps);
        NOVA_CHECK_NEAR(out[1], -kRoot2, kEps);
        NOVA_CHECK_NEAR(out[2], kRoot2, kEps);
        NOVA_CHECK_NEAR(out[3], -kRoot2, kEps);
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);           // clip ke end par, abhi zinda

        mixer.mix(out, 1);                                // agla frame -> khatam
        NOVA_CHECK_EQ(mixer.activeVoices(), 0);
        NOVA_CHECK_NEAR(out[0], 0.0, kEps);
        NOVA_CHECK_NEAR(out[1], 0.0, kEps);
    }

    {
        // do voices ka sum
        AudioMixer mixer;
        const AudioClip clip = constantClip(0.5f, 100);
        mixer.play(clip, 1.0f, -1.0f, false);             // left 0.5
        mixer.play(clip, 0.5f, 1.0f, false);              // right 0.25

        std::vector<float> out;
        mixer.mix(out, 1);
        NOVA_CHECK_NEAR(out[0], 0.5, kEps);
        NOVA_CHECK_NEAR(out[1], 0.25, kEps);
        NOVA_CHECK_EQ(mixer.activeVoices(), 2);

        // clipping: do poore voices same taraf -> 1.0 par clamp
        mixer.stopAll();
        mixer.play(clip, 1.0f, -1.0f, false);
        mixer.play(clip, 1.0f, -1.0f, false);
        mixer.play(clip, 1.0f, -1.0f, false);
        mixer.mix(out, 1);
        NOVA_CHECK_NEAR(out[0], 1.0, kEps);               // 1.5 -> 1.0
        NOVA_CHECK_NEAR(out[1], 0.0, kEps);
    }

    // ============================================================
    //  mix — loop, aur voice khatam hone par free
    // ============================================================
    {
        AudioMixer mixer;
        const AudioClip clip = constantClip(0.5f, 10);
        mixer.play(clip, 1.0f, -1.0f, true);              // loop

        std::vector<float> out;
        mixer.mix(out, 35);                               // clip se 3.5x lamba
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);           // loop -> zinda
        NOVA_CHECK_NEAR(out[0], 0.5, kEps);
        NOVA_CHECK_NEAR(out[20], 0.5, kEps);              // 10th frame par wrap
        NOVA_CHECK_NEAR(out[68], 0.5, kEps);              // 34th frame bhi baj raha
        mixer.stopAll();
    }

    {
        AudioMixer mixer;
        const AudioClip clip = constantClip(0.5f, 10);
        mixer.play(clip, 1.0f, -1.0f, false);

        std::vector<float> out;
        mixer.mix(out, 25);
        NOVA_CHECK_EQ(mixer.activeVoices(), 0);           // khatam -> hat gaya
        NOVA_CHECK_EQ(mixer.voices().size(), 0u);
        NOVA_CHECK_NEAR(out[0], 0.5, kEps);
        NOVA_CHECK_NEAR(out[18], 0.5, kEps);              // frame 9
        NOVA_CHECK_NEAR(out[20], 0.0, kEps);              // frame 10 se chup
        NOVA_CHECK_NEAR(out[48], 0.0, kEps);              // frame 24 bhi chup
    }

    {
        // bilkul clip ke end tak mix: voice abhi zinda, agle frame par khatam
        AudioMixer mixer;
        const AudioClip clip = constantClip(0.5f, 10);
        mixer.play(clip, 1.0f, -1.0f, false);

        std::vector<float> out;
        mixer.mix(out, 10);
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);
        NOVA_CHECK_NEAR(out[18], 0.5, kEps);

        mixer.mix(out, 1);
        NOVA_CHECK_EQ(mixer.activeVoices(), 0);
        NOVA_CHECK_NEAR(out[0], 0.0, kEps);
    }

    // ============================================================
    //  mix — sample rate alag (linear resample)
    // ============================================================
    {
        // clip 22050 Hz (ramp), mixer 44100 Hz -> step 0.5
        std::vector<float> ramp;
        for (int i = 0; i < 8; ++i) ramp.push_back(0.1f * static_cast<float>(i));
        const AudioClip clip = AudioClip::fromSamples(ramp, 22050, 1);

        AudioMixer mixer;                                  // 44100
        mixer.play(clip, 1.0f, -1.0f, false);

        std::vector<float> out;
        mixer.mix(out, 4);
        NOVA_CHECK_NEAR(out[0], 0.0, kEps);               // pos 0.0
        NOVA_CHECK_NEAR(out[2], 0.05, kEps);              // pos 0.5 (lerp)
        NOVA_CHECK_NEAR(out[4], 0.1, kEps);               // pos 1.0
        NOVA_CHECK_NEAR(out[6], 0.15, kEps);              // pos 1.5
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);           // 4 output frames = 2 clip frames
    }

    {
        // clip 88200 Hz, mixer 44100 -> step 2 (downsample)
        std::vector<float> ramp;
        for (int i = 0; i < 8; ++i) ramp.push_back(0.1f * static_cast<float>(i));
        const AudioClip clip = AudioClip::fromSamples(ramp, 88200, 1);

        AudioMixer mixer(44100);
        mixer.play(clip, 1.0f, -1.0f, false);

        std::vector<float> out;
        mixer.mix(out, 3);
        NOVA_CHECK_NEAR(out[0], 0.0, kEps);               // pos 0
        NOVA_CHECK_NEAR(out[2], 0.2, kEps);               // pos 2
        NOVA_CHECK_NEAR(out[4], 0.4, kEps);               // pos 4
    }

    {
        // mixer ka apna rate: 8000 Hz par 8000 Hz clip, 100 frames = 0.0125s
        AudioMixer mixer(8000);
        NOVA_CHECK_EQ(mixer.sampleRate(), 8000);
        const AudioClip clip = constantClip(0.5f, 100, 8000);
        mixer.play(clip, 1.0f, -1.0f, false);

        std::vector<float> out;
        mixer.mix(out, 100);
        NOVA_CHECK_NEAR(out[198], 0.5, kEps);
        mixer.mix(out, 1);
        NOVA_CHECK_EQ(mixer.activeVoices(), 0);

        mixer.setSampleRate(0);                            // ignore
        NOVA_CHECK_EQ(mixer.sampleRate(), 8000);
        mixer.setSampleRate(16000);
        NOVA_CHECK_EQ(mixer.sampleRate(), 16000);
    }

    // ============================================================
    //  mix — buffer edge cases
    // ============================================================
    {
        AudioMixer mixer;
        const AudioClip clip = constantClip(0.5f, 100);
        mixer.play(clip, 1.0f, -1.0f, false);

        std::vector<float> out;
        mixer.mix(out, 0);
        NOVA_CHECK_EQ(out.size(), 0u);

        mixer.mix(out, -5);
        NOVA_CHECK_EQ(out.size(), 0u);

        std::vector<float> big(50, 9.0f);
        mixer.mix(big, 3);                                 // overwrite (purana 9.0 nahi)
        NOVA_CHECK_EQ(big.size(), 6u);
        NOVA_CHECK_NEAR(big[0], 0.5, kEps);
        NOVA_CHECK_NEAR(big[1], 0.0, kEps);

        mixer.mix(static_cast<float*>(nullptr), 4);        // crash nahi
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);

        // koi voice nahi -> buffer zero
        mixer.stopAll();
        std::vector<float> silent(8, 3.0f);
        mixer.mix(silent, 4);
        NOVA_CHECK_NEAR(silent[0], 0.0, 1e-9);
        NOVA_CHECK_NEAR(silent[7], 0.0, 1e-9);
    }

    // ============================================================
    //  voice ke setters
    // ============================================================
    {
        AudioMixer mixer;
        const AudioClip clip = constantClip(1.0f, 100);
        const int id = mixer.play(clip, 1.0f, -1.0f, false);

        NOVA_CHECK_TRUE(mixer.setVoiceVolume(id, 0.5f));
        NOVA_CHECK_TRUE(mixer.setVoicePan(id, 1.0f));
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 0.5, 1e-6);
        NOVA_CHECK_NEAR(mixer.findVoice(id)->pan, 1.0, 1e-6);

        std::vector<float> out;
        mixer.mix(out, 1);
        NOVA_CHECK_NEAR(out[0], 0.0, kEps);
        NOVA_CHECK_NEAR(out[1], 0.5, kEps);

        NOVA_CHECK_TRUE(mixer.setVoiceVolume(id, -2.0f));   // clamp 0
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 0.0, 1e-6);
        NOVA_CHECK_TRUE(mixer.setVoicePan(id, 9.0f));       // clamp 1
        NOVA_CHECK_NEAR(mixer.findVoice(id)->pan, 1.0, 1e-6);

        NOVA_CHECK_FALSE(mixer.setVoiceVolume(4242, 0.5f));
        NOVA_CHECK_FALSE(mixer.setVoicePan(4242, 0.5f));
        NOVA_CHECK_FALSE(mixer.setVoicePosition(4242, Vec3::zero()));

        const Vec3 moved(2.0f, 0.0f, 0.0f);
        NOVA_CHECK_TRUE(mixer.setVoicePosition(id, moved));
        NOVA_CHECK_NEAR(mixer.findVoice(id)->position.x, 2.0, 1e-6);
    }

    // ============================================================
    //  3D — distanceAttenuation / panFromDirection / equalPowerGains
    // ============================================================
    {
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(0.0f, 1.0f, 10.0f), 1.0, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(0.5f, 1.0f, 10.0f), 1.0, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(1.0f, 1.0f, 10.0f), 1.0, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(5.5f, 1.0f, 10.0f), 0.5, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(10.0f, 1.0f, 10.0f), 0.0, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(50.0f, 1.0f, 10.0f), 0.0, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(2.0f, 1.0f, 10.0f), 8.0 / 9.0, 1e-6);

        // min == max -> andar 1, bahar 0 (divide by zero nahi)
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(1.0f, 5.0f, 5.0f), 1.0, 1e-6);
        NOVA_CHECK_NEAR(AudioMixer::distanceAttenuation(6.0f, 5.0f, 5.0f), 0.0, 1e-6);
    }

    {
        const Vec3 origin(0.0f, 0.0f, 0.0f);
        const Vec3 rightAxis(1.0f, 0.0f, 0.0f);
        const Vec3 sourceRight(3.0f, 0.0f, 0.0f);
        const Vec3 sourceLeft(-3.0f, 0.0f, 0.0f);
        const Vec3 sourceFront(0.0f, 0.0f, -4.0f);
        const Vec3 sourceDiag(3.0f, 0.0f, -4.0f);

        NOVA_CHECK_NEAR(AudioMixer::panFromDirection(sourceRight, origin, rightAxis), 1.0, 1e-5);
        NOVA_CHECK_NEAR(AudioMixer::panFromDirection(sourceLeft, origin, rightAxis), -1.0, 1e-5);
        NOVA_CHECK_NEAR(AudioMixer::panFromDirection(sourceFront, origin, rightAxis), 0.0, 1e-5);
        NOVA_CHECK_NEAR(AudioMixer::panFromDirection(sourceDiag, origin, rightAxis), 0.6, 1e-5);
        NOVA_CHECK_NEAR(AudioMixer::panFromDirection(origin, origin, rightAxis), 0.0, 1e-6);

        // zero right vector -> pan 0 (crash nahi)
        NOVA_CHECK_NEAR(AudioMixer::panFromDirection(sourceRight, origin, Vec3::zero()), 0.0, 1e-6);
    }

    {
        float left = 0.0f;
        float right = 0.0f;
        AudioMixer::equalPowerGains(0.0f, left, right);
        NOVA_CHECK_NEAR(left, kRoot2, 1e-5);
        NOVA_CHECK_NEAR(right, kRoot2, 1e-5);
        NOVA_CHECK_NEAR(left * left + right * right, 1.0, 1e-5);   // power constant

        AudioMixer::equalPowerGains(-1.0f, left, right);
        NOVA_CHECK_NEAR(left, 1.0, 1e-5);
        NOVA_CHECK_NEAR(right, 0.0, 1e-5);

        AudioMixer::equalPowerGains(1.0f, left, right);
        NOVA_CHECK_NEAR(left, 0.0, 1e-5);
        NOVA_CHECK_NEAR(right, 1.0, 1e-5);

        AudioMixer::equalPowerGains(-4.0f, left, right);           // clamp
        NOVA_CHECK_NEAR(left, 1.0, 1e-5);
        AudioMixer::equalPowerGains(4.0f, left, right);
        NOVA_CHECK_NEAR(right, 1.0, 1e-5);
    }

    // ============================================================
    //  3D — playAt: attenuation + pan
    // ============================================================
    {
        AudioMixer mixer;
        const AudioClip clip = constantClip(1.0f, 1000);

        const Vec3 near(0.5f, 0.0f, 0.0f);      // minDistance ke andar
        const Vec3 mid(5.5f, 0.0f, 0.0f);       // (1, 10) ke beech -> 0.5
        const Vec3 far(30.0f, 0.0f, 0.0f);      // maxDistance se bahar -> 0

        const int nearId = mixer.playAt(clip, near, 1.0f, false, 1.0f, 10.0f);
        NOVA_CHECK_NE(nearId, AudioMixer::kInvalidVoice);
        const AudioVoice* nearVoice = mixer.findVoice(nearId);
        NOVA_CHECK_TRUE(nearVoice->spatial);
        NOVA_CHECK_NEAR(nearVoice->volume, 1.0, 1e-5);       // attenuation 1
        NOVA_CHECK_NEAR(nearVoice->pan, 1.0, 1e-5);          // right me hai

        const int midId = mixer.playAt(clip, mid, 1.0f, false, 1.0f, 10.0f);
        NOVA_CHECK_NEAR(mixer.findVoice(midId)->volume, 0.5, 1e-5);
        NOVA_CHECK_NEAR(mixer.findVoice(midId)->pan, 1.0, 1e-5);

        const int farId = mixer.playAt(clip, far, 1.0f, false, 1.0f, 10.0f);
        NOVA_CHECK_NEAR(mixer.findVoice(farId)->volume, 0.0, 1e-6);
        NOVA_CHECK_EQ(mixer.activeVoices(), 3);              // chup par zinda

        // volume bhi playAt me lagta hai
        const Vec3 leftSide(-0.5f, 0.0f, 0.0f);
        const int halfId = mixer.playAt(clip, leftSide, 0.5f, false, 1.0f, 10.0f);
        NOVA_CHECK_NEAR(mixer.findVoice(halfId)->volume, 0.5, 1e-5);
        NOVA_CHECK_NEAR(mixer.findVoice(halfId)->pan, -1.0, 1e-5);

        // invalid clip -> voice nahi
        const AudioClip invalid;
        NOVA_CHECK_EQ(mixer.playAt(invalid, near), AudioMixer::kInvalidVoice);
    }

    {
        // mix par 3D voice: pan 1 -> sirf right, attenuation ke saath
        AudioMixer mixer;
        const AudioClip clip = constantClip(1.0f, 100);
        const Vec3 source(2.0f, 0.0f, 0.0f);
        mixer.playAt(clip, source, 1.0f, false, 1.0f, 11.0f);   // att = 0.9, pan = 1

        std::vector<float> out;
        mixer.mix(out, 2);
        NOVA_CHECK_NEAR(out[0], 0.0, kEps);                    // left khaali
        NOVA_CHECK_NEAR(out[1], 0.9, kEps);                    // right = 1.0 * 0.9
        NOVA_CHECK_NEAR(out[3], 0.9, kEps);
    }

    // ============================================================
    //  3D — listener hile to update3D() se pan/volume dobara
    // ============================================================
    {
        AudioMixer mixer;
        const AudioClip clip = constantClip(1.0f, 1000);
        const Vec3 source(5.0f, 0.0f, 0.0f);
        const int id = mixer.playAt(clip, source, 1.0f, false, 1.0f, 10.0f);

        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 1.0f - 4.0f / 9.0f, 1e-5);
        NOVA_CHECK_NEAR(mixer.findVoice(id)->pan, 1.0, 1e-5);

        // listener ko source ke paas le jao -> poora volume
        const Vec3 nearSource(4.5f, 0.0f, 0.0f);
        mixer.setListenerPosition(nearSource);
        mixer.update3D();
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 1.0, 1e-5);
        NOVA_CHECK_NEAR(mixer.findVoice(id)->pan, 1.0, 1e-5);

        // listener ka right vector badlo -> pan palat jaye
        const Vec3 flipped(-1.0f, 0.0f, 0.0f);
        mixer.setListenerRight(flipped);
        mixer.update3D();
        NOVA_CHECK_NEAR(mixer.findVoice(id)->pan, -1.0, 1e-5);

        // listener ko bahut door le jao -> volume 0
        const Vec3 farAway(100.0f, 0.0f, 0.0f);
        mixer.setListenerPosition(farAway);
        mixer.update3D();
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 0.0, 1e-6);
        NOVA_CHECK_EQ(mixer.activeVoices(), 1);

        // wapas paas
        mixer.setListenerPosition(nearSource);
        mixer.update3D();
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 1.0, 1e-5);
    }

    {
        // update3D() baar-baar -> volume compound nahi hota
        AudioMixer mixer;
        const AudioClip clip = constantClip(1.0f, 1000);
        const Vec3 source(5.5f, 0.0f, 0.0f);
        const int id = mixer.playAt(clip, source, 0.8f, false, 1.0f, 10.0f);
        const float first = mixer.findVoice(id)->volume;
        NOVA_CHECK_NEAR(first, 0.4, 1e-5);           // 0.8 * 0.5

        mixer.update3D();
        mixer.update3D();
        mixer.update3D();
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, first, 1e-6);
    }

    {
        // source khud hile -> setVoicePosition + update3D
        AudioMixer mixer;
        const AudioClip clip = constantClip(1.0f, 1000);
        const int id = mixer.playAt(clip, Vec3(5.5f, 0.0f, 0.0f), 1.0f, false, 1.0f, 10.0f);
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 0.5, 1e-5);

        NOVA_CHECK_TRUE(mixer.setVoicePosition(id, Vec3(-5.5f, 0.0f, 0.0f)));
        mixer.update3D();
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 0.5, 1e-5);
        NOVA_CHECK_NEAR(mixer.findVoice(id)->pan, -1.0, 1e-5);

        // aage (z) -> pan 0
        NOVA_CHECK_TRUE(mixer.setVoicePosition(id, Vec3(0.0f, 0.0f, 5.5f)));
        mixer.update3D();
        NOVA_CHECK_NEAR(mixer.findVoice(id)->pan, 0.0, 1e-5);
    }

    {
        // 2D voice update3D se nahi badalti
        AudioMixer mixer;
        const AudioClip clip = constantClip(1.0f, 100);
        const int id = mixer.play(clip, 0.6f, -0.25f, false);

        const Vec3 farAway(500.0f, 0.0f, 0.0f);
        mixer.setListenerPosition(farAway);
        mixer.setListenerRight(Vec3(0.0f, 0.0f, 1.0f));
        mixer.update3D();
        NOVA_CHECK_NEAR(mixer.findVoice(id)->volume, 0.6, 1e-6);
        NOVA_CHECK_NEAR(mixer.findVoice(id)->pan, -0.25, 1e-6);
    }

    // ============================================================
    //  listener — default, normalize, zero vector ignore
    // ============================================================
    {
        AudioMixer mixer;
        const AudioListener& listener = mixer.listener();
        NOVA_CHECK_NEAR(listener.position.x, 0.0, 1e-9);
        NOVA_CHECK_NEAR(listener.position.y, 0.0, 1e-9);
        NOVA_CHECK_NEAR(listener.position.z, 0.0, 1e-9);
        NOVA_CHECK_NEAR(listener.right.x, 1.0, 1e-9);
        NOVA_CHECK_NEAR(listener.right.y, 0.0, 1e-9);

        const Vec3 far(5.0f, 0.0f, 0.0f);
        mixer.setListenerRight(far);
        NOVA_CHECK_NEAR(mixer.listener().right.x, 1.0, 1e-6);    // normalize ho gaya
        NOVA_CHECK_NEAR(mixer.listener().right.length(), 1.0, 1e-6);

        mixer.setListenerRight(Vec3::zero());                    // ignore
        NOVA_CHECK_NEAR(mixer.listener().right.x, 1.0, 1e-6);

        const Vec3 pos(1.0f, 2.0f, 3.0f);
        const Vec3 right(0.0f, 0.0f, 1.0f);
        mixer.setListenerOrientation(pos, right);
        NOVA_CHECK_NEAR(mixer.listener().position.z, 3.0, 1e-6);
        NOVA_CHECK_NEAR(mixer.listener().right.z, 1.0, 1e-6);
    }

    // ============================================================
    //  ek hi clip do voices me — shared_ptr, original mar bhi jaye
    // ============================================================
    {
        AudioMixer mixer;
        int id = 0;
        {
            const AudioClip temp = constantClip(0.5f, 10);
            id = mixer.play(temp, 1.0f, -1.0f, false);
        }   // temp yahan mar gaya

        const AudioVoice* voice = mixer.findVoice(id);
        NOVA_CHECK_TRUE(voice != nullptr);
        NOVA_CHECK_TRUE(voice->clip != nullptr);
        NOVA_CHECK_EQ(voice->clip->frameCount(), 10);

        std::vector<float> out;
        mixer.mix(out, 5);
        NOVA_CHECK_NEAR(out[0], 0.5, kEps);         // clip zinda hai
        NOVA_CHECK_NEAR(out[8], 0.5, kEps);
    }

NOVA_TEST_END()
