// ============================================================
//  src/Ffmpeg/Probe.cpp — progress parsing + ffprobe JSON -> MediaInfo
// ============================================================

#include <nova/Ffmpeg/Probe.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <nova/Ffmpeg/Command.hpp>   // numberText(), runner(), probeBinary()
#include <nova/Ffmpeg/Error.hpp>

namespace nova {
namespace Ffmpeg {

namespace {

std::string trimmed(const std::string& text)
{
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n')) {
        ++begin;
    }
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' ||
                           text[end - 1] == '\n')) {
        --end;
    }
    return text.substr(begin, end - begin);
}

// "123", "1.5", "N/A" -> number ("N/A" ya kachra -> 0)
double toNumber(const std::string& text)
{
    const std::string s = trimmed(text);
    if (s.empty() || s == "N/A" || s == "n/a") {
        return 0.0;
    }
    char* endPtr = nullptr;
    const double value = std::strtod(s.c_str(), &endPtr);
    if (endPtr == s.c_str()) {
        return 0.0;
    }
    if (!(value == value)) {
        return 0.0;
    }
    return value;
}

long long toInteger(const std::string& text)
{
    return static_cast<long long>(toNumber(text));
}

// "00:00:04.500000" -> 4.5 (ghante/minute/second, minus bhi chalta hai)
double parseTimecode(const std::string& text)
{
    std::string s = trimmed(text);
    if (s.empty()) {
        return 0.0;
    }
    bool negative = false;
    if (s[0] == '-') {
        negative = true;
        s = s.substr(1);
    }
    double total = 0.0;
    std::size_t pos = 0;
    while (pos < s.size()) {
        std::size_t colon = s.find(':', pos);
        const std::string part = (colon == std::string::npos) ? s.substr(pos) : s.substr(pos, colon - pos);
        total = total * 60.0 + toNumber(part);
        if (colon == std::string::npos) {
            break;
        }
        pos = colon + 1;
    }
    return negative ? -total : total;
}

// "30000/1001" -> 29.97 ; "30" -> 30 ; "0/0" -> 0
double parseFraction(const std::string& text)
{
    const std::string s = trimmed(text);
    if (s.empty()) {
        return 0.0;
    }
    const std::size_t slash = s.find('/');
    if (slash == std::string::npos) {
        return toNumber(s);
    }
    const double num = toNumber(s.substr(0, slash));
    const double den = toNumber(s.substr(slash + 1));
    if (den == 0.0) {
        return 0.0;
    }
    return num / den;
}

// ---- JSON helpers (ffprobe sab kuch string me bhi bhej deta hai) ----

double jsonNumber(const Json& object, const std::string& key, double fallback = 0.0)
{
    if (!object.isObject() || !object.contains(key)) {
        return fallback;
    }
    const Json value = object[key];
    if (value.isNumber()) {
        return value.toDouble();
    }
    if (value.isString()) {
        const std::string s = trimmed(value.asString());
        if (s.empty() || s == "N/A") {
            return fallback;
        }
        return toNumber(s);
    }
    return fallback;
}

std::string jsonString(const Json& object, const std::string& key)
{
    if (!object.isObject() || !object.contains(key)) {
        return "";
    }
    const Json value = object[key];
    if (value.isString()) {
        return value.asString();
    }
    if (value.isNumber()) {
        return value.dump();
    }
    return "";
}

std::map<std::string, std::string> jsonTags(const Json& tags)
{
    std::map<std::string, std::string> out;
    if (!tags.isObject()) {
        return out;
    }
    for (const auto& item : tags.getObject()) {
        const Json& value = item.second;
        if (value.isString()) {
            out[item.first] = value.asString();
        } else if (value.isNumber() || value.isBoolean()) {
            out[item.first] = value.dump();
        }
    }
    return out;
}

std::string shortNumber(double value, int decimals)
{
    const double scale = std::pow(10.0, static_cast<double>(decimals));
    const double rounded = std::round(value * scale) / scale;
    return numberText(rounded);
}

} // namespace

// ------------------------------------------------------------
//  Progress
// ------------------------------------------------------------

void applyProgressLine(Progress& p, const std::string& rawLine, double totalDuration)
{
    const std::string line = trimmed(rawLine);
    if (line.empty()) {
        return;
    }
    const std::size_t eq = line.find('=');
    if (eq == std::string::npos) {
        return;
    }
    const std::string key = trimmed(line.substr(0, eq));
    const std::string value = trimmed(line.substr(eq + 1));

    if (key == "frame") {
        p.frame = static_cast<int>(toInteger(value));
    } else if (key == "fps") {
        p.fps = toNumber(value);
    } else if (key == "out_time_ms" || key == "out_time_us") {
        // ffmpeg ka "out_time_ms" asal me MICROseconds me hota hai (purana bug),
        // isliye dono keys ko 1e6 se divide karte hain.
        const double seconds = toNumber(value) / 1000000.0;
        if (seconds > 0.0) {
            p.seconds = seconds;
        }
    } else if (key == "out_time") {
        const double seconds = parseTimecode(value);
        if (seconds > 0.0) {
            p.seconds = seconds;
        }
    } else if (key == "speed") {
        // "1.5x" / "N/A"
        std::string s = value;
        if (!s.empty() && (s.back() == 'x' || s.back() == 'X')) {
            s.pop_back();
        }
        p.speed = toNumber(s);
    } else if (key == "bit_rate") {
        p.bitrate = toInteger(value);
    } else if (key == "progress") {
        if (value == "end") {
            p.done = true;
        }
    }

    // percent: total pata ho tab hi, aur "progress=end" par 100
    if (p.done) {
        p.percent = 100;
    } else if (totalDuration > 0.0) {
        int percent = static_cast<int>(std::lround(p.seconds / totalDuration * 100.0));
        if (percent < 0) {
            percent = 0;
        }
        if (percent > 100) {
            percent = 100;
        }
        p.percent = percent;
    }
}

Progress parseProgressLine(const std::string& line, double totalDuration)
{
    Progress p;
    applyProgressLine(p, line, totalDuration);
    return p;
}

Progress parseProgressBlock(const std::string& text, double totalDuration)
{
    Progress p;
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) {
            nl = text.size();
        }
        applyProgressLine(p, text.substr(pos, nl - pos), totalDuration);
        pos = nl + 1;
    }
    return p;
}

// ------------------------------------------------------------
//  MediaInfo
// ------------------------------------------------------------

bool MediaInfo::ok() const
{
    return duration > 0.0 || !streams.empty();
}

const MediaStream* MediaInfo::video() const
{
    for (const auto& stream : streams) {
        if (stream.type == "video") {
            return &stream;
        }
    }
    return nullptr;
}

const MediaStream* MediaInfo::audio() const
{
    for (const auto& stream : streams) {
        if (stream.type == "audio") {
            return &stream;
        }
    }
    return nullptr;
}

std::vector<MediaStream> MediaInfo::streamsOf(const std::string& type) const
{
    std::vector<MediaStream> out;
    for (const auto& stream : streams) {
        if (stream.type == type) {
            out.push_back(stream);
        }
    }
    return out;
}

std::string MediaInfo::describe() const
{
    std::vector<std::string> parts;

    if (!formatName.empty()) {
        parts.push_back(formatName);
    }
    if (duration > 0.0) {
        parts.push_back(shortNumber(duration, 1) + "s");
    }

    const MediaStream* v = video();
    if (v != nullptr) {
        if (v->width > 0 && v->height > 0) {
            parts.push_back(std::to_string(v->width) + "x" + std::to_string(v->height));
        }
        if (!v->codec.empty()) {
            parts.push_back(v->codec);
        }
        if (v->fps > 0.0) {
            parts.push_back(shortNumber(v->fps, 2) + " fps");
        }
    }

    const MediaStream* a = audio();
    if (a != nullptr) {
        std::string text = "audio";
        if (!a->codec.empty()) {
            text += " " + a->codec;
        }
        if (a->sampleRate > 0) {
            text += " " + std::to_string(a->sampleRate / 1000) + "k";
        }
        if (a->channels == 1) {
            text += " mono";
        } else if (a->channels == 2) {
            text += " stereo";
        } else if (a->channels > 2) {
            text += " " + std::to_string(a->channels) + "ch";
        }
        parts.push_back(text);
    }

    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += parts[i];
    }
    return out;
}

MediaInfo parseProbeJson(const Json& json, const std::string& path)
{
    MediaInfo info;
    info.raw = json;
    info.path = path;
    if (!json.isObject()) {
        return info;
    }

    const Json format = json["format"];
    if (format.isObject()) {
        info.formatName = jsonString(format, "format_name");
        info.formatLongName = jsonString(format, "format_long_name");
        info.duration = jsonNumber(format, "duration");
        info.size = static_cast<long long>(jsonNumber(format, "size"));
        info.bitRate = static_cast<long long>(jsonNumber(format, "bit_rate"));
        info.tags = jsonTags(format["tags"]);
    }

    const Json streams = json["streams"];
    if (streams.isArray()) {
        for (const auto& s : streams.getArray()) {
            if (!s.isObject()) {
                continue;
            }
            MediaStream st;
            st.index = static_cast<int>(jsonNumber(s, "index"));
            st.type = jsonString(s, "codec_type");
            st.codec = jsonString(s, "codec_name");
            st.codecLong = jsonString(s, "codec_long_name");
            st.profile = jsonString(s, "profile");
            st.pixelFormat = jsonString(s, "pix_fmt");
            st.width = static_cast<int>(jsonNumber(s, "width"));
            st.height = static_cast<int>(jsonNumber(s, "height"));

            double fps = parseFraction(jsonString(s, "avg_frame_rate"));
            if (fps <= 0.0) {
                fps = parseFraction(jsonString(s, "r_frame_rate"));   // avg_frame_rate kabhi "0/0" hota hai
            }
            st.fps = fps;

            st.sampleRate = static_cast<int>(jsonNumber(s, "sample_rate"));
            st.channels = static_cast<int>(jsonNumber(s, "channels"));
            st.bitRate = static_cast<long long>(jsonNumber(s, "bit_rate"));
            st.duration = jsonNumber(s, "duration");
            st.tags = jsonTags(s["tags"]);
            info.streams.push_back(st);
        }
    }

    // format me duration na ho to streams se le lo
    if (info.duration <= 0.0) {
        double longest = 0.0;
        for (const auto& stream : info.streams) {
            longest = std::max(longest, stream.duration);
        }
        info.duration = longest;
    }

    return info;
}

// ------------------------------------------------------------
//  probe
// ------------------------------------------------------------

MediaInfo probeWithRunner(const std::string& path, const Runner& r)
{
    const std::vector<std::string> argv = {probeBinary(), "-v", "error", "-print_format", "json",
                                           "-show_format", "-show_streams", "-i", path};

    ProcessResult result;
    if (r) {
        result = r(argv);
    } else {
        result = runner()(argv);
    }

    if (!result.ok()) {
        std::string message = "ffprobe fail hua (exit code " + std::to_string(result.exitCode) + ")";
        const std::string line = lastLineOf(result.err);
        if (!line.empty()) {
            message += ": " + line;
        } else if (result.exitCode < 0) {
            message += ": " + probeBinary() + " chala hi nahi (PATH me hai?)";
        }
        throw FfmpegError(message, result.exitCode, tailOf(result.err));
    }

    Json json;
    if (!Json::tryParse(result.out, json)) {
        throw FfmpegError("ffprobe ka output JSON nahi hai", result.exitCode, tailOf(result.out));
    }
    return parseProbeJson(json, path);
}

MediaInfo probe(const std::string& path)
{
    return probeWithRunner(path, Runner());
}

} // namespace Ffmpeg
} // namespace nova
