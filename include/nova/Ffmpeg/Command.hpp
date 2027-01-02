#pragma once

// ============================================================
//  <nova/Ffmpeg/Command.hpp> — fluent ffmpeg argv builder
//
//      #include <nova/Ffmpeg.hpp>
//
//      using namespace nova::Ffmpeg;
//
//      Command cmd;
//      cmd.input("in.mp4")
//         .output("out.mp4")
//         .videoCodec("libx264").crf(23).preset("fast")
//         .resolution(1280, 720).fps(30)
//         .audioCodec("aac").audioBitrate("128k")
//         .overwrite();
//
//      cmd.argv();      // {"ffmpeg", "-i", "in.mp4", ..., "-y", "out.mp4"}
//      cmd.toString();  // shell-quoted command line (log ke liye)
//      cmd.run();       // chalao; fail par FfmpegError
//
//  args() me binary aur output nahi hote — wo dono argv() me add hote hain
//  (binary sabse pehle, output sabse aakhir me — ffmpeg ka rule).
// ============================================================

#include <functional>
#include <string>
#include <vector>

#include <nova/Ffmpeg/Error.hpp>
#include <nova/Ffmpeg/Filters.hpp>
#include <nova/Ffmpeg/Probe.hpp>

namespace nova {
namespace Ffmpeg {

class Command {
public:
    Command();                                   // khaali; binary run time par lagta hai

    Command& input(const std::string& path);     // -i path
    Command& output(const std::string& path);    // aakhri positional arg (run time par)
    Command& format(const std::string& f);       // -f
    Command& videoCodec(const std::string& c);   // -c:v
    Command& audioCodec(const std::string& c);   // -c:a
    Command& crf(int n);                         // -crf n
    Command& preset(const std::string& p);       // -preset p
    Command& videoBitrate(const std::string& b); // -b:v
    Command& audioBitrate(const std::string& b); // -b:a
    Command& resolution(int w, int h);           // -s WxH
    Command& fps(double f);                      // -r f
    Command& pixelFormat(const std::string& p);  // -pix_fmt p
    Command& videoFilter(const std::string& f);  // -vf f
    Command& audioFilter(const std::string& f);  // -af f
    Command& filters(const Filters& f);          // video -> -vf, audio -> -af (dono ho to dono)
    Command& filterComplex(const std::string& f);// -filter_complex f
    Command& map(const std::string& spec);       // -map spec
    Command& metadata(const std::string& key, const std::string& value);   // -metadata key=value
    Command& noVideo();                          // -vn
    Command& noAudio();                          // -an
    Command& overwrite(bool on = true);          // -y / -n
    Command& duration(double seconds);           // -t
    Command& start(double seconds);              // -ss (output seek)
    Command& frames(int n);                      // -frames:v n
    Command& threads(int n);                     // -threads n
    Command& movflagsFaststart();                // -movflags +faststart
    Command& progress();                         // -progress pipe:1 -nostats -hide_banner
    Command& quiet();                            // -v error
    Command& arg(const std::string& raw);        // koi bhi extra flag
    Command& args(const std::vector<std::string>& raw);

    const std::vector<std::string>& args() const;   // binary ke bina, output ke bina
    std::string outputPath() const;
    std::vector<std::string> argv() const;          // {binary, ...args, output}
    std::string toString() const;                   // shell-quoted command line

    // Chalao. exit != 0 -> FfmpegError(message, exitCode, stderr tail).
    ProcessResult run();

    // Wahi, par stdout ke progress lines ("-progress pipe:1") parse karke callback.
    // Callback har progress line par ek baar chalta hai.
    ProcessResult run(std::function<void(const Progress&)> onProgress);

private:
    std::vector<std::string> args_;
    std::string output_;
};

// Number ko ffmpeg-friendly text me: 30 -> "30", 29.97 -> "29.97", 1.5 -> "1.5"
std::string numberText(double value);

} // namespace Ffmpeg
} // namespace nova
