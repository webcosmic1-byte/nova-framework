#pragma once

// ============================================================
//  <nova/Ffmpeg/Filters.hpp> — filtergraph string builder (chainable)
//
//      #include <nova/Ffmpeg.hpp>
//
//      nova::Ffmpeg::Filters f;
//      f.scale(1280, 720).fps(30).format("yuv420p").volume(0.8);
//
//      f.video();     // "scale=1280:720,fps=30,format=yuv420p"
//      f.audio();     // "volume=0.8"
//      f.toString();  // "video=scale=...,audio=volume=0.8"
//
//  Video filters aur audio filters alag list me jaate hain, isliye
//  Command::filters(f) dono flags (-vf aur -af) khud lagata hai.
//
//  NOTE: toString() ka "video=...,audio=..." roop -filter_complex ke liye
//  shortcut hai (ek hi filtergraph). Poora labelled graph chahiye to
//  Command::filterComplex("...") use karo.
// ============================================================

#include <string>
#include <vector>

namespace nova {
namespace Ffmpeg {

class Filters {
public:
    Filters& scale(int w, int h);            // scale=w:h
    Filters& scaleWidth(int w);              // scale=w:-2 (height aspect se)
    Filters& scaleHeight(int h);             // scale=-2:h (width aspect se)
    Filters& crop(int w, int h, int x = 0, int y = 0);
    Filters& fps(double f);                  // fps=30
    Filters& format(const std::string& pixFmt);   // format=yuv420p
    Filters& hflip();
    Filters& vflip();
    Filters& rotate(double degrees);         // rotate=<radians> (ffmpeg radians leta hai)
    Filters& trim(double start, double end); // trim=start=..:end=..  (video stream)
    Filters& volume(double factor);          // volume=0.8
    Filters& loudnorm();                     // loudnorm (EBU R128)
    Filters& atempo(double factor);          // atempo=1.25  (0.5..2.0, bahar ho to clamp)
    Filters& fade(double start, double duration, bool out = false);   // fade=t=in|out:st=..:d=..
    Filters& overlay(const std::string& position = "10:10");         // overlay=10:10
    Filters& drawtext(const std::string& text, const std::string& options = "");
    Filters& subtitles(const std::string& srtPath);
    Filters& add(const std::string& raw);    // koi bhi raw filter, video list me as-is

    bool empty() const;                      // dono list khaali?
    std::string video() const;               // comma-joined video filters
    std::string audio() const;               // comma-joined audio filters
    std::string toString() const;            // "video=...,audio=..." ya jo hai wahi
    std::vector<std::string> videoList() const;
    std::vector<std::string> audioList() const;

private:
    std::vector<std::string> video_;
    std::vector<std::string> audio_;
};

// drawtext ke liye escaping: \ : ' % , — sab backslash se escape hote hain.
std::string escapeDrawtext(const std::string& text);

// filtergraph ke andar aane wale path/argument ke liye escaping (\ : ' , [ ] ;).
std::string escapeFilterArg(const std::string& text);

} // namespace Ffmpeg
} // namespace nova
