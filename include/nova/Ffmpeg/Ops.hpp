#pragma once

// ============================================================
//  <nova/Ffmpeg/Ops.hpp> — ffmpeg ke roz-marra ke kaam, ek line me
//
//      #include <nova/Ffmpeg/Ops.hpp>
//
//      // ek thumbnail chahiye?
//      auto cmd = nova::Ffmpeg::thumbnail("clip.mp4", "thumb.jpg", 2.0, 320);
//      cmd.run();                       // argv bana ke ffmpeg chalata hai
//
//      // poora argv dekhna hai (log / test ke liye)?
//      std::cout << cmd.toString() << "\n";
//
//  Har helper ek "taiyaar" Command lautata hai — khud nahi chalata.
//  Chalane ka kaam caller ka hai: cmd.run() ya Job::start(cmd).
//
//  Sab commands me:
//    - `-y` (overwrite) pehle se lagaa hua hai
//    - input `-i` raw arg se jaata hai (taaki `-ss` input se PEHLE
//      rahe — ffmpeg me input-seek hi fast hota hai)
//    - output hamesha aakhri positional hai (Command::output)
//
//  Flag order par bharosa mat karo — ffmpeg ko order se matlab nahi
//  hota, sirf `-ss` / `-i` ka aapas ka order maayne rakhta hai.
// ============================================================

#include <nova/Ffmpeg/Command.hpp>

#include <string>
#include <vector>

namespace nova {
namespace Ffmpeg {

// ------------------------------------------------------------
//  TranscodeOptions — transcode() / twoPass() ke knobs
// ------------------------------------------------------------
struct TranscodeOptions {
    std::string videoCodec = "libx264";
    std::string audioCodec = "aac";
    int crf = 23;                     // 0-51, kam = behtar quality (badi file)
    std::string preset = "medium";    // ultrafast .. veryslow (khaali = flag nahi)
    int width = 0;                    // 0 = original; dono set ho to scale lagta hai
    int height = 0;
    double fps = 0;                   // 0 = original
    std::string videoBitrate;         // set ho to -crf ki jagah -b:v
    std::string audioBitrate;         // jaise "128k"
    bool faststart = true;            // -movflags +faststart (web ke liye moov aage)
    bool noAudio = false;             // -an
    bool noVideo = false;             // -vn
    double start = 0;                 // 0 = shuru se
    double duration = 0;              // 0 = poori file
    std::vector<std::string> extraArgs;   // sabse aakhir me chipka diye jaate hai
};

// ------------------------------------------------------------
//  Aam kaam ke shortcuts
// ------------------------------------------------------------

// Sab kuch ek jagah: codec, crf/preset, scale, fps, seek, faststart.
Command transcode(const std::string& in, const std::string& out,
                  const TranscodeOptions& opts = TranscodeOptions());

// Web-friendly mp4: libx264 + aac + faststart (bas transcode() ke defaults).
Command toMp4(const std::string& in, const std::string& out);

// Ek frame nikaal ke image banao. atSeconds input-seek (`-ss` `-i` se pehle),
// frames:v 1, width > 0 ho to scale=width:-2 (aspect barqarar, even number).
Command thumbnail(const std::string& in, const std::string& out, double atSeconds = 1.0,
                  int width = 0);

// Poora-quality frame (png). at = 0 matlab pehla frame.
Command extractFrame(const std::string& in, const std::string& out, double at = 0.0);

// Animated GIF — palettegen/paletteuse wala do-pass filter_complex
// (isliye rang sahi aate hai, ek hi baar me).
Command toGif(const std::string& in, const std::string& out, int fps = 15, int width = 480,
              double start = 0, double duration = 0);

// Sirf audio. copy = true -> `-c:a copy` (re-encode nahi, bahut fast).
Command extractAudio(const std::string& in, const std::string& out, bool copy = false);

// Video stream waise hi, audio hata do (`-an` + `-c copy`).
Command stripAudio(const std::string& in, const std::string& out);

// Audio stream waise hi, video hata do (`-vn` + `-c copy`).
Command stripVideo(const std::string& in, const std::string& out);

// scale=width:height. Koi ek 0 ho to `-2` (aspect barqarar).
Command resize(const std::string& in, const std::string& out, int width, int height);

// Chhoti file: libx264 + crf (default 28) + preset + aac.
Command compress(const std::string& in, const std::string& out, int crf = 28,
                 const std::string& preset = "medium");

// start se end tak kaat lo (`-ss` `-i` se pehle, `-t` = end-start, `-c copy`).
// end <= start ho to sirf `-ss` lagta hai (aakhir tak).
Command trim(const std::string& in, const std::string& out, double start, double end);

// speed change: video `setpts=PTS/factor`, audio `atempo` chain.
// factor 2 = dugna tez, 0.5 = aadha. atempo ek baar me 0.5..2.0 hi leta hai,
// isliye usse bahar chain bana di jaati hai. factor <= 0 par kuch nahi badalta.
Command speed(const std::string& in, const std::string& out, double factor);

// Audio loudness theek karo (EBU R128, -16 LUFS) — video copy.
Command loudnorm(const std::string& in, const std::string& out);

// image (png logo) ko video ke upar chipkao. position ffmpeg overlay syntax:
// "10:10", "W-w-10:H-h-10", "main_w-overlay_w-20:20" ...
Command watermark(const std::string& in, const std::string& image, const std::string& out,
                  const std::string& position = "10:10");

// .srt ko video me jala do (burn-in) — `-vf subtitles=...`, audio copy.
Command burnSubtitles(const std::string& in, const std::string& srt, const std::string& out);

// HLS: outDir/index.m3u8 + outDir/segment_%03d.ts. outDir pehle se banana
// caller ka kaam hai (FileSystem::createDirectories).
Command hls(const std::string& in, const std::string& outDir, int segmentSeconds = 6);

// ------------------------------------------------------------
//  Jodna (concat / merge)
// ------------------------------------------------------------

// Concat demuxer ki list file likho: har line `file '<path>'`.
// Path ke andar ka ' -> '\'' (ffmpeg ka quoting). File ka content wapas milta hai.
std::string writeConcatList(const std::vector<std::string>& files, const std::string& listPath);

// Ek jaise files ko jodo: list file temp me likhi jaati hai, phir
// `-f concat -safe 0 -i <list> -c copy`.
Command concat(const std::vector<std::string>& files, const std::string& out);

// Alag video + alag audio ko ek file me: `-map 0:v -map 1:a -c copy`.
Command mergeAudioVideo(const std::string& videoIn, const std::string& audioIn,
                        const std::string& out);

// ------------------------------------------------------------
//  Two-pass (bitrate wala encode — file size control ke liye)
// ------------------------------------------------------------

// Pass 1: `-pass 1 -passlogfile <prefix> -an -f null /dev/null` (Windows: NUL).
// Yahan output file nahi banti — sirf stats log banta hai.
Command twoPassFirst(const std::string& in, const std::string& out,
                     const TranscodeOptions& opts, const std::string& passLogPrefix);

// Pass 2: wahi options + `-pass 2 -passlogfile <prefix>` + asli output.
Command twoPassSecond(const std::string& in, const std::string& out,
                      const TranscodeOptions& opts, const std::string& passLogPrefix);

// Dono pass, isi order me: { first, second }.
std::vector<Command> twoPass(const std::string& in, const std::string& out,
                             const TranscodeOptions& opts = TranscodeOptions(),
                             const std::string& passLogPrefix = "ffmpeg2pass");

} // namespace Ffmpeg
} // namespace nova
