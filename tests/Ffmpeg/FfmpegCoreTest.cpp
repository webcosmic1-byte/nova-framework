// ============================================================
//  nova::Ffmpeg core self-check
//
//  Sab kuch OFFLINE hai — koi asli ffmpeg install nahi chahiye.
//  Har test Runner seam (fake) se chalta hai: fake argv record karta
//  hai aur canned stdout/stderr deta hai.
// ============================================================

#include <nova/Ffmpeg.hpp>
#include <nova/Test.hpp>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace nova;
using namespace nova::Ffmpeg;

namespace {

// Fake runner ka record: argv kya gaya, kya wapas aaya
struct FakeRun {
    std::vector<std::string> argv;                    // aakhri call ka argv
    std::vector<std::vector<std::string>> calls;      // saari calls
    int exitCode = 0;
    std::string out;
    std::string err;
    int sleepMs = 0;                                  // thoda der lagane ke liye (Job test)
};

Runner makeRunner(FakeRun& record)
{
    return [&record](const std::vector<std::string>& args) {
        record.argv = args;
        record.calls.push_back(args);
        if (record.sleepMs > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(record.sleepMs));
        }
        ProcessResult result;
        result.exitCode = record.exitCode;
        result.out = record.out;
        result.err = record.err;
        return result;
    };
}

bool has(const std::vector<std::string>& items, const std::string& value)
{
    for (const auto& item : items) {
        if (item == value) {
            return true;
        }
    }
    return false;
}

// index of value in items (-1 = nahi mila)
int indexOf(const std::vector<std::string>& items, const std::string& value)
{
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i] == value) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// canned ffprobe JSON (video + audio stream, fps 30000/1001)
const std::string& probeJsonText()
{
    static const std::string text =
        "{"
        "  \"streams\": ["
        "    { \"index\": 0, \"codec_type\": \"video\", \"codec_name\": \"h264\","
        "      \"codec_long_name\": \"H.264 / AVC / MPEG-4 AVC\", \"profile\": \"High\","
        "      \"pix_fmt\": \"yuv420p\", \"width\": 1280, \"height\": 720,"
        "      \"avg_frame_rate\": \"30000/1001\", \"r_frame_rate\": \"30000/1001\","
        "      \"bit_rate\": \"1500000\", \"duration\": \"12.345\","
        "      \"tags\": { \"language\": \"eng\" } },"
        "    { \"index\": 1, \"codec_type\": \"audio\", \"codec_name\": \"aac\","
        "      \"codec_long_name\": \"AAC (Advanced Audio Coding)\","
        "      \"sample_rate\": \"48000\", \"channels\": 2,"
        "      \"bit_rate\": \"128000\", \"duration\": \"12.345\" }"
        "  ],"
        "  \"format\": { \"format_name\": \"mp4\", \"format_long_name\": \"QuickTime / MOV\","
        "     \"duration\": \"12.345000\", \"size\": \"2000000\", \"bit_rate\": \"1295000\","
        "     \"tags\": { \"title\": \"Demo clip\", \"artist\": \"Nova\" } }"
        "}";
    return text;
}

} // namespace

NOVA_TEST_MAIN("nova::Ffmpeg core")

    // ========================================================
    //  1. Command — har method sahi flag jodta hai
    // ========================================================
    {
        Command cmd;
        cmd.input("in.mp4")
            .output("out.mp4")
            .format("mp4")
            .videoCodec("libx264")
            .audioCodec("aac")
            .crf(23)
            .preset("fast")
            .videoBitrate("1500k")
            .audioBitrate("128k")
            .resolution(1280, 720)
            .fps(30)
            .pixelFormat("yuv420p")
            .videoFilter("scale=640:360")
            .audioFilter("volume=0.5")
            .metadata("title", "Demo")
            .noAudio()
            .overwrite()
            .duration(5)
            .start(1.5)
            .frames(100)
            .threads(4)
            .movflagsFaststart()
            .progress()
            .quiet()
            .arg("-loglevel");

        const std::vector<std::string> expected = {
            "-i", "in.mp4",
            "-f", "mp4",
            "-c:v", "libx264",
            "-c:a", "aac",
            "-crf", "23",
            "-preset", "fast",
            "-b:v", "1500k",
            "-b:a", "128k",
            "-s", "1280x720",
            "-r", "30",
            "-pix_fmt", "yuv420p",
            "-vf", "scale=640:360",
            "-af", "volume=0.5",
            "-metadata", "title=Demo",
            "-an",
            "-y",
            "-t", "5",
            "-ss", "1.5",
            "-frames:v", "100",
            "-threads", "4",
            "-movflags", "+faststart",
            "-progress", "pipe:1",
            "-nostats",
            "-hide_banner",
            "-v", "error",
            "-loglevel",
        };

        NOVA_CHECK_EQ(cmd.args().size(), expected.size());
        for (std::size_t i = 0; i < expected.size() && i < cmd.args().size(); ++i) {
            NOVA_CHECK_STR_EQ(cmd.args()[i], expected[i]);
        }

        NOVA_CHECK_STR_EQ(cmd.outputPath(), "out.mp4");

        // args() me binary nahi, output nahi
        NOVA_CHECK_FALSE(has(cmd.args(), "ffmpeg"));
        NOVA_CHECK_FALSE(has(cmd.args(), "out.mp4"));

        // argv() = binary + args + output
        const std::vector<std::string> argv = cmd.argv();
        NOVA_CHECK_EQ(argv.size(), cmd.args().size() + 2);
        NOVA_CHECK_STR_EQ(argv[0], "ffmpeg");
        NOVA_CHECK_STR_EQ(argv.back(), "out.mp4");
        NOVA_CHECK_STR_EQ(argv[1], "-i");
        NOVA_CHECK_STR_EQ(argv[2], "in.mp4");
    }

    // ---- overwrite(false) -> -n, noVideo -> -vn, args(vector) ----
    {
        Command cmd;
        const std::vector<std::string> extra = {"-xerror", "-loglevel", "warning"};
        cmd.noVideo().overwrite(false).args(extra).arg("-nostdin");

        NOVA_CHECK_STR_EQ(cmd.args()[0], "-vn");
        NOVA_CHECK_STR_EQ(cmd.args()[1], "-n");
        NOVA_CHECK_EQ(cmd.args().size(), 6u);
        NOVA_CHECK_STR_EQ(cmd.args()[2], "-xerror");
        NOVA_CHECK_STR_EQ(cmd.args()[5], "-nostdin");

        // khaali Command -> argv me sirf binary
        const Command blank;
        NOVA_CHECK_EQ(blank.argv().size(), 1u);
        NOVA_CHECK_STR_EQ(blank.argv()[0], "ffmpeg");
        NOVA_CHECK_STR_EQ(blank.outputPath(), "");
    }

    // ---- ordering: input pehle, output aakhir me ----
    {
        Command cmd;
        cmd.input("a.mp4").input("b.mp4").filterComplex("[0:v][1:v]overlay=10:10").output("out.mp4");

        const std::vector<std::string> argv = cmd.argv();
        NOVA_CHECK_STR_EQ(argv[0], "ffmpeg");
        NOVA_CHECK_EQ(indexOf(argv, "-i"), 1);
        NOVA_CHECK_EQ(indexOf(argv, "-filter_complex"), 5);
        NOVA_CHECK_STR_EQ(argv.back(), "out.mp4");
    }

    // ---- toString() shell-quoted ----
    {
        Command cmd;
        cmd.input("my video.mp4").output("out.mp4").videoCodec("libx264");

        const std::string line = cmd.toString();
#if defined(_WIN32)
        // Windows par nova::Process::joinCommand double quotes lagata hai
        NOVA_CHECK_TRUE(line.find("ffmpeg -i \"my video.mp4\" -c:v libx264 out.mp4") != std::string::npos);
#else
        NOVA_CHECK_TRUE(line.find("ffmpeg -i 'my video.mp4' -c:v libx264 out.mp4") != std::string::npos);
#endif
    }

    // ---- filters(): video -> -vf, audio -> -af, dono -> dono flags ----
    {
        Filters videoOnly;
        videoOnly.scale(640, 360);

        Filters audioOnly;
        audioOnly.volume(0.5);

        Filters both;
        both.scale(640, 360).volume(0.5).loudnorm();

        Command v;
        v.filters(videoOnly);
        NOVA_CHECK_EQ(indexOf(v.args(), "-vf"), 0);
        NOVA_CHECK_STR_EQ(v.args()[1], "scale=640:360");
        NOVA_CHECK_EQ(indexOf(v.args(), "-af"), -1);

        Command a;
        a.filters(audioOnly);
        NOVA_CHECK_EQ(indexOf(a.args(), "-af"), 0);
        NOVA_CHECK_EQ(indexOf(a.args(), "-vf"), -1);

        Command b;
        b.filters(both);
        NOVA_CHECK_EQ(indexOf(b.args(), "-vf"), 0);
        NOVA_CHECK_STR_EQ(b.args()[1], "scale=640:360");
        NOVA_CHECK_EQ(indexOf(b.args(), "-af"), 2);
        NOVA_CHECK_STR_EQ(b.args()[3], "volume=0.5,loudnorm");
    }

    // ========================================================
    //  2. Filters — chaining + escaping
    // ========================================================
    {
        Filters f;
        NOVA_CHECK_TRUE(f.empty());
        NOVA_CHECK_STR_EQ(f.toString(), "");

        f.scale(1280, 720).fps(30).format("yuv420p");
        NOVA_CHECK_FALSE(f.empty());
        NOVA_CHECK_STR_EQ(f.video(), "scale=1280:720,fps=30,format=yuv420p");
        NOVA_CHECK_STR_EQ(f.audio(), "");
        NOVA_CHECK_STR_EQ(f.toString(), "scale=1280:720,fps=30,format=yuv420p");
        NOVA_CHECK_EQ(f.videoList().size(), 3u);
        NOVA_CHECK_EQ(f.audioList().size(), 0u);
    }

    {
        Filters f;
        f.scaleWidth(640).scaleHeight(480).crop(100, 50).crop(100, 50, 10, 20);
        NOVA_CHECK_STR_EQ(f.video(), "scale=640:-2,scale=-2:480,crop=100:50:0:0,crop=100:50:10:20");
    }

    {
        Filters f;
        f.hflip().vflip().rotate(90);
        NOVA_CHECK_STR_EQ(f.video(), "hflip,vflip,rotate=1.570796");

        Filters g;
        g.rotate(180);
        NOVA_CHECK_STR_EQ(g.video(), "rotate=3.141593");
    }

    {
        Filters f;
        f.trim(1, 2.5).fade(0, 1).fade(5, 2, true).overlay().overlay("5:5");
        NOVA_CHECK_STR_EQ(f.video(),
                          "trim=start=1:end=2.5,fade=t=in:st=0:d=1,fade=t=out:st=5:d=2,overlay=10:10,overlay=5:5");
    }

    {
        Filters f;
        f.volume(0.8).loudnorm().atempo(1.25).atempo(3.0).atempo(0.1);
        // atempo 0.5..2.0 me clamp hota hai
        NOVA_CHECK_STR_EQ(f.audio(), "volume=0.8,loudnorm,atempo=1.25,atempo=2,atempo=0.5");
        NOVA_CHECK_STR_EQ(f.video(), "");
        // sirf audio -> toString wahi
        NOVA_CHECK_STR_EQ(f.toString(), "volume=0.8,loudnorm,atempo=1.25,atempo=2,atempo=0.5");
        NOVA_CHECK_EQ(f.audioList().size(), 5u);
    }

    {
        Filters f;
        f.scale(640, 360).volume(0.5);
        NOVA_CHECK_STR_EQ(f.toString(), "video=scale=640:360,audio=volume=0.5");
    }

    // ---- drawtext / subtitles escaping ----
    {
        Filters f;
        f.drawtext("Hello World");
        NOVA_CHECK_STR_EQ(f.video(), "drawtext=text='Hello World'");

        Filters g;
        g.drawtext("Time: 10' o clock, 100% done", "fontsize=24:fontcolor=white");
        NOVA_CHECK_STR_EQ(g.video(),
                          "drawtext=text='Time\\: 10\\' o clock\\, 100\\% done':fontsize=24:fontcolor=white");

        Filters h;
        h.subtitles("/tmp/sub.srt");
        NOVA_CHECK_STR_EQ(h.video(), "subtitles=/tmp/sub.srt");

        // Windows-style path: ':' escape hota hai
        Filters w;
        w.subtitles("C:/subs/sub.srt");
        NOVA_CHECK_STR_EQ(w.video(), "subtitles=C\\:/subs/sub.srt");

        Filters raw;
        raw.add("eq=brightness=0.1:contrast=1.2");
        NOVA_CHECK_STR_EQ(raw.video(), "eq=brightness=0.1:contrast=1.2");

        NOVA_CHECK_STR_EQ(escapeDrawtext("a:b"), "a\\:b");
        NOVA_CHECK_STR_EQ(escapeFilterArg("/a/b.srt"), "/a/b.srt");
    }

    // ========================================================
    //  3. Progress parsing
    // ========================================================
    {
        // out_time_ms asal me microseconds hota hai (ffmpeg ka purana bug)
        const Progress p = parseProgressLine("out_time_ms=2500000", 10.0);
        NOVA_CHECK_NEAR(p.seconds, 2.5, 1e-6);
        NOVA_CHECK_EQ(p.percent, 25);
        NOVA_CHECK_FALSE(p.done);

        const Progress q = parseProgressLine("out_time_us=1000000", 4.0);
        NOVA_CHECK_NEAR(q.seconds, 1.0, 1e-6);
        NOVA_CHECK_EQ(q.percent, 25);

        const Progress t = parseProgressLine("out_time=00:00:04.500000", 0.0);
        NOVA_CHECK_NEAR(t.seconds, 4.5, 1e-6);

        const Progress f = parseProgressLine("frame=120", 0.0);
        NOVA_CHECK_EQ(f.frame, 120);

        const Progress r = parseProgressLine("fps=29.97", 0.0);
        NOVA_CHECK_NEAR(r.fps, 29.97, 1e-6);

        const Progress s = parseProgressLine("speed=1.5x", 0.0);
        NOVA_CHECK_NEAR(s.speed, 1.5, 1e-6);

        const Progress na = parseProgressLine("speed=N/A", 0.0);
        NOVA_CHECK_NEAR(na.speed, 0.0, 1e-9);

        const Progress b = parseProgressLine("bit_rate=128000", 0.0);
        NOVA_CHECK_EQ(b.bitrate, 128000LL);

        const Progress e = parseProgressLine("progress=end", 0.0);
        NOVA_CHECK_TRUE(e.done);
        NOVA_CHECK_EQ(e.percent, 100);

        const Progress c = parseProgressLine("progress=continue", 0.0);
        NOVA_CHECK_FALSE(c.done);

        // kachra line chup-chaap ignore
        const Progress junk = parseProgressLine("kuch bhi", 10.0);
        NOVA_CHECK_NEAR(junk.seconds, 0.0, 1e-9);
    }

    {
        const std::string block =
            "frame=60\n"
            "fps=25.00\n"
            "stream_0_0_q=28.0\n"
            "bitrate=N/A\n"
            "total_size=123456\n"
            "out_time_us=4000000\n"
            "out_time_ms=4000000\n"
            "out_time=00:00:04.000000\n"
            "dup_frames=0\n"
            "drop_frames=0\n"
            "speed=1.5x\n"
            "progress=continue\n";

        const Progress p = parseProgressBlock(block, 20.0);
        NOVA_CHECK_NEAR(p.seconds, 4.0, 1e-6);
        NOVA_CHECK_EQ(p.frame, 60);
        NOVA_CHECK_NEAR(p.fps, 25.0, 1e-6);
        NOVA_CHECK_NEAR(p.speed, 1.5, 1e-6);
        NOVA_CHECK_EQ(p.percent, 20);
        NOVA_CHECK_FALSE(p.done);

        // percent 100 se zyada nahi
        const Progress over = parseProgressBlock(block, 2.0);
        NOVA_CHECK_EQ(over.percent, 100);

        // totalDuration 0 -> percent 0
        const Progress noTotal = parseProgressBlock(block, 0.0);
        NOVA_CHECK_EQ(noTotal.percent, 0);

        // aakhir me progress=end
        Progress done = parseProgressBlock(block + "progress=end\n", 20.0);
        NOVA_CHECK_TRUE(done.done);
        NOVA_CHECK_EQ(done.percent, 100);
    }

    // ========================================================
    //  4. parseProbeJson — ffprobe JSON -> MediaInfo
    // ========================================================
    {
        Json json;
        NOVA_CHECK_TRUE(Json::tryParse(probeJsonText(), json));

        const MediaInfo info = parseProbeJson(json, "/tmp/clip.mp4");
        NOVA_CHECK_TRUE(info.ok());
        NOVA_CHECK_STR_EQ(info.path, "/tmp/clip.mp4");
        NOVA_CHECK_STR_EQ(info.formatName, "mp4");
        NOVA_CHECK_STR_EQ(info.formatLongName, "QuickTime / MOV");
        NOVA_CHECK_NEAR(info.duration, 12.345, 1e-6);
        NOVA_CHECK_EQ(info.size, 2000000LL);
        NOVA_CHECK_EQ(info.bitRate, 1295000LL);

        NOVA_CHECK_EQ(info.streams.size(), 2u);
        NOVA_CHECK_STR_EQ(info.tags.at("title"), "Demo clip");
        NOVA_CHECK_STR_EQ(info.tags.at("artist"), "Nova");

        const MediaStream* v = info.video();
        NOVA_CHECK_TRUE(v != nullptr);
        if (v != nullptr) {
            NOVA_CHECK_EQ(v->index, 0);
            NOVA_CHECK_STR_EQ(v->type, "video");
            NOVA_CHECK_STR_EQ(v->codec, "h264");
            NOVA_CHECK_STR_EQ(v->codecLong, "H.264 / AVC / MPEG-4 AVC");
            NOVA_CHECK_STR_EQ(v->profile, "High");
            NOVA_CHECK_STR_EQ(v->pixelFormat, "yuv420p");
            NOVA_CHECK_EQ(v->width, 1280);
            NOVA_CHECK_EQ(v->height, 720);
            NOVA_CHECK_NEAR(v->fps, 29.97002997, 1e-4);          // "30000/1001"
            NOVA_CHECK_EQ(v->bitRate, 1500000LL);
            NOVA_CHECK_NEAR(v->duration, 12.345, 1e-6);
            NOVA_CHECK_STR_EQ(v->tags.at("language"), "eng");
        }

        const MediaStream* a = info.audio();
        NOVA_CHECK_TRUE(a != nullptr);
        if (a != nullptr) {
            NOVA_CHECK_EQ(a->index, 1);
            NOVA_CHECK_STR_EQ(a->codec, "aac");
            NOVA_CHECK_EQ(a->sampleRate, 48000);
            NOVA_CHECK_EQ(a->channels, 2);
            NOVA_CHECK_EQ(a->bitRate, 128000LL);
        }

        NOVA_CHECK_EQ(info.streamsOf("video").size(), 1u);
        NOVA_CHECK_EQ(info.streamsOf("audio").size(), 1u);
        NOVA_CHECK_EQ(info.streamsOf("subtitle").size(), 0u);

        NOVA_CHECK_STR_EQ(info.describe(), "mp4, 12.3s, 1280x720, h264, 29.97 fps, audio aac 48k stereo");

        // raw JSON poora hi rakha hai
        NOVA_CHECK_TRUE(info.raw.contains("streams"));
    }

    // ---- khaali / adhoora JSON ----
    {
        const MediaInfo empty = parseProbeJson(Json::object(), "x");
        NOVA_CHECK_FALSE(empty.ok());
        NOVA_CHECK_TRUE(empty.video() == nullptr);
        NOVA_CHECK_TRUE(empty.audio() == nullptr);
        NOVA_CHECK_STR_EQ(empty.describe(), "");

        // duration format me nahi, stream me hai -> stream se le lo
        Json json;
        NOVA_CHECK_TRUE(Json::tryParse(
            "{\"streams\":[{\"index\":0,\"codec_type\":\"audio\",\"codec_name\":\"mp3\","
            "\"sample_rate\":\"44100\",\"channels\":1,\"duration\":\"3.5\"}],"
            "\"format\":{\"format_name\":\"mp3\"}}",
            json));
        const MediaInfo info = parseProbeJson(json, "a.mp3");
        NOVA_CHECK_TRUE(info.ok());
        NOVA_CHECK_NEAR(info.duration, 3.5, 1e-6);
        NOVA_CHECK_TRUE(info.video() == nullptr);
        NOVA_CHECK_STR_EQ(info.describe(), "mp3, 3.5s, audio mp3 44k mono");
    }

    // ========================================================
    //  5. probeWithRunner — sahi ffprobe argv jaata hai
    // ========================================================
    {
        FakeRun record;
        record.out = probeJsonText();

        const MediaInfo info = probeWithRunner("/tmp/clip.mp4", makeRunner(record));
        NOVA_CHECK_TRUE(info.ok());

        const std::vector<std::string> expected = {"ffprobe", "-v", "error", "-print_format", "json",
                                                   "-show_format", "-show_streams", "-i", "/tmp/clip.mp4"};
        NOVA_CHECK_EQ(record.argv.size(), expected.size());
        for (std::size_t i = 0; i < expected.size() && i < record.argv.size(); ++i) {
            NOVA_CHECK_STR_EQ(record.argv[i], expected[i]);
        }
        NOVA_CHECK_STR_EQ(info.path, "/tmp/clip.mp4");

        // fail -> FfmpegError
        FakeRun bad;
        bad.exitCode = 1;
        bad.err = "/tmp/nahi-hai.mp4: No such file or directory\n";
        bool threw = false;
        int code = 0;
        std::string tail;
        try {
            probeWithRunner("/tmp/nahi-hai.mp4", makeRunner(bad));
        } catch (const FfmpegError& e) {
            threw = true;
            code = e.exitCode();
            tail = e.stderrTail();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_EQ(code, 1);
        NOVA_CHECK_TRUE(tail.find("No such file") != std::string::npos);

        // JSON hi nahi aaya -> FfmpegError
        FakeRun garbage;
        garbage.out = "ye json nahi hai";
        NOVA_CHECK_THROWS(probeWithRunner("/tmp/x.mp4", makeRunner(garbage)));
    }

    // ========================================================
    //  6. Command::run — success / failure (fake runner se)
    // ========================================================
    {
        FakeRun record;
        record.out = "out.mp4 ban gaya\n";
        setRunner(makeRunner(record));

        Command cmd;
        cmd.input("in.mp4").output("out.mp4").videoCodec("libx264").crf(23);

        const ProcessResult result = cmd.run();
        NOVA_CHECK_TRUE(result.ok());
        NOVA_CHECK_EQ(result.exitCode, 0);
        NOVA_CHECK_STR_EQ(result.out, "out.mp4 ban gaya\n");

        // fake ko wahi argv mila jo argv() deta hai
        const std::vector<std::string> expected = {"ffmpeg", "-i", "in.mp4", "-c:v", "libx264",
                                                   "-crf", "23", "out.mp4"};
        NOVA_CHECK_EQ(record.argv.size(), expected.size());
        for (std::size_t i = 0; i < expected.size() && i < record.argv.size(); ++i) {
            NOVA_CHECK_STR_EQ(record.argv[i], expected[i]);
        }
        NOVA_CHECK_EQ(record.calls.size(), 1u);

        setRunner(nullptr);
    }

    {
        FakeRun record;
        record.exitCode = 1;
        record.err = "ffmpeg version 6.1.1\n[libx264 @ 0x55] height not divisible by 2 (721x404)\nError opening output\n";
        setRunner(makeRunner(record));

        Command cmd;
        cmd.input("in.mp4").output("out.mp4").videoCodec("libx264");

        bool threw = false;
        int code = 0;
        std::string tail;
        std::string what;
        try {
            cmd.run();
        } catch (const FfmpegError& e) {
            threw = true;
            code = e.exitCode();
            tail = e.stderrTail();
            what = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_EQ(code, 1);
        NOVA_CHECK_STR_EQ(tail, record.err);            // chhota hai, poora aata hai
        NOVA_CHECK_TRUE(what.find("exit code 1") != std::string::npos);
        // message me stderr ka aakhri line aata hai (asli error)
        NOVA_CHECK_TRUE(what.find("Error opening output") != std::string::npos);

        // FfmpegError ek std::runtime_error bhi hai
        bool caughtAsStd = false;
        try {
            cmd.run();
        } catch (const std::runtime_error&) {
            caughtAsStd = true;
        }
        NOVA_CHECK_TRUE(caughtAsStd);

        setRunner(nullptr);
    }

    // ---- lamba stderr -> tail chhota hota hai ----
    {
        const std::string longText(5000, 'x');
        NOVA_CHECK_EQ(tailOf(longText, 100).size(), 103u);
        NOVA_CHECK_EQ(tailOf("chhota", 100), "chhota");
        NOVA_CHECK_STR_EQ(firstLineOf("\n\n  pehla line \r\n dusra"), "pehla line");
        NOVA_CHECK_STR_EQ(lastLineOf("pehla\naakhri  \r\n\n"), "aakhri");
        NOVA_CHECK_STR_EQ(lastLineOf(""), "");
    }

    // ---- run(onProgress): har progress line par callback ----
    {
        FakeRun record;
        record.out =
            "frame=10\n"
            "fps=25\n"
            "out_time_ms=500000\n"
            "speed=2x\n"
            "progress=continue\n"
            "frame=20\n"
            "out_time_ms=1000000\n"
            "progress=end\n";
        setRunner(makeRunner(record));

        int calls = 0;
        int lastFrame = 0;
        double lastSeconds = 0;
        bool sawDone = false;

        Command cmd;
        cmd.input("in.mp4").output("out.mp4").progress();

        const ProcessResult result = cmd.run([&calls, &lastFrame, &lastSeconds, &sawDone](const Progress& p) {
            ++calls;
            lastFrame = p.frame;
            lastSeconds = p.seconds;
            if (p.done) {
                sawDone = true;
            }
        });
        NOVA_CHECK_TRUE(result.ok());
        NOVA_CHECK_EQ(calls, 8);
        NOVA_CHECK_EQ(lastFrame, 20);
        NOVA_CHECK_NEAR(lastSeconds, 1.0, 1e-6);
        NOVA_CHECK_TRUE(sawDone);

        setRunner(nullptr);
    }

    // ========================================================
    //  7. setRunner round-trip + binary settings
    // ========================================================
    {
        FakeRun record;
        record.out = "ffmpeg version 6.1.1 Copyright (c) 2000-2023 the FFmpeg developers\nbuilt with gcc 12\n";

        setRunner(makeRunner(record));
        NOVA_CHECK_TRUE(static_cast<bool>(runner()));

        const std::string firstLine = version();
        NOVA_CHECK_STR_EQ(firstLine, "ffmpeg version 6.1.1 Copyright (c) 2000-2023 the FFmpeg developers");
        NOVA_CHECK_EQ(record.argv.size(), 2u);
        NOVA_CHECK_STR_EQ(record.argv[0], "ffmpeg");
        NOVA_CHECK_STR_EQ(record.argv[1], "-version");

        // custom binary naam argv[0] me jaata hai
        setBinary("ffmpeg-custom");
        NOVA_CHECK_STR_EQ(binary(), "ffmpeg-custom");
        Command cmd;
        cmd.input("a.mp4").output("b.mp4");
        NOVA_CHECK_STR_EQ(cmd.argv()[0], "ffmpeg-custom");
        setBinary("ffmpeg");
        NOVA_CHECK_STR_EQ(binary(), "ffmpeg");

        setProbeBinary("ffprobe-custom");
        NOVA_CHECK_STR_EQ(probeBinary(), "ffprobe-custom");
        FakeRun probeRecord;
        probeRecord.out = probeJsonText();
        probeWithRunner("/tmp/x.mp4", makeRunner(probeRecord));
        NOVA_CHECK_STR_EQ(probeRecord.argv[0], "ffprobe-custom");
        setProbeBinary("ffprobe");
        NOVA_CHECK_STR_EQ(probeBinary(), "ffprobe");

        // runner(null) -> wapas default (nova::Process::run) — is sandbox me
        // aisa binary nahi hai, isliye process chal hi nahi paata
        setRunner(nullptr);
        const ProcessResult missing = runner()({"nova-ffmpeg-bilkul-nahi-hai", "-version"});
        NOVA_CHECK_TRUE(missing.exitCode != 0);
        NOVA_CHECK_STR_EQ(missing.out, "");
    }

    {
        // is sandbox/CI me ffmpeg install nahi hai
        setBinary("nova-ffmpeg-bilkul-nahi-hai");
        NOVA_CHECK_FALSE(available());
        setBinary("ffmpeg");
        NOVA_CHECK_STR_EQ(binary(), "ffmpeg");
    }

    // ========================================================
    //  8. Job — background run, progress, cancel
    // ========================================================
    {
        Job empty;
        NOVA_CHECK_FALSE(empty.valid());
        NOVA_CHECK_FALSE(empty.running());
        NOVA_CHECK_FALSE(empty.done());
        NOVA_CHECK_TRUE(empty.wait(10));              // kuch chal hi nahi raha
        NOVA_CHECK_EQ(empty.exitCode(), -1);
        NOVA_CHECK_STR_EQ(empty.error(), "");
        NOVA_CHECK_STR_EQ(empty.stderrText(), "");
        empty.cancel();                                // no-op, crash nahi
        NOVA_CHECK_FALSE(empty.valid());
    }

    {
        FakeRun record;
        record.out =
            "frame=10\n"
            "fps=25\n"
            "out_time_ms=500000\n"
            "speed=2x\n"
            "progress=continue\n";
        record.sleepMs = 150;
        setRunner(makeRunner(record));

        std::atomic<int> progressCalls(0);
        std::atomic<int> lastFrame(0);

        Command cmd;
        cmd.input("in.mp4").output("out.mp4").videoCodec("libx264").progress();

        Job job = Job::start(cmd, [&progressCalls, &lastFrame](const Progress& p) {
            progressCalls.fetch_add(1);
            lastFrame.store(p.frame);
        });

        NOVA_CHECK_TRUE(job.valid());
        NOVA_CHECK_TRUE(job.running());
        NOVA_CHECK_FALSE(job.done());

        NOVA_CHECK_TRUE(job.wait(5000));
        NOVA_CHECK_TRUE(job.done());
        NOVA_CHECK_FALSE(job.running());
        NOVA_CHECK_EQ(job.exitCode(), 0);
        NOVA_CHECK_TRUE(job.error().empty());
        NOVA_CHECK_STR_EQ(job.stderrText(), "");

        NOVA_CHECK_EQ(progressCalls.load(), 5);
        NOVA_CHECK_EQ(lastFrame.load(), 10);

        const Progress last = job.progress();
        NOVA_CHECK_EQ(last.frame, 10);
        NOVA_CHECK_NEAR(last.seconds, 0.5, 1e-6);
        NOVA_CHECK_NEAR(last.fps, 25.0, 1e-6);
        NOVA_CHECK_NEAR(last.speed, 2.0, 1e-6);

        // fake ko poora argv mila
        NOVA_CHECK_STR_EQ(record.argv[0], "ffmpeg");
        NOVA_CHECK_STR_EQ(record.argv[1], "-i");
        NOVA_CHECK_STR_EQ(record.argv.back(), "out.mp4");

        setRunner(nullptr);
    }

    // ---- Job: fail hone par error + exitCode ----
    {
        FakeRun record;
        record.exitCode = 1;
        record.err = "Unknown encoder 'libx999'\n";
        record.sleepMs = 20;
        setRunner(makeRunner(record));

        Command cmd;
        cmd.input("in.mp4").output("out.mp4").videoCodec("libx999");

        Job job = Job::start(cmd);
        NOVA_CHECK_TRUE(job.wait(5000));
        NOVA_CHECK_TRUE(job.done());
        NOVA_CHECK_EQ(job.exitCode(), 1);
        NOVA_CHECK_TRUE(job.error().find("Unknown encoder") != std::string::npos);
        NOVA_CHECK_STR_EQ(job.stderrText(), "Unknown encoder 'libx999'\n");

        setRunner(nullptr);
    }

    // ---- Job: cancel ----
    {
        FakeRun record;
        record.out = "frame=1\n";
        record.sleepMs = 300;
        setRunner(makeRunner(record));

        Command cmd;
        cmd.input("in.mp4").output("out.mp4");

        Job job = Job::start(cmd);
        NOVA_CHECK_TRUE(job.valid());
        NOVA_CHECK_TRUE(job.running());
        NOVA_CHECK_FALSE(job.done());

        job.cancel();                                  // thread join ho jaata hai

        NOVA_CHECK_TRUE(job.done());
        NOVA_CHECK_FALSE(job.running());
        NOVA_CHECK_STR_EQ(job.error(), "cancelled");

        job.cancel();                                  // dobara cancel -> koi dikkat nahi
        NOVA_CHECK_TRUE(job.done());

        setRunner(nullptr);
    }

    // ---- Job: wait(timeout) timeout par false deta hai ----
    {
        FakeRun record;
        record.sleepMs = 400;
        setRunner(makeRunner(record));

        Command cmd;
        cmd.input("in.mp4").output("out.mp4");

        Job job = Job::start(cmd);
        NOVA_CHECK_FALSE(job.wait(20));                // abhi khatam nahi hua
        NOVA_CHECK_FALSE(job.done());
        NOVA_CHECK_TRUE(job.wait(5000));               // ab khatam
        NOVA_CHECK_TRUE(job.done());
        NOVA_CHECK_EQ(job.exitCode(), 0);

        setRunner(nullptr);
    }

    // ---- Job move ----
    {
        FakeRun record;
        record.sleepMs = 10;
        setRunner(makeRunner(record));

        Command cmd;
        cmd.input("in.mp4").output("out.mp4");

        Job first = Job::start(cmd);
        Job second = std::move(first);
        NOVA_CHECK_TRUE(second.valid());
        NOVA_CHECK_TRUE(second.wait(5000));
        NOVA_CHECK_EQ(second.exitCode(), 0);

        setRunner(nullptr);
    }

NOVA_TEST_END();
