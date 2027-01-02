#pragma once

// ============================================================
//  <nova/Ffmpeg/Probe.hpp> — progress parsing + ffprobe -> MediaInfo
//
//      #include <nova/Ffmpeg.hpp>
//
//      nova::Ffmpeg::MediaInfo info = nova::Ffmpeg::probe("video.mp4");
//      std::cout << info.describe() << "\n";
//      if (const auto* v = info.video()) std::cout << v->width << "x" << v->height;
//
//  progress (ffmpeg -progress pipe:1 ka output):
//
//      frame=120
//      fps=30.00
//      out_time_ms=4000000      <-- ffmpeg ise MICROseconds me deta hai (famous bug)
//      out_time=00:00:04.000000
//      speed=1.5x
//      progress=continue
//
//  isliye out_time_ms/out_time_us dono ko 1e6 se divide karte hain
//  (aur out_time= ho to usi ko sach maante hain).
// ============================================================

#include <map>
#include <string>
#include <vector>

#include <nova/Ffmpeg/Error.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Ffmpeg {

// ------------------------------------------------------------
//  Progress — ek progress update
// ------------------------------------------------------------

struct Progress {
    double seconds = 0;      // ab tak kitna process hua (out_time)
    int frame = 0;           // kitne frame
    double fps = 0;          // encoding speed (frame rate)
    double speed = 0;        // 1.5 = realtime se 1.5x tez
    long long bitrate = 0;   // bit_rate (bits per second)
    int percent = 0;         // 0..100 (totalDuration diya ho tab hi)
    bool done = false;       // "progress=end" aaya?
};

// Ek line ("key=value") ko progress me daalo. totalDuration > 0 ho to
// percent bhi nikalta hai. Purani values chhooti nahi — sirf jo line me hai wo badalta hai.
void applyProgressLine(Progress& p, const std::string& line, double totalDuration = 0);

// Ek line se naya Progress (baaki fields default).
Progress parseProgressLine(const std::string& line, double totalDuration = 0);

// Poora -progress output (multi-line) ek Progress me.
Progress parseProgressBlock(const std::string& text, double totalDuration = 0);

// ------------------------------------------------------------
//  MediaInfo — ffprobe ka JSON, readable struct me
// ------------------------------------------------------------

struct MediaStream {
    int index = 0;
    std::string type;            // "video" | "audio" | "subtitle" | "data" | ...
    std::string codec;           // codec_name        (h264)
    std::string codecLong;       // codec_long_name   (H.264 / AVC / MPEG-4 AVC ...)
    std::string profile;         // "High"
    std::string pixelFormat;     // pix_fmt (yuv420p)
    int width = 0;
    int height = 0;
    double fps = 0;              // avg_frame_rate (na ho to r_frame_rate), "30000/1001" -> 29.97
    int sampleRate = 0;          // audio: 48000
    int channels = 0;            // audio: 2
    long long bitRate = 0;       // bit_rate
    double duration = 0;
    std::map<std::string, std::string> tags;
};

struct MediaInfo {
    std::string path;
    std::string formatName;          // ffprobe format_name ("mp4" ya "mov,mp4,m4a,...")
    std::string formatLongName;      // "QuickTime / MOV"
    double duration = 0;             // seconds
    long long size = 0;              // bytes
    long long bitRate = 0;           // bits per second
    std::vector<MediaStream> streams;
    std::map<std::string, std::string> tags;   // format ke tags (title, artist, ...)
    Json raw;                        // poora ffprobe JSON (kuch aur chahiye to)

    bool ok() const;                            // duration > 0 ya koi stream
    const MediaStream* video() const;           // pehla video stream (nullptr = nahi)
    const MediaStream* audio() const;           // pehla audio stream
    std::vector<MediaStream> streamsOf(const std::string& type) const;
    std::string describe() const;               // "mp4, 12.3s, 1280x720, h264, 30 fps, audio aac 48k stereo"
};

// Pure function — JSON se MediaInfo (test me seedha use karo).
MediaInfo parseProbeJson(const Json& json, const std::string& path = "");

// ffprobe chalao:  <probeBinary> -v error -print_format json -show_format -show_streams -i <path>
// exit != 0 ya JSON galat -> FfmpegError.
MediaInfo probe(const std::string& path);

// Wahi, par diye hue Runner se (test seam).
MediaInfo probeWithRunner(const std::string& path, const Runner& r);

} // namespace Ffmpeg
} // namespace nova
