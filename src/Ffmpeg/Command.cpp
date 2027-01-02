// ============================================================
//  src/Ffmpeg/Command.cpp
//
//  FfmpegError + Runner seam + binary settings + fluent Command builder.
// ============================================================

#include <nova/Ffmpeg/Command.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <nova/Process.hpp>

namespace nova {
namespace Ffmpeg {

// ------------------------------------------------------------
//  FfmpegError
// ------------------------------------------------------------

FfmpegError::FfmpegError(const std::string& message, int exitCode, const std::string& stderrTail)
    : std::runtime_error(message), exitCode_(exitCode), stderrTail_(stderrTail)
{
}

int FfmpegError::exitCode() const
{
    return exitCode_;
}

const std::string& FfmpegError::stderrTail() const
{
    return stderrTail_;
}

// ------------------------------------------------------------
//  Chhote text helpers
// ------------------------------------------------------------

std::string tailOf(const std::string& text, std::size_t maxBytes)
{
    if (text.size() <= maxBytes) {
        return text;
    }
    return "..." + text.substr(text.size() - maxBytes);
}

std::string firstLineOf(const std::string& text)
{
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) {
            nl = text.size();
        }
        std::string line = text.substr(pos, nl - pos);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.pop_back();
        }
        std::size_t start = 0;
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) {
            ++start;
        }
        if (start < line.size()) {
            return line.substr(start);
        }
        pos = nl + 1;
    }
    return "";
}

std::string lastLineOf(const std::string& text)
{
    std::string found;
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) {
            nl = text.size();
        }
        std::string line = text.substr(pos, nl - pos);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.pop_back();
        }
        std::size_t start = 0;
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) {
            ++start;
        }
        if (start < line.size()) {
            found = line.substr(start);
        }
        pos = nl + 1;
    }
    return found;
}

// ------------------------------------------------------------
//  Module state: runner + binary names
//
//  Ye do-teen global settings hain (jaan-boojh kar): ffmpeg ka binary
//  poore process me ek hi hota hai. setRunner() test seam hai.
// ------------------------------------------------------------

namespace {

struct ModuleState {
    Runner custom;             // khaali = default runner
    std::string binary = "ffmpeg";
    std::string probeBinary = "ffprobe";
};

ModuleState& moduleState()
{
    static ModuleState state;
    return state;
}

// Default runner: nova::Process::run(binary, rest). Shell use nahi hota,
// isliye argument injection ka sawaal hi nahi.
ProcessResult defaultRun(const std::vector<std::string>& args)
{
    ProcessResult result;
    if (args.empty()) {
        result.exitCode = -1;
        return result;
    }
    std::vector<std::string> rest(args.begin() + 1, args.end());

    Process::Options options;
    options.captureStdout = true;
    options.captureStderr = true;
    // lambi encoding me progress lines bahut aati hain — default 1 MB kaafi nahi
    options.maxOutputBytes = 8 * 1024 * 1024;

    const Process::Result pr = Process::run(args[0], rest, options);
    result.exitCode = pr.exitCode;
    result.out = pr.stdoutText;
    result.err = pr.stderrText;
    return result;
}

} // namespace

void setRunner(Runner r)
{
    moduleState().custom = std::move(r);
}

Runner runner()
{
    if (moduleState().custom) {
        return moduleState().custom;
    }
    return Runner(&defaultRun);
}

const std::string& binary()
{
    return moduleState().binary;
}

void setBinary(const std::string& name)
{
    if (!name.empty()) {
        moduleState().binary = name;
    }
}

const std::string& probeBinary()
{
    return moduleState().probeBinary;
}

void setProbeBinary(const std::string& name)
{
    if (!name.empty()) {
        moduleState().probeBinary = name;
    }
}

bool available()
{
    return !Process::which(binary()).empty();
}

std::string version()
{
    const std::vector<std::string> argv = {binary(), "-version"};
    const ProcessResult r = runner()(argv);
    if (!r.out.empty()) {
        const std::string line = firstLineOf(r.out);
        if (!line.empty()) {
            return line;
        }
    }
    return firstLineOf(r.err);
}

// ------------------------------------------------------------
//  numberText — 30 -> "30", 29.97 -> "29.97", 1.5 -> "1.5"
// ------------------------------------------------------------

std::string numberText(double value)
{
    if (!(value == value) || value > 1e15 || value < -1e15) {   // NaN / bahut bada
        return "0";
    }
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.6f", value);
    std::string text(buffer);
    if (text.find('.') != std::string::npos) {
        while (!text.empty() && text.back() == '0') {
            text.pop_back();
        }
        if (!text.empty() && text.back() == '.') {
            text.pop_back();
        }
    }
    if (text == "-0") {
        text = "0";
    }
    return text;
}

// ------------------------------------------------------------
//  Command — har method ek flag jodta hai, wahi order argv me jaata hai
// ------------------------------------------------------------

namespace {

void pushPair(std::vector<std::string>& args, const std::string& flag, const std::string& value)
{
    args.push_back(flag);
    args.push_back(value);
}

} // namespace

Command::Command() = default;

Command& Command::input(const std::string& path)
{
    pushPair(args_, "-i", path);
    return *this;
}

Command& Command::output(const std::string& path)
{
    output_ = path;
    return *this;
}

Command& Command::format(const std::string& f)
{
    pushPair(args_, "-f", f);
    return *this;
}

Command& Command::videoCodec(const std::string& c)
{
    pushPair(args_, "-c:v", c);
    return *this;
}

Command& Command::audioCodec(const std::string& c)
{
    pushPair(args_, "-c:a", c);
    return *this;
}

Command& Command::crf(int n)
{
    pushPair(args_, "-crf", std::to_string(n));
    return *this;
}

Command& Command::preset(const std::string& p)
{
    pushPair(args_, "-preset", p);
    return *this;
}

Command& Command::videoBitrate(const std::string& b)
{
    pushPair(args_, "-b:v", b);
    return *this;
}

Command& Command::audioBitrate(const std::string& b)
{
    pushPair(args_, "-b:a", b);
    return *this;
}

Command& Command::resolution(int w, int h)
{
    pushPair(args_, "-s", std::to_string(w) + "x" + std::to_string(h));
    return *this;
}

Command& Command::fps(double f)
{
    pushPair(args_, "-r", numberText(f));
    return *this;
}

Command& Command::pixelFormat(const std::string& p)
{
    pushPair(args_, "-pix_fmt", p);
    return *this;
}

Command& Command::videoFilter(const std::string& f)
{
    pushPair(args_, "-vf", f);
    return *this;
}

Command& Command::audioFilter(const std::string& f)
{
    pushPair(args_, "-af", f);
    return *this;
}

Command& Command::filters(const Filters& f)
{
    // dono ho to dono flags, ek hi ho to wahi ek
    if (!f.video().empty()) {
        videoFilter(f.video());
    }
    if (!f.audio().empty()) {
        audioFilter(f.audio());
    }
    return *this;
}

Command& Command::filterComplex(const std::string& f)
{
    pushPair(args_, "-filter_complex", f);
    return *this;
}

Command& Command::map(const std::string& spec)
{
    pushPair(args_, "-map", spec);
    return *this;
}

Command& Command::metadata(const std::string& key, const std::string& value)
{
    pushPair(args_, "-metadata", key + "=" + value);
    return *this;
}

Command& Command::noVideo()
{
    args_.push_back("-vn");
    return *this;
}

Command& Command::noAudio()
{
    args_.push_back("-an");
    return *this;
}

Command& Command::overwrite(bool on)
{
    args_.push_back(on ? "-y" : "-n");
    return *this;
}

Command& Command::duration(double seconds)
{
    pushPair(args_, "-t", numberText(seconds));
    return *this;
}

Command& Command::start(double seconds)
{
    pushPair(args_, "-ss", numberText(seconds));
    return *this;
}

Command& Command::frames(int n)
{
    pushPair(args_, "-frames:v", std::to_string(n));
    return *this;
}

Command& Command::threads(int n)
{
    pushPair(args_, "-threads", std::to_string(n));
    return *this;
}

Command& Command::movflagsFaststart()
{
    pushPair(args_, "-movflags", "+faststart");
    return *this;
}

Command& Command::progress()
{
    pushPair(args_, "-progress", "pipe:1");
    args_.push_back("-nostats");
    args_.push_back("-hide_banner");
    return *this;
}

Command& Command::quiet()
{
    pushPair(args_, "-v", "error");
    return *this;
}

Command& Command::arg(const std::string& raw)
{
    args_.push_back(raw);
    return *this;
}

Command& Command::args(const std::vector<std::string>& raw)
{
    args_.insert(args_.end(), raw.begin(), raw.end());
    return *this;
}

const std::vector<std::string>& Command::args() const
{
    return args_;
}

std::string Command::outputPath() const
{
    return output_;
}

std::vector<std::string> Command::argv() const
{
    std::vector<std::string> out;
    out.reserve(args_.size() + 2);
    out.push_back(binary());                 // argv[0] = binary
    out.insert(out.end(), args_.begin(), args_.end());
    if (!output_.empty()) {
        out.push_back(output_);              // output sabse aakhir me
    }
    return out;
}

std::string Command::toString() const
{
    // shell-quoted line (log/print ke liye) — nova::Process ka hi quoting
    const std::vector<std::string> full = argv();
    if (full.empty()) {
        return "";
    }
    const std::vector<std::string> rest(full.begin() + 1, full.end());
    return Process::joinCommand(full[0], rest);
}

// ------------------------------------------------------------
//  run
// ------------------------------------------------------------

namespace {

ProcessResult execCommand(const Command& cmd)
{
    return runner()(cmd.argv());
}

std::string failureMessage(const ProcessResult& r)
{
    std::string message = "ffmpeg fail hua (exit code " + std::to_string(r.exitCode) + ")";
    const std::string line = lastLineOf(r.err);
    if (!line.empty()) {
        message += ": " + line;
    } else if (r.exitCode < 0) {
        message += ": " + binary() + " chala hi nahi (PATH me hai?)";
    }
    return message;
}

} // namespace

ProcessResult Command::run()
{
    const ProcessResult r = execCommand(*this);
    if (!r.ok()) {
        throw FfmpegError(failureMessage(r), r.exitCode, tailOf(r.err));
    }
    return r;
}

ProcessResult Command::run(std::function<void(const Progress&)> onProgress)
{
    const ProcessResult r = execCommand(*this);

    if (onProgress) {
        // stdout me -progress pipe:1 ki "key=value" lines hoti hain
        Progress p;
        std::size_t pos = 0;
        while (pos < r.out.size()) {
            std::size_t nl = r.out.find('\n', pos);
            if (nl == std::string::npos) {
                nl = r.out.size();
            }
            std::string line = r.out.substr(pos, nl - pos);
            while (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (!line.empty()) {
                applyProgressLine(p, line, 0.0);
                onProgress(p);
            }
            pos = nl + 1;
        }
    }

    if (!r.ok()) {
        throw FfmpegError(failureMessage(r), r.exitCode, tailOf(r.err));
    }
    return r;
}

} // namespace Ffmpeg
} // namespace nova
