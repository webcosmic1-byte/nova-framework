// ============================================================
//  examples/ffmpeg_ops.cpp — nova::Ffmpeg ke convenience ops
//
//  Build karo:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//      ./build/example_ffmpeg_ops
//
//  Ye example kuch commands BANATA hai (chalata nahi) aur unka argv
//  print karta hai. Agar machine par ffprobe mila to input file ka
//  media info bhi dikhata hai.
// ============================================================

#include <nova/Ffmpeg/Ops.hpp>
#include <nova/Ffmpeg/Probe.hpp>
#include <nova/Process.hpp>

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    using namespace nova::Ffmpeg;

    const std::string input = argc > 1 ? argv[1] : "input.mp4";
    std::cout << "input : " << input << "\n\n";

    // ---- 1. thumbnail: 2 second par 320px chauda jpeg ----
    const Command thumb = thumbnail(input, "thumb.jpg", 2.0, 320);
    std::cout << "thumbnail:\n  " << thumb.toString() << "\n\n";

    // ---- 2. gif: 1 second se 5 second tak, 15 fps, 480px ----
    const Command gif = toGif(input, "clip.gif", 15, 480, 1.0, 5.0);
    std::cout << "gif:\n  " << gif.toString() << "\n\n";

    // ---- 3. HLS: 6 second ke segments ----
    const Command hlsCmd = hls(input, "hls_out", 6);
    std::cout << "hls:\n  " << hlsCmd.toString() << "\n\n";

    // ---- 4. mp4 (libx264 + aac + faststart) ----
    const Command mp4 = toMp4(input, "web.mp4");
    std::cout << "toMp4:\n  " << mp4.toString() << "\n\n";

    // ---- 5. two-pass: file size control ke liye ----
    TranscodeOptions opts;
    opts.videoBitrate = "2M";
    opts.audioBitrate = "128k";
    opts.preset = "slow";

    const std::vector<Command> passes = twoPass(input, "final.mp4", opts, "fflog");
    for (std::size_t i = 0; i < passes.size(); ++i) {
        std::cout << "two-pass #" << (i + 1) << ":\n  " << passes[i].toString() << "\n";
    }
    std::cout << "\n";

    // ---- 6. concat: list file khud likhi jaati hai ----
    std::vector<std::string> parts;
    parts.push_back("part1.mp4");
    parts.push_back("part2.mp4");
    const Command joined = concat(parts, "joined.mp4");
    std::cout << "concat:\n  " << joined.toString() << "\n\n";

    // ---- 7. ffprobe ho to input ki jaankari ----
    if (nova::Process::which("ffprobe").empty()) {
        std::cout << "ffprobe nahi mila — probe skip (commands sirf banaye, chalaye nahi)\n";
        return 0;
    }

    const MediaInfo info = probe(input);
    if (!info.ok()) {
        std::cout << "probe fail hua: " << input << " (file hai? ffprobe chal raha hai?)\n";
        return 0;
    }
    std::cout << info.describe() << "\n";
    if (const MediaStream* v = info.video()) {
        std::cout << "  video: " << v->codec << " " << v->width << "x" << v->height << " @ "
                  << v->fps << " fps\n";
    }
    if (const MediaStream* a = info.audio()) {
        std::cout << "  audio: " << a->codec << " " << a->sampleRate << " Hz, " << a->channels
                  << " channel\n";
    }
    return 0;
}
