// ============================================================
//  tests/Ffmpeg/FfmpegOpsTest.cpp — nova::Ffmpeg ke convenience ops
//
//  Ye test poora OFFLINE hai: ffmpeg install hona zaroori nahi.
//  Hum sirf argv dekhte hai jo Ops helper banata hai (Command::args()).
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/Ffmpeg/Ops.hpp>
#include <nova/Test.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace nova::Ffmpeg;

namespace {

// args ko ek line me (debug/print ke liye)
std::string joinedArgs(const std::vector<std::string>& args)
{
    std::string line;
    for (const std::string& a : args) {
        if (!line.empty()) line += " ";
        line += a;
    }
    return line;
}

// bilkul yahi token hai?
bool hasToken(const std::vector<std::string>& args, const std::string& token)
{
    for (const std::string& a : args) {
        if (a == token) return true;
    }
    return false;
}

// pehli occurrence ka index (-1 = nahi mila)
int indexOfToken(const std::vector<std::string>& args, const std::string& token)
{
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == token) return static_cast<int>(i);
    }
    return -1;
}

// "-crf" ke turant baad "23" hai?
bool hasPair(const std::vector<std::string>& args, const std::string& flag,
             const std::string& value)
{
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == flag && args[i + 1] == value) return true;
    }
    return false;
}

// flag ke baad ki value (pehli baar), warna khaali
std::string valueOfFlag(const std::vector<std::string>& args, const std::string& flag)
{
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == flag) return args[i + 1];
    }
    return std::string();
}

// kisi bhi token me ye text hai?
bool anyContains(const std::vector<std::string>& args, const std::string& part)
{
    for (const std::string& a : args) {
        if (a.find(part) != std::string::npos) return true;
    }
    return false;
}

bool textContains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// NOTE (merge fix): part 1 ka Command output ko alag rakhta hai —
//   args() = binary ke bina, output ke bina
//   argv() = {binary, ...args, output}
// (dekho include/nova/Ffmpeg/Command.hpp aur FfmpegCoreTest.cpp)
// Isliye "output sabse aakhir me" wala check argv().back() par hota hai,
// aur argv().size() == args().size() + 2 (binary + output).

} // namespace

NOVA_TEST_MAIN("nova::Ffmpeg Ops")
{
    // ============================================================
    //  1. TranscodeOptions ke defaults
    // ============================================================
    {
        TranscodeOptions opts;
        NOVA_CHECK_STR_EQ(opts.videoCodec, "libx264");
        NOVA_CHECK_STR_EQ(opts.audioCodec, "aac");
        NOVA_CHECK_EQ(opts.crf, 23);
        NOVA_CHECK_STR_EQ(opts.preset, "medium");
        NOVA_CHECK_EQ(opts.width, 0);
        NOVA_CHECK_EQ(opts.height, 0);
        NOVA_CHECK_NEAR(opts.fps, 0.0, 1e-9);
        NOVA_CHECK_TRUE(opts.videoBitrate.empty());
        NOVA_CHECK_TRUE(opts.audioBitrate.empty());
        NOVA_CHECK_TRUE(opts.faststart);
        NOVA_CHECK_FALSE(opts.noAudio);
        NOVA_CHECK_FALSE(opts.noVideo);
        NOVA_CHECK_NEAR(opts.start, 0.0, 1e-9);
        NOVA_CHECK_NEAR(opts.duration, 0.0, 1e-9);
        NOVA_CHECK_TRUE(opts.extraArgs.empty());
    }

    // ============================================================
    //  2. transcode() — defaults
    // ============================================================
    {
        const Command cmd = transcode("in.mp4", "out.mp4");
        const std::vector<std::string> args = cmd.args();

        NOVA_CHECK_TRUE(hasToken(args, "-y"));
        NOVA_CHECK_TRUE(hasPair(args, "-i", "in.mp4"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "libx264"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "aac"));
        NOVA_CHECK_TRUE(hasPair(args, "-crf", "23"));
        NOVA_CHECK_TRUE(hasPair(args, "-preset", "medium"));
        NOVA_CHECK_TRUE(hasPair(args, "-movflags", "+faststart"));
        NOVA_CHECK_FALSE(hasToken(args, "-ss"));
        NOVA_CHECK_FALSE(hasToken(args, "-t"));
        NOVA_CHECK_FALSE(hasToken(args, "-an"));
        NOVA_CHECK_FALSE(hasToken(args, "-vn"));
        NOVA_CHECK_FALSE(hasToken(args, "-vf"));
        NOVA_CHECK_FALSE(hasToken(args, "-b:v"));

        // input pehle, output sabse aakhir me
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-c:v"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "out.mp4");
        NOVA_CHECK_STR_EQ(cmd.outputPath(), "out.mp4");
    }

    // ============================================================
    //  3. transcode() — har option
    // ============================================================
    {
        TranscodeOptions opts;
        opts.videoCodec = "libvpx-vp9";
        opts.audioCodec = "libopus";
        opts.crf = 30;
        opts.preset = "slow";
        opts.width = 1280;
        opts.height = 720;
        opts.fps = 24;
        opts.audioBitrate = "128k";
        opts.start = 5;
        opts.duration = 10;
        opts.extraArgs.push_back("-tune");
        opts.extraArgs.push_back("film");

        const Command cmd = transcode("in.mkv", "out.webm", opts);
        const std::vector<std::string> args = cmd.args();

        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "libvpx-vp9"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "libopus"));
        NOVA_CHECK_TRUE(hasPair(args, "-crf", "30"));
        NOVA_CHECK_TRUE(hasPair(args, "-preset", "slow"));
        NOVA_CHECK_TRUE(hasPair(args, "-b:a", "128k"));
        NOVA_CHECK_TRUE(hasPair(args, "-r", "24"));
        NOVA_CHECK_TRUE(anyContains(args, "scale=1280:720"));

        // -ss input se pehle, -t input ke baad
        NOVA_CHECK_TRUE(hasPair(args, "-ss", "5"));
        NOVA_CHECK_TRUE(hasPair(args, "-t", "10"));
        NOVA_CHECK_LT(indexOfToken(args, "-ss"), indexOfToken(args, "-i"));
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-t"));

        // extraArgs sabse aakhir me, output se pehle
        NOVA_CHECK_TRUE(hasPair(args, "-tune", "film"));
        NOVA_CHECK_LT(indexOfToken(args, "-tune"), static_cast<int>(args.size()) - 1);
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "out.webm");
    }

    // ============================================================
    //  4. transcode() — bitrate mode, noVideo / noAudio, faststart off
    // ============================================================
    {
        TranscodeOptions opts;
        opts.videoBitrate = "4M";
        const std::vector<std::string> args = transcode("a.mp4", "b.mp4", opts).args();
        NOVA_CHECK_TRUE(hasPair(args, "-b:v", "4M"));
        NOVA_CHECK_FALSE(hasToken(args, "-crf"));      // bitrate ho to crf nahi
    }
    {
        TranscodeOptions opts;
        opts.noAudio = true;
        opts.faststart = false;
        opts.preset.clear();
        const std::vector<std::string> args = transcode("a.mp4", "b.mp4", opts).args();
        NOVA_CHECK_TRUE(hasToken(args, "-an"));
        NOVA_CHECK_FALSE(hasToken(args, "-c:a"));
        NOVA_CHECK_FALSE(hasToken(args, "-movflags"));
        NOVA_CHECK_FALSE(hasToken(args, "-preset"));   // khaali preset -> flag nahi
        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "libx264"));
    }
    {
        TranscodeOptions opts;
        opts.noVideo = true;
        const std::vector<std::string> args = transcode("a.mp4", "b.m4a", opts).args();
        NOVA_CHECK_TRUE(hasToken(args, "-vn"));
        NOVA_CHECK_FALSE(hasToken(args, "-c:v"));
        NOVA_CHECK_FALSE(hasToken(args, "-crf"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "aac"));
    }
    {
        // sirf width diya -> height -2 (aspect barqarar)
        TranscodeOptions opts;
        opts.width = 640;
        const std::vector<std::string> args = transcode("a.mp4", "b.mp4", opts).args();
        NOVA_CHECK_TRUE(anyContains(args, "scale=640:-2"));
    }

    // ============================================================
    //  5. toMp4()
    // ============================================================
    {
        const Command cmd = toMp4("clip.mov", "clip.mp4");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "libx264"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "aac"));
        NOVA_CHECK_TRUE(hasPair(args, "-movflags", "+faststart"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "clip.mp4");
        NOVA_CHECK_TRUE(hasToken(args, "-y"));
    }

    // ============================================================
    //  6. thumbnail()
    // ============================================================
    {
        const Command cmd = thumbnail("clip.mp4", "thumb.jpg");
        const std::vector<std::string> args = cmd.args();

        NOVA_CHECK_TRUE(hasPair(args, "-ss", "1"));            // default 1.0 -> "1"
        NOVA_CHECK_TRUE(hasPair(args, "-i", "clip.mp4"));
        NOVA_CHECK_TRUE(hasPair(args, "-frames:v", "1"));
        NOVA_CHECK_LT(indexOfToken(args, "-ss"), indexOfToken(args, "-i"));
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-frames:v"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "thumb.jpg");
        NOVA_CHECK_TRUE(hasToken(args, "-y"));
        NOVA_CHECK_FALSE(hasToken(args, "-vf"));               // width 0 -> scale nahi
    }
    {
        const Command cmd = thumbnail("clip.mp4", "thumb.jpg", 2.5, 320);
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-ss", "2.5"));
        NOVA_CHECK_TRUE(anyContains(args, "scale=320:-2"));
        NOVA_CHECK_LT(indexOfToken(args, "-ss"), indexOfToken(args, "-i"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "thumb.jpg");
    }
    {
        // atSeconds 0 -> koi -ss nahi
        const std::vector<std::string> args = thumbnail("clip.mp4", "thumb.jpg", 0.0).args();
        NOVA_CHECK_FALSE(hasToken(args, "-ss"));
        NOVA_CHECK_TRUE(hasPair(args, "-frames:v", "1"));
    }

    // ============================================================
    //  7. extractFrame()
    // ============================================================
    {
        const Command cmd = extractFrame("clip.mp4", "frame.png");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_FALSE(hasToken(args, "-ss"));               // default 0
        NOVA_CHECK_TRUE(hasPair(args, "-i", "clip.mp4"));
        NOVA_CHECK_TRUE(hasPair(args, "-frames:v", "1"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "frame.png");
    }
    {
        const std::vector<std::string> args = extractFrame("clip.mp4", "frame.png", 12.0).args();
        NOVA_CHECK_TRUE(hasPair(args, "-ss", "12"));
        NOVA_CHECK_LT(indexOfToken(args, "-ss"), indexOfToken(args, "-i"));
    }

    // ============================================================
    //  8. toGif()
    // ============================================================
    {
        const Command cmd = toGif("clip.mp4", "clip.gif");
        const std::vector<std::string> args = cmd.args();
        const std::string chain = valueOfFlag(args, "-filter_complex");

        NOVA_CHECK_TRUE(hasToken(args, "-filter_complex"));
        NOVA_CHECK_TRUE(textContains(chain, "palettegen"));
        NOVA_CHECK_TRUE(textContains(chain, "paletteuse"));
        NOVA_CHECK_TRUE(textContains(chain, "fps=15"));
        NOVA_CHECK_TRUE(textContains(chain, "scale=480:-1"));
        NOVA_CHECK_TRUE(textContains(chain, "[0:v]"));
        NOVA_CHECK_TRUE(textContains(chain, "[v][p]paletteuse"));
        NOVA_CHECK_TRUE(hasPair(args, "-loop", "0"));
        NOVA_CHECK_FALSE(hasToken(args, "-ss"));               // start 0
        NOVA_CHECK_FALSE(hasToken(args, "-t"));                // duration 0
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "clip.gif");
    }
    {
        const std::vector<std::string> args = toGif("clip.mp4", "clip.gif", 10, 320, 3.0, 4.5).args();
        const std::string chain = valueOfFlag(args, "-filter_complex");
        NOVA_CHECK_TRUE(textContains(chain, "fps=10"));
        NOVA_CHECK_TRUE(textContains(chain, "scale=320:-1"));
        NOVA_CHECK_TRUE(hasPair(args, "-ss", "3"));
        NOVA_CHECK_TRUE(hasPair(args, "-t", "4.5"));
        NOVA_CHECK_LT(indexOfToken(args, "-ss"), indexOfToken(args, "-i"));
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-filter_complex"));
    }

    // ============================================================
    //  9. extractAudio() / stripAudio() / stripVideo()
    // ============================================================
    {
        const Command cmd = extractAudio("clip.mp4", "sound.mp3");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasToken(args, "-vn"));
        NOVA_CHECK_FALSE(hasToken(args, "-c:a"));              // copy = false -> re-encode
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "sound.mp3");
    }
    {
        const std::vector<std::string> args = extractAudio("clip.mp4", "sound.m4a", true).args();
        NOVA_CHECK_TRUE(hasToken(args, "-vn"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "copy"));
    }
    {
        const Command cmd = stripAudio("clip.mp4", "silent.mp4");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasToken(args, "-an"));
        NOVA_CHECK_FALSE(hasToken(args, "-vn"));
        NOVA_CHECK_TRUE(hasPair(args, "-c", "copy"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "silent.mp4");
    }
    {
        const Command cmd = stripVideo("clip.mp4", "audio.m4a");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasToken(args, "-vn"));
        NOVA_CHECK_FALSE(hasToken(args, "-an"));
        NOVA_CHECK_TRUE(hasPair(args, "-c", "copy"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "audio.m4a");
    }

    // ============================================================
    //  10. resize() / compress()
    // ============================================================
    {
        const Command cmd = resize("in.mp4", "out.mp4", 640, 480);
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(anyContains(args, "scale=640:480"));
        NOVA_CHECK_TRUE(hasPair(args, "-i", "in.mp4"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "out.mp4");
    }
    {
        const std::vector<std::string> args = resize("in.mp4", "out.mp4", 640, 0).args();
        NOVA_CHECK_TRUE(anyContains(args, "scale=640:-2"));
    }
    {
        const Command cmd = compress("in.mp4", "small.mp4");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "libx264"));
        NOVA_CHECK_TRUE(hasPair(args, "-crf", "28"));
        NOVA_CHECK_TRUE(hasPair(args, "-preset", "medium"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "aac"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "small.mp4");
    }
    {
        const std::vector<std::string> args = compress("in.mp4", "small.mp4", 34, "veryslow").args();
        NOVA_CHECK_TRUE(hasPair(args, "-crf", "34"));
        NOVA_CHECK_TRUE(hasPair(args, "-preset", "veryslow"));
    }

    // ============================================================
    //  11. trim()
    // ============================================================
    {
        const Command cmd = trim("in.mp4", "part.mp4", 2.0, 10.0);
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-ss", "2"));
        NOVA_CHECK_TRUE(hasPair(args, "-t", "8"));             // 10 - 2
        NOVA_CHECK_TRUE(hasPair(args, "-c", "copy"));
        NOVA_CHECK_LT(indexOfToken(args, "-ss"), indexOfToken(args, "-i"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "part.mp4");
    }
    {
        // end <= start -> sirf -ss (aakhir tak)
        const std::vector<std::string> args = trim("in.mp4", "part.mp4", 5.0, 5.0).args();
        NOVA_CHECK_TRUE(hasPair(args, "-ss", "5"));
        NOVA_CHECK_FALSE(hasToken(args, "-t"));
    }
    {
        // start 0 -> -ss hi nahi
        const std::vector<std::string> args = trim("in.mp4", "part.mp4", 0.0, 3.0).args();
        NOVA_CHECK_FALSE(hasToken(args, "-ss"));
        NOVA_CHECK_TRUE(hasPair(args, "-t", "3"));
    }

    // ============================================================
    //  12. speed()
    // ============================================================
    {
        const Command cmd = speed("in.mp4", "fast.mp4", 2.0);
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-vf", "setpts=PTS/2"));
        NOVA_CHECK_TRUE(hasPair(args, "-af", "atempo=2"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "fast.mp4");
    }
    {
        const std::vector<std::string> args = speed("in.mp4", "slow.mp4", 0.5).args();
        NOVA_CHECK_TRUE(hasPair(args, "-vf", "setpts=PTS/0.5"));
        NOVA_CHECK_TRUE(hasPair(args, "-af", "atempo=0.5"));
    }
    {
        // 3x = atempo=2.0 + atempo=1.5
        const std::vector<std::string> args = speed("in.mp4", "x3.mp4", 3.0).args();
        NOVA_CHECK_TRUE(hasPair(args, "-af", "atempo=2.0,atempo=1.5"));
        NOVA_CHECK_TRUE(hasPair(args, "-vf", "setpts=PTS/3"));
    }
    {
        // 4x = atempo=2.0 + atempo=2
        const std::vector<std::string> args = speed("in.mp4", "x4.mp4", 4.0).args();
        NOVA_CHECK_TRUE(hasPair(args, "-af", "atempo=2.0,atempo=2"));
    }
    {
        // 0.25x = atempo=0.5 + atempo=0.5
        const std::vector<std::string> args = speed("in.mp4", "q.mp4", 0.25).args();
        NOVA_CHECK_TRUE(hasPair(args, "-af", "atempo=0.5,atempo=0.5"));
    }
    {
        // factor <= 0 -> kuch nahi badalta
        const std::vector<std::string> args = speed("in.mp4", "same.mp4", 0.0).args();
        NOVA_CHECK_TRUE(hasPair(args, "-af", "atempo=1"));
        NOVA_CHECK_TRUE(hasPair(args, "-vf", "setpts=PTS/1"));
    }

    // ============================================================
    //  13. loudnorm()
    // ============================================================
    {
        const Command cmd = loudnorm("in.mp4", "out.mp4");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "copy"));
        NOVA_CHECK_TRUE(anyContains(args, "loudnorm=I=-16"));
        NOVA_CHECK_TRUE(hasPair(args, "-af", "loudnorm=I=-16:TP=-1.5:LRA=11"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "out.mp4");
    }

    // ============================================================
    //  14. watermark()
    // ============================================================
    {
        const Command cmd = watermark("in.mp4", "logo.png", "out.mp4");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-i", "in.mp4"));
        NOVA_CHECK_TRUE(hasPair(args, "-i", "logo.png"));
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-filter_complex"));
        NOVA_CHECK_TRUE(hasPair(args, "-filter_complex", "[0:v][1:v]overlay=10:10"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "copy"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "out.mp4");
        // do input
        NOVA_CHECK_EQ(2, static_cast<int>(std::count(args.begin(), args.end(), "-i")));
    }
    {
        const std::vector<std::string> args =
            watermark("in.mp4", "logo.png", "out.mp4", "W-w-10:H-h-10").args();
        NOVA_CHECK_TRUE(hasPair(args, "-filter_complex", "[0:v][1:v]overlay=W-w-10:H-h-10"));
    }

    // ============================================================
    //  15. burnSubtitles()
    // ============================================================
    {
        const Command cmd = burnSubtitles("in.mp4", "/tmp/subs.srt", "out.mp4");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-vf", "subtitles=filename='/tmp/subs.srt'"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "copy"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "out.mp4");
    }
    {
        // Windows jaisa path: colon aur backslash escape hone chahiye
        const std::vector<std::string> args =
            burnSubtitles("in.mp4", "C:\\vids\\my.srt", "out.mp4").args();
        NOVA_CHECK_TRUE(hasPair(args, "-vf", "subtitles=filename='C\\:\\\\vids\\\\my.srt'"));
    }
    {
        // quote wala path: ' -> '\''
        const std::vector<std::string> args =
            burnSubtitles("in.mp4", "/tmp/it's.srt", "out.mp4").args();
        NOVA_CHECK_TRUE(hasPair(args, "-vf", "subtitles=filename='/tmp/it'\\''s.srt'"));
    }

    // ============================================================
    //  16. hls()
    // ============================================================
    {
        const Command cmd = hls("in.mp4", "hls_out");
        const std::vector<std::string> args = cmd.args();

        NOVA_CHECK_TRUE(hasPair(args, "-f", "hls"));
        NOVA_CHECK_TRUE(hasPair(args, "-hls_time", "6"));
        NOVA_CHECK_TRUE(hasPair(args, "-hls_playlist_type", "vod"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "libx264"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "aac"));
        NOVA_CHECK_TRUE(anyContains(args, "%03d.ts"));
        NOVA_CHECK_TRUE(anyContains(args, "hls_out/segment_%03d.ts"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "hls_out/index.m3u8");
        NOVA_CHECK_STR_EQ(cmd.outputPath(), "hls_out/index.m3u8");
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-f"));
    }
    {
        const std::vector<std::string> args = hls("in.mp4", "seg", 10).args();
        NOVA_CHECK_TRUE(hasPair(args, "-hls_time", "10"));
    }
    {
        // segmentSeconds <= 0 -> default 6
        const std::vector<std::string> args = hls("in.mp4", "seg", 0).args();
        NOVA_CHECK_TRUE(hasPair(args, "-hls_time", "6"));
    }

    // ============================================================
    //  17. writeConcatList()
    // ============================================================
    {
        const std::string listPath =
            nova::FileSystem::join(nova::FileSystem::tempPath(), "nova-ops-test-concat.txt");
        std::vector<std::string> files;
        files.push_back("/videos/a.mp4");
        files.push_back("/videos/b.mp4");

        const std::string content = writeConcatList(files, listPath);

        NOVA_CHECK_STR_EQ(content, "file '/videos/a.mp4'\nfile '/videos/b.mp4'\n");
        NOVA_CHECK_TRUE(nova::FileSystem::exists(listPath));
        NOVA_CHECK_STR_EQ(nova::FileSystem::readAll(listPath), content);
        NOVA_CHECK_EQ(2, static_cast<int>(nova::FileSystem::lineCount(listPath)));

        nova::FileSystem::remove(listPath);
        NOVA_CHECK_FALSE(nova::FileSystem::exists(listPath));
    }
    {
        // single quote escape: ' -> '\''
        const std::string listPath =
            nova::FileSystem::join(nova::FileSystem::tempPath(), "nova-ops-test-concat2.txt");
        std::vector<std::string> files;
        files.push_back("/videos/it's here.mp4");

        const std::string content = writeConcatList(files, listPath);
        NOVA_CHECK_STR_EQ(content, "file '/videos/it'\\''s here.mp4'\n");

        nova::FileSystem::remove(listPath);
    }
    {
        // khaali list -> khaali file
        const std::string listPath =
            nova::FileSystem::join(nova::FileSystem::tempPath(), "nova-ops-test-concat3.txt");
        const std::vector<std::string> none;
        const std::string content = writeConcatList(none, listPath);
        NOVA_CHECK_TRUE(content.empty());
        NOVA_CHECK_TRUE(nova::FileSystem::exists(listPath));
        nova::FileSystem::remove(listPath);
    }

    // ============================================================
    //  18. concat()
    // ============================================================
    {
        std::vector<std::string> files;
        files.push_back("/videos/a.mp4");
        files.push_back("/videos/b.mp4");

        const Command cmd = concat(files, "joined.mp4");
        const std::vector<std::string> args = cmd.args();
        const std::string listPath = valueOfFlag(args, "-i");

        NOVA_CHECK_TRUE(hasPair(args, "-f", "concat"));
        NOVA_CHECK_TRUE(hasPair(args, "-safe", "0"));
        NOVA_CHECK_TRUE(hasPair(args, "-c", "copy"));
        NOVA_CHECK_LT(indexOfToken(args, "-f"), indexOfToken(args, "-i"));
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-c"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "joined.mp4");
        NOVA_CHECK_TRUE(hasToken(args, "-y"));

        // list file ban gayi aur usme dono files hai
        NOVA_CHECK_TRUE(!listPath.empty());
        NOVA_CHECK_TRUE(textContains(listPath, "nova-concat-"));
        NOVA_CHECK_TRUE(nova::FileSystem::exists(listPath));
        NOVA_CHECK_STR_EQ(nova::FileSystem::readAll(listPath),
                          "file '/videos/a.mp4'\nfile '/videos/b.mp4'\n");

        // doosri baar banao -> naya list path (purani file overwrite na ho)
        const Command cmd2 = concat(files, "joined2.mp4");
        const std::string listPath2 = valueOfFlag(cmd2.args(), "-i");
        NOVA_CHECK_TRUE(listPath2 != listPath);

        nova::FileSystem::remove(listPath);
        nova::FileSystem::remove(listPath2);
    }

    // ============================================================
    //  19. mergeAudioVideo()
    // ============================================================
    {
        const Command cmd = mergeAudioVideo("video.mp4", "audio.wav", "merged.mp4");
        const std::vector<std::string> args = cmd.args();
        NOVA_CHECK_TRUE(hasPair(args, "-i", "video.mp4"));
        NOVA_CHECK_TRUE(hasPair(args, "-i", "audio.wav"));
        NOVA_CHECK_TRUE(hasPair(args, "-map", "0:v"));
        NOVA_CHECK_TRUE(hasPair(args, "-map", "1:a"));
        NOVA_CHECK_TRUE(hasPair(args, "-c", "copy"));
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-map"));
        NOVA_CHECK_STR_EQ(cmd.argv().back(), "merged.mp4");
        NOVA_CHECK_EQ(2, static_cast<int>(std::count(args.begin(), args.end(), "-i")));
    }

    // ============================================================
    //  20. twoPassFirst() / twoPassSecond() / twoPass()
    // ============================================================
#if defined(_WIN32)
    const std::string nullDevice = "NUL";
#else
    const std::string nullDevice = "/dev/null";
#endif
    {
        TranscodeOptions opts;
        opts.videoBitrate = "2M";

        const Command first = twoPassFirst("in.mp4", "out.mp4", opts, "fflog");
        const std::vector<std::string> args = first.args();

        NOVA_CHECK_TRUE(hasPair(args, "-pass", "1"));
        NOVA_CHECK_TRUE(hasPair(args, "-passlogfile", "fflog"));
        NOVA_CHECK_TRUE(hasToken(args, "-an"));
        NOVA_CHECK_TRUE(hasPair(args, "-f", "null"));
        NOVA_CHECK_TRUE(hasPair(args, "-b:v", "2M"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "libx264"));
        NOVA_CHECK_STR_EQ(first.argv().back(), nullDevice);            // pehle pass ka output null
        NOVA_CHECK_FALSE(hasToken(args, "out.mp4"));           // asli output nahi
        NOVA_CHECK_FALSE(hasToken(args, "-c:a"));
        NOVA_CHECK_LT(indexOfToken(args, "-i"), indexOfToken(args, "-pass"));
        NOVA_CHECK_LT(indexOfToken(args, "-pass"), indexOfToken(args, "-f"));
    }
    {
        TranscodeOptions opts;
        opts.videoBitrate = "2M";
        opts.audioBitrate = "128k";

        const Command second = twoPassSecond("in.mp4", "out.mp4", opts, "fflog");
        const std::vector<std::string> args = second.args();

        NOVA_CHECK_TRUE(hasPair(args, "-pass", "2"));
        NOVA_CHECK_TRUE(hasPair(args, "-passlogfile", "fflog"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:v", "libx264"));
        NOVA_CHECK_TRUE(hasPair(args, "-b:v", "2M"));
        NOVA_CHECK_TRUE(hasPair(args, "-c:a", "aac"));
        NOVA_CHECK_TRUE(hasPair(args, "-b:a", "128k"));
        NOVA_CHECK_TRUE(hasPair(args, "-movflags", "+faststart"));
        NOVA_CHECK_FALSE(hasToken(args, "-an"));
        NOVA_CHECK_FALSE(hasPair(args, "-f", "null"));
        NOVA_CHECK_STR_EQ(second.argv().back(), "out.mp4");
        NOVA_CHECK_LT(indexOfToken(args, "-pass"), indexOfToken(args, "-c:a"));
    }
    {
        TranscodeOptions opts;
        opts.videoBitrate = "1500k";
        opts.preset = "slow";

        const std::vector<Command> passes = twoPass("in.mp4", "out.mp4", opts, "mylog");
        NOVA_CHECK_EQ(2, static_cast<int>(passes.size()));
        if (passes.size() == 2) {
            NOVA_CHECK_TRUE(hasPair(passes[0].args(), "-pass", "1"));
            NOVA_CHECK_TRUE(hasPair(passes[1].args(), "-pass", "2"));
            NOVA_CHECK_TRUE(hasPair(passes[0].args(), "-passlogfile", "mylog"));
            NOVA_CHECK_TRUE(hasPair(passes[1].args(), "-passlogfile", "mylog"));
            NOVA_CHECK_TRUE(hasPair(passes[0].args(), "-preset", "slow"));
            NOVA_CHECK_STR_EQ(passes[1].argv().back(), "out.mp4");
            NOVA_CHECK_STR_EQ(passes[0].argv().back(), nullDevice);
        }
    }
    {
        // default passlog prefix
        const std::vector<Command> passes = twoPass("in.mp4", "out.mp4");
        NOVA_CHECK_EQ(2, static_cast<int>(passes.size()));
        if (passes.size() == 2) {
            NOVA_CHECK_TRUE(hasPair(passes[0].args(), "-passlogfile", "ffmpeg2pass"));
            NOVA_CHECK_TRUE(hasPair(passes[0].args(), "-crf", "23"));   // bitrate nahi diya
        }
    }

    // ============================================================
    //  21. argv() / toString()
    // ============================================================
    {
        const Command cmd = thumbnail("clip.mp4", "thumb.jpg", 1.0, 320);
        const std::vector<std::string> argv = cmd.argv();
        const std::string line = cmd.toString();

        NOVA_CHECK_EQ(argv.size(), cmd.args().size() + 2);       // binary + args + output
        NOVA_CHECK_TRUE(!argv.empty());
        if (!argv.empty()) {
            NOVA_CHECK_TRUE(textContains(argv.front(), "ffmpeg"));
            NOVA_CHECK_STR_EQ(argv.back(), "thumb.jpg");
        }

        NOVA_CHECK_TRUE(textContains(line, "ffmpeg"));
        NOVA_CHECK_TRUE(textContains(line, "thumb.jpg"));
        NOVA_CHECK_TRUE(textContains(line, "clip.mp4"));
        NOVA_CHECK_TRUE(textContains(line, "-ss"));
        NOVA_CHECK_TRUE(textContains(line, "scale=320:-2"));
    }
    {
        const Command cmd = hls("in.mp4", "hls_out", 6);
        const std::string line = cmd.toString();
        NOVA_CHECK_TRUE(textContains(line, "ffmpeg"));
        NOVA_CHECK_TRUE(textContains(line, "hls_out/index.m3u8"));
        NOVA_CHECK_TRUE(textContains(line, "-hls_time 6"));
    }
    {
        // har helper -y deta hai (overwrite)
        const std::vector<Command> cmds = {toMp4("a.mp4", "b.mp4"),
                                           extractFrame("a.mp4", "f.png"),
                                           toGif("a.mp4", "c.gif"),
                                           extractAudio("a.mp4", "s.mp3"),
                                           stripAudio("a.mp4", "s2.mp4"),
                                           stripVideo("a.mp4", "s3.m4a"),
                                           resize("a.mp4", "r.mp4", 320, 240),
                                           compress("a.mp4", "c2.mp4"),
                                           trim("a.mp4", "t.mp4", 1.0, 2.0),
                                           speed("a.mp4", "sp.mp4", 2.0),
                                           loudnorm("a.mp4", "l.mp4"),
                                           watermark("a.mp4", "w.png", "wm.mp4"),
                                           burnSubtitles("a.mp4", "s.srt", "bs.mp4"),
                                           mergeAudioVideo("v.mp4", "a.wav", "m.mp4")};
        int withoutOverwrite = 0;
        for (const Command& c : cmds) {
            if (!hasToken(c.args(), "-y")) ++withoutOverwrite;
        }
        NOVA_CHECK_EQ(0, withoutOverwrite);
    }
}
NOVA_TEST_END();
