// ============================================================
//  src/Ffmpeg/Filters.cpp — filtergraph string builder
// ============================================================

#include <nova/Ffmpeg/Filters.hpp>

#include <nova/Ffmpeg/Command.hpp>   // numberText()

namespace nova {
namespace Ffmpeg {

namespace {

// "scale=1280:720" jaisa filter banane ke liye
std::string joinArgs(const std::vector<std::string>& parts)
{
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out += ":";
        }
        out += parts[i];
    }
    return out;
}

std::string joinComma(const std::vector<std::string>& parts)
{
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out += ",";
        }
        out += parts[i];
    }
    return out;
}

} // namespace

// ------------------------------------------------------------
//  Escaping
// ------------------------------------------------------------

std::string escapeDrawtext(const std::string& text)
{
    // filtergraph me ':' aur ',' separator hote hain, '\' escape hota hai,
    // '%' ffmpeg me expansion maangta hai aur "'" quoting todta hai.
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case ':':  out += "\\:";  break;
            case '\'': out += "\\'";  break;
            case ',':  out += "\\,";  break;
            case '%':  out += "\\%";  break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string escapeFilterArg(const std::string& text)
{
    // path ya option value ke liye: filtergraph ke special chars bachao
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case ':':  out += "\\:";  break;
            case '\'': out += "\\'";  break;
            case ',':  out += "\\,";  break;
            case ';':  out += "\\;";  break;
            case '[':  out += "\\[";  break;
            case ']':  out += "\\]";  break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

// ------------------------------------------------------------
//  Video filters
// ------------------------------------------------------------

Filters& Filters::scale(int w, int h)
{
    video_.push_back("scale=" + std::to_string(w) + ":" + std::to_string(h));
    return *this;
}

Filters& Filters::scaleWidth(int w)
{
    video_.push_back("scale=" + std::to_string(w) + ":-2");
    return *this;
}

Filters& Filters::scaleHeight(int h)
{
    video_.push_back("scale=-2:" + std::to_string(h));
    return *this;
}

Filters& Filters::crop(int w, int h, int x, int y)
{
    video_.push_back("crop=" + std::to_string(w) + ":" + std::to_string(h) + ":" + std::to_string(x) + ":" +
                     std::to_string(y));
    return *this;
}

Filters& Filters::fps(double f)
{
    video_.push_back("fps=" + numberText(f));
    return *this;
}

Filters& Filters::format(const std::string& pixFmt)
{
    video_.push_back("format=" + pixFmt);
    return *this;
}

Filters& Filters::hflip()
{
    video_.push_back("hflip");
    return *this;
}

Filters& Filters::vflip()
{
    video_.push_back("vflip");
    return *this;
}

Filters& Filters::rotate(double degrees)
{
    // ffmpeg ka rotate filter RADIANS leta hai, API degrees leta hai
    const double pi = 3.14159265358979323846;
    video_.push_back("rotate=" + numberText(degrees * pi / 180.0));
    return *this;
}

Filters& Filters::trim(double start, double end)
{
    video_.push_back("trim=" + joinArgs({"start=" + numberText(start), "end=" + numberText(end)}));
    return *this;
}

Filters& Filters::fade(double start, double duration, bool out)
{
    video_.push_back("fade=" + joinArgs({std::string("t=") + (out ? "out" : "in"),
                                         "st=" + numberText(start),
                                         "d=" + numberText(duration)}));
    return *this;
}

Filters& Filters::overlay(const std::string& position)
{
    video_.push_back("overlay=" + position);
    return *this;
}

Filters& Filters::drawtext(const std::string& text, const std::string& options)
{
    std::string f = "drawtext=text='" + escapeDrawtext(text) + "'";
    if (!options.empty()) {
        f += ":" + options;
    }
    video_.push_back(f);
    return *this;
}

Filters& Filters::subtitles(const std::string& srtPath)
{
    video_.push_back("subtitles=" + escapeFilterArg(srtPath));
    return *this;
}

Filters& Filters::add(const std::string& raw)
{
    video_.push_back(raw);
    return *this;
}

// ------------------------------------------------------------
//  Audio filters
// ------------------------------------------------------------

Filters& Filters::volume(double factor)
{
    audio_.push_back("volume=" + numberText(factor));
    return *this;
}

Filters& Filters::loudnorm()
{
    audio_.push_back("loudnorm");
    return *this;
}

Filters& Filters::atempo(double factor)
{
    // ffmpeg ka atempo sirf 0.5..2.0 maanta hai; bahar ki value clamp ho jaati hai
    if (factor < 0.5) {
        factor = 0.5;
    }
    if (factor > 2.0) {
        factor = 2.0;
    }
    audio_.push_back("atempo=" + numberText(factor));
    return *this;
}

// ------------------------------------------------------------
//  Output
// ------------------------------------------------------------

bool Filters::empty() const
{
    return video_.empty() && audio_.empty();
}

std::string Filters::video() const
{
    return joinComma(video_);
}

std::string Filters::audio() const
{
    return joinComma(audio_);
}

std::string Filters::toString() const
{
    const bool hasVideo = !video_.empty();
    const bool hasAudio = !audio_.empty();
    if (hasVideo && hasAudio) {
        return "video=" + video() + ",audio=" + audio();
    }
    if (hasVideo) {
        return video();
    }
    if (hasAudio) {
        return audio();
    }
    return "";
}

std::vector<std::string> Filters::videoList() const
{
    return video_;
}

std::vector<std::string> Filters::audioList() const
{
    return audio_;
}

} // namespace Ffmpeg
} // namespace nova
