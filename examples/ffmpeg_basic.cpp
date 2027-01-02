// ============================================================
//  examples/ffmpeg_basic.cpp — nova::Ffmpeg ka chhota tour
//
//  Build:  cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//          cmake --build build --target example_ffmpeg_basic
//  Run:    ./build/example_ffmpeg_basic [input.mp4]
//
//  Asli run ke liye system me ffmpeg + ffprobe install hone chahiye.
//  Nahi hain to bhi ye program chalta hai — bas transcode/thumbnail
//  skip ho jaate hain (available() false).
// ============================================================

#include <nova/Ffmpeg.hpp>

#include <iostream>
#include <string>

using namespace nova::Ffmpeg;

int main(int argc, char** argv)
{
    const std::string input = (argc > 1) ? std::string(argv[1]) : std::string("input.mp4");

    std::cout << "ffmpeg binary : " << binary() << "\n";
    std::cout << "available     : " << (available() ? "haan" : "nahi (install karo: docs/ffmpeg-core.md)") << "\n";
    if (available()) {
        std::cout << "version       : " << version() << "\n";
    }

    // ---- 1. transcode command banao aur print karo ----
    Filters filters;
    filters.scale(1280, 720).fps(30).format("yuv420p");

    Command transcode;
    transcode.input(input)
        .output("output_720p.mp4")
        .videoCodec("libx264")
        .preset("fast")
        .crf(23)
        .audioCodec("aac")
        .audioBitrate("128k")
        .filters(filters)
        .movflagsFaststart()
        .progress()
        .overwrite();

    std::cout << "\ncommand line:\n  " << transcode.toString() << "\n";
    std::cout << "argv size   : " << transcode.argv().size() << "\n";

    // ---- 2. probe — MediaInfo print karo ----
    if (available()) {
        try {
            const MediaInfo info = probe(input);
            std::cout << "\nmedia info:\n  " << info.describe() << "\n";
            if (const MediaStream* v = info.video()) {
                std::cout << "  video: " << v->codec << " " << v->width << "x" << v->height
                          << " @ " << v->fps << " fps\n";
            }
            if (const MediaStream* a = info.audio()) {
                std::cout << "  audio: " << a->codec << " " << a->sampleRate << " Hz, "
                          << a->channels << " channel(s)\n";
            }
        } catch (const FfmpegError& e) {
            std::cout << "probe fail: " << e.what() << "\n";
            std::cout << "stderr: " << e.stderrTail() << "\n";
        }
    }

    // ---- 3. thumbnail-style command (ek frame, 320x180 jpeg) ----
    Command thumb;
    thumb.input(input)
        .output("thumb.jpg")
        .start(1.0)
        .frames(1)
        .videoFilter("scale=320:180")
        .quiet()
        .overwrite();

    std::cout << "\nthumbnail:\n  " << thumb.toString() << "\n";

    if (!available()) {
        std::cout << "\nffmpeg nahi mila -> sirf commands print kiye, chalaye nahi.\n";
        return 0;
    }

    // ---- 4. thumbnail chalao (asli ffmpeg ke saath) ----
    try {
        thumb.run();
        std::cout << "thumbnail ban gaya: thumb.jpg\n";
    } catch (const FfmpegError& e) {
        std::cout << "thumbnail fail: " << e.what() << "\n" << e.stderrTail() << "\n";
    }

    // ---- 5. transcode background me (Job) + progress ----
    Job job = Job::start(transcode, [](const Progress& p) {
        std::cout << "\r  " << p.percent << "%  " << p.seconds << "s  " << p.speed << "x   " << std::flush;
    });
    if (!job.wait(120000)) {
        job.cancel();
        std::cout << "\ntranscode cancel hua (2 minute se zyada)\n";
        return 0;
    }
    std::cout << "\ntranscode exit=" << job.exitCode() << " error='" << job.error() << "'\n";
    return 0;
}
