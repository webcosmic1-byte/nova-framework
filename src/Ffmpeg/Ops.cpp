// ============================================================
//  src/Ffmpeg/Ops.cpp — ffmpeg ke convenience operations
//
//  Yahan sirf argv banta hai — koi process nahi chalta. Isliye
//  ye poora file bina ffmpeg install kiye test ho jaata hai.
//
//  Flag order ka niyam:
//    -y  [ -ss <start> ]  -i <in>  [ -t <dur> ]  ...options...  <out>
//  `-ss` hamesha `-i` se pehle (input seek = fast + keyframe-accurate).
// ============================================================

#include <nova/Ffmpeg/Ops.hpp>

#include <nova/File/FileSystem.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace nova {
namespace Ffmpeg {

namespace {

// ------------------------------------------------------------
//  chhote helpers
// ------------------------------------------------------------

// Number ko ffmpeg-friendly text bana do: 1.0 -> "1", 0.5 -> "0.5",
// 2.50 -> "2.5" (0.000000 wali bakwaas nahi).
std::string num(double value)
{
    const double rounded = static_cast<double>(static_cast<long long>(value));
    if (std::fabs(value - rounded) < 1e-9) {
        return std::to_string(static_cast<long long>(value));
    }
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.6f", value);
    std::string text(buffer);
    while (!text.empty() && text.back() == '0') text.pop_back();
    if (!text.empty() && text.back() == '.') text.pop_back();
    return text;
}

// scale filter: 0 ki jagah -2 (aspect barqarar, even number).
// Dono 0 ho to khaali string (koi filter nahi).
std::string scaleFilter(int width, int height)
{
    if (width <= 0 && height <= 0) return "";
    const std::string w = width > 0 ? std::to_string(width) : "-2";
    const std::string h = height > 0 ? std::to_string(height) : "-2";
    return "scale=" + w + ":" + h;
}

// Har command me -y (overwrite) pehle se.
Command baseCommand()
{
    Command cmd;
    cmd.overwrite(true);
    return cmd;
}

// Input add karo — `-ss` (agar hai) `-i` se pehle.
// NOTE: `-i` raw arg se jaata hai taaki `-ss` ka `-i` se pehle hona
// pakka rahe (Command::input() apni marzi se jagah chun sakta hai).
void addInput(Command& cmd, const std::string& in, double seek = 0.0)
{
    if (seek > 0) {
        cmd.arg("-ss");
        cmd.arg(num(seek));
    }
    cmd.arg("-i");
    cmd.arg(in);
}

// Video ke codec/quality wale flags (transcode + two-pass dono me same).
void addVideoOptions(Command& cmd, const TranscodeOptions& opts)
{
    if (opts.noVideo) {
        cmd.noVideo();      // -vn
        return;
    }
    if (!opts.videoCodec.empty()) cmd.videoCodec(opts.videoCodec);
    if (!opts.videoBitrate.empty()) {
        cmd.videoBitrate(opts.videoBitrate);
    } else {
        cmd.crf(opts.crf);
    }
    if (!opts.preset.empty()) cmd.preset(opts.preset);
    const std::string scale = scaleFilter(opts.width, opts.height);
    if (!scale.empty()) {
        cmd.arg("-vf");
        cmd.arg(scale);
    }
    if (opts.fps > 0) {
        // -r raw arg se, taaki number ka format pakka rahe ("24", "23.976")
        cmd.arg("-r");
        cmd.arg(num(opts.fps));
    }
}

// Audio ke codec/bitrate wale flags.
void addAudioOptions(Command& cmd, const TranscodeOptions& opts)
{
    if (opts.noAudio) {
        cmd.noAudio();      // -an
        return;
    }
    if (!opts.audioCodec.empty()) cmd.audioCodec(opts.audioCodec);
    if (!opts.audioBitrate.empty()) cmd.audioBitrate(opts.audioBitrate);
}

// atempo ek baar me sirf 0.5..2.0 leta hai — bahar ka factor chain ban jaata hai.
std::string atempoChain(double factor)
{
    double left = factor;
    std::vector<std::string> parts;
    while (left > 2.0) {
        parts.push_back("atempo=2.0");
        left /= 2.0;
    }
    while (left < 0.5) {
        parts.push_back("atempo=0.5");
        left /= 0.5;
    }
    parts.push_back("atempo=" + num(left));

    std::string chain;
    for (const std::string& part : parts) {
        if (!chain.empty()) chain += ",";
        chain += part;
    }
    return chain;
}

// ffmpeg filter argument ke liye path ko quote karo.
// Do level ka escaping chahiye: filtergraph parser pehle khaata hai
// (`:` `,` `;` `[` `]` `\` aur `'`), phir filter ka apna option parser.
// `'` ke liye classic trick: quote band karo, \' likho, quote dobara kholo.
std::string filterPathArg(const std::string& path)
{
    std::string out = "'";
    for (const char ch : path) {
        switch (ch) {
            case '\'': out += "'\\''"; break;
            case '\\': out += "\\\\"; break;
            case ':': out += "\\:"; break;
            case ',': out += "\\,"; break;
            case ';': out += "\\;"; break;
            case '[': out += "\\["; break;
            case ']': out += "\\]"; break;
            default: out += ch; break;
        }
    }
    out += "'";
    return out;
}

// concat demuxer ki list me path: single quote ke andar, `'` -> `'\''`.
std::string concatQuotePath(const std::string& path)
{
    std::string out;
    for (const char ch : path) {
        if (ch == '\'') {
            out += "'\\''";
        } else {
            out += ch;
        }
    }
    return out;
}

// concat ke liye temp list file ka unique naam.
std::string makeConcatListPath()
{
    static std::atomic<unsigned long long> counter{0};
    const unsigned long long n = ++counter;
    const long long stamp =
        static_cast<long long>(std::chrono::steady_clock::now().time_since_epoch().count());
    return FileSystem::join(FileSystem::tempPath(), "nova-concat-" + std::to_string(stamp) + "-" +
                                                         std::to_string(n) + ".txt");
}

} // namespace

// ------------------------------------------------------------
//  transcode / toMp4
// ------------------------------------------------------------

Command transcode(const std::string& in, const std::string& out, const TranscodeOptions& opts)
{
    Command cmd = baseCommand();
    addInput(cmd, in, opts.start);
    if (opts.duration > 0) {
        cmd.arg("-t");
        cmd.arg(num(opts.duration));
    }
    addVideoOptions(cmd, opts);
    addAudioOptions(cmd, opts);
    if (opts.faststart) cmd.movflagsFaststart();
    for (const std::string& extra : opts.extraArgs) cmd.arg(extra);
    cmd.output(out);
    return cmd;
}

Command toMp4(const std::string& in, const std::string& out)
{
    // libx264 + aac + faststart — wahi jo TranscodeOptions ke defaults hai.
    return transcode(in, out, TranscodeOptions());
}

// ------------------------------------------------------------
//  frame / image
// ------------------------------------------------------------

Command thumbnail(const std::string& in, const std::string& out, double atSeconds, int width)
{
    Command cmd = baseCommand();
    addInput(cmd, in, atSeconds);          // -ss 1 -i in
    const std::string scale = scaleFilter(width, 0);
    if (!scale.empty()) {
        cmd.arg("-vf");
        cmd.arg(scale);
    }
    cmd.arg("-frames:v");
    cmd.arg("1");
    cmd.output(out);
    return cmd;
}

Command extractFrame(const std::string& in, const std::string& out, double at)
{
    // Poora quality frame — format extension se tay hota hai (png ke liye .png).
    Command cmd = baseCommand();
    addInput(cmd, in, at);
    cmd.arg("-frames:v");
    cmd.arg("1");
    cmd.output(out);
    return cmd;
}

Command toGif(const std::string& in, const std::string& out, int fps, int width, double start,
              double duration)
{
    const int useFps = fps > 0 ? fps : 15;
    const int useWidth = width > 0 ? width : 480;
    const std::string rate = std::to_string(useFps);
    const std::string size = std::to_string(useWidth);

    // Ek hi baar me palette banao aur lagao — warna GIF ke rang feeke aate hai.
    const std::string chain = "[0:v]fps=" + rate + ",scale=" + size +
                              ":-1:flags=lanczos,palettegen=stats_mode=diff[p];"
                              "[0:v]fps=" +
                              rate + ",scale=" + size + ":-1:flags=lanczos[v];"
                              "[v][p]paletteuse=dither=bayer:bayer_scale=5";

    Command cmd = baseCommand();
    addInput(cmd, in, start);
    if (duration > 0) {
        cmd.arg("-t");
        cmd.arg(num(duration));
    }
    cmd.arg("-filter_complex");
    cmd.arg(chain);
    cmd.arg("-loop");
    cmd.arg("0");           // GIF hamesha loop kare
    cmd.output(out);
    return cmd;
}

// ------------------------------------------------------------
//  audio / video alag karna
// ------------------------------------------------------------

Command extractAudio(const std::string& in, const std::string& out, bool copy)
{
    Command cmd = baseCommand();
    addInput(cmd, in);
    cmd.noVideo();          // -vn
    if (copy) {
        cmd.arg("-c:a");
        cmd.arg("copy");
    }
    cmd.output(out);
    return cmd;
}

Command stripAudio(const std::string& in, const std::string& out)
{
    Command cmd = baseCommand();
    addInput(cmd, in);
    cmd.arg("-c");
    cmd.arg("copy");        // video re-encode nahi, waise hi
    cmd.noAudio();          // -an
    cmd.output(out);
    return cmd;
}

Command stripVideo(const std::string& in, const std::string& out)
{
    Command cmd = baseCommand();
    addInput(cmd, in);
    cmd.arg("-c");
    cmd.arg("copy");
    cmd.noVideo();          // -vn
    cmd.output(out);
    return cmd;
}

// ------------------------------------------------------------
//  size / quality
// ------------------------------------------------------------

Command resize(const std::string& in, const std::string& out, int width, int height)
{
    Command cmd = baseCommand();
    addInput(cmd, in);
    const std::string scale = scaleFilter(width, height);
    if (!scale.empty()) {
        cmd.arg("-vf");
        cmd.arg(scale);
    }
    cmd.output(out);
    return cmd;
}

Command compress(const std::string& in, const std::string& out, int crf, const std::string& preset)
{
    Command cmd = baseCommand();
    addInput(cmd, in);
    cmd.videoCodec("libx264");
    cmd.crf(crf);
    if (!preset.empty()) cmd.preset(preset);
    cmd.audioCodec("aac");
    cmd.output(out);
    return cmd;
}

// ------------------------------------------------------------
//  time
// ------------------------------------------------------------

Command trim(const std::string& in, const std::string& out, double start, double end)
{
    Command cmd = baseCommand();
    const double from = start > 0 ? start : 0.0;
    addInput(cmd, in, from);
    if (end > from) {
        cmd.arg("-t");
        cmd.arg(num(end - from));
    }
    cmd.arg("-c");
    cmd.arg("copy");        // keyframe par cut — fast, re-encode nahi
    cmd.output(out);
    return cmd;
}

Command speed(const std::string& in, const std::string& out, double factor)
{
    const double f = factor > 0 ? factor : 1.0;
    Command cmd = baseCommand();
    addInput(cmd, in);
    cmd.arg("-vf");
    cmd.arg("setpts=PTS/" + num(f));    // video ki clock tez/dheemi
    cmd.arg("-af");
    cmd.arg(atempoChain(f));            // audio ki speed
    cmd.output(out);
    return cmd;
}

// ------------------------------------------------------------
//  audio loudness
// ------------------------------------------------------------

Command loudnorm(const std::string& in, const std::string& out)
{
    Command cmd = baseCommand();
    addInput(cmd, in);
    cmd.arg("-c:v");
    cmd.arg("copy");        // video ko chhedo mat
    cmd.arg("-af");
    cmd.arg("loudnorm=I=-16:TP=-1.5:LRA=11");
    cmd.output(out);
    return cmd;
}

// ------------------------------------------------------------
//  overlay / subtitles
// ------------------------------------------------------------

Command watermark(const std::string& in, const std::string& image, const std::string& out,
                  const std::string& position)
{
    const std::string pos = position.empty() ? "10:10" : position;
    Command cmd = baseCommand();
    addInput(cmd, in);          // 0 = main video
    addInput(cmd, image);       // 1 = logo/watermark
    cmd.arg("-filter_complex");
    cmd.arg("[0:v][1:v]overlay=" + pos);
    cmd.arg("-c:a");
    cmd.arg("copy");
    cmd.output(out);
    return cmd;
}

Command burnSubtitles(const std::string& in, const std::string& srt, const std::string& out)
{
    Command cmd = baseCommand();
    addInput(cmd, in);
    cmd.arg("-vf");
    cmd.arg("subtitles=filename=" + filterPathArg(srt));
    cmd.arg("-c:a");
    cmd.arg("copy");
    cmd.output(out);
    return cmd;
}

// ------------------------------------------------------------
//  HLS
// ------------------------------------------------------------

Command hls(const std::string& in, const std::string& outDir, int segmentSeconds)
{
    const int seconds = segmentSeconds > 0 ? segmentSeconds : 6;
    const std::string playlist = FileSystem::join(outDir, "index.m3u8");
    const std::string segments = FileSystem::join(outDir, "segment_%03d.ts");

    Command cmd = baseCommand();
    addInput(cmd, in);
    cmd.videoCodec("libx264");
    cmd.audioCodec("aac");
    cmd.arg("-f");
    cmd.arg("hls");
    cmd.arg("-hls_time");
    cmd.arg(std::to_string(seconds));
    cmd.arg("-hls_playlist_type");
    cmd.arg("vod");
    cmd.arg("-hls_segment_filename");
    cmd.arg(segments);
    cmd.output(playlist);
    return cmd;
}

// ------------------------------------------------------------
//  concat / merge
// ------------------------------------------------------------

std::string writeConcatList(const std::vector<std::string>& files, const std::string& listPath)
{
    std::string content;
    for (const std::string& file : files) {
        content += "file '" + concatQuotePath(file) + "'\n";
    }
    FileSystem::writeAll(listPath, content);
    return content;
}

Command concat(const std::vector<std::string>& files, const std::string& out)
{
    const std::string listPath = makeConcatListPath();
    writeConcatList(files, listPath);

    Command cmd = baseCommand();
    cmd.arg("-f");
    cmd.arg("concat");
    cmd.arg("-safe");
    cmd.arg("0");           // list me poore path allowed
    cmd.arg("-i");
    cmd.arg(listPath);
    cmd.arg("-c");
    cmd.arg("copy");
    cmd.output(out);
    return cmd;
}

Command mergeAudioVideo(const std::string& videoIn, const std::string& audioIn,
                        const std::string& out)
{
    Command cmd = baseCommand();
    addInput(cmd, videoIn);     // 0
    addInput(cmd, audioIn);     // 1
    cmd.arg("-map");
    cmd.arg("0:v");
    cmd.arg("-map");
    cmd.arg("1:a");
    cmd.arg("-c");
    cmd.arg("copy");
    cmd.output(out);
    return cmd;
}

// ------------------------------------------------------------
//  two-pass
// ------------------------------------------------------------

Command twoPassFirst(const std::string& in, const std::string& out, const TranscodeOptions& opts,
                     const std::string& passLogPrefix)
{
    (void)out;      // pehle pass me asli output nahi banta — sirf stats log
    Command cmd = baseCommand();
    addInput(cmd, in, opts.start);
    if (opts.duration > 0) {
        cmd.arg("-t");
        cmd.arg(num(opts.duration));
    }
    addVideoOptions(cmd, opts);
    cmd.arg("-pass");
    cmd.arg("1");
    cmd.arg("-passlogfile");
    cmd.arg(passLogPrefix);
    cmd.noAudio();          // pehle pass me audio ki zaroorat nahi
#if defined(_WIN32)
    const std::string nullDevice = "NUL";
#else
    const std::string nullDevice = "/dev/null";
#endif
    cmd.arg("-f");
    cmd.arg("null");
    cmd.arg(nullDevice);
    return cmd;
}

Command twoPassSecond(const std::string& in, const std::string& out, const TranscodeOptions& opts,
                      const std::string& passLogPrefix)
{
    Command cmd = baseCommand();
    addInput(cmd, in, opts.start);
    if (opts.duration > 0) {
        cmd.arg("-t");
        cmd.arg(num(opts.duration));
    }
    addVideoOptions(cmd, opts);
    cmd.arg("-pass");
    cmd.arg("2");
    cmd.arg("-passlogfile");
    cmd.arg(passLogPrefix);
    addAudioOptions(cmd, opts);
    if (opts.faststart) cmd.movflagsFaststart();
    cmd.output(out);
    return cmd;
}

std::vector<Command> twoPass(const std::string& in, const std::string& out,
                             const TranscodeOptions& opts, const std::string& passLogPrefix)
{
    std::vector<Command> passes;
    passes.push_back(twoPassFirst(in, out, opts, passLogPrefix));
    passes.push_back(twoPassSecond(in, out, opts, passLogPrefix));
    return passes;
}

} // namespace Ffmpeg
} // namespace nova
