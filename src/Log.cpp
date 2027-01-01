#include <nova/Log.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

namespace nova {
namespace {

std::atomic<bool> g_colorEnabled{true};

std::uint64_t currentThreadId()
{
    return static_cast<std::uint64_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
}

std::string nowTimeText()
{
    using namespace std::chrono;
    const auto now = system_clock::now();
    const std::time_t tt = system_clock::to_time_t(now);
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;

    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);

    char out[48];
    std::snprintf(out, sizeof(out), "%s.%03d", buf, static_cast<int>(ms.count()));
    return std::string(out);
}

LogColor levelColor(LogLevel level)
{
    switch (level) {
        case LogLevel::Trace: return LogColor::Gray;
        case LogLevel::Debug: return LogColor::Cyan;
        case LogLevel::Info:  return LogColor::Green;
        case LogLevel::Warn:  return LogColor::Yellow;
        case LogLevel::Error: return LogColor::Red;
        case LogLevel::Fatal: return LogColor::BrightRed;
        default: return LogColor::Default;
    }
}

// remove "\033[...m" sequences (for files and colour-off consoles)
std::string stripAnsi(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\033' && i + 1 < text.size() && text[i + 1] == '[') {
            i += 2;
            while (i < text.size() && text[i] != 'm') ++i;
            continue;
        }
        out += text[i];
    }
    return out;
}

std::string formatDuration(double seconds)
{
    if (seconds < 0.0) seconds = 0.0;
    if (seconds < 60.0) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.2fs", seconds);
        return std::string(buf);
    }
    // double -> long long out of range UB (ProgressBar::eta() inf/NaN de sakta hai)
    if (!(seconds < 9.0e18)) seconds = 9.0e18;
    const long long total = static_cast<long long>(seconds);
    const long long h = total / 3600;
    const long long m = (total % 3600) / 60;
    const long long s = total % 60;
    if (h > 0) return std::to_string(h) + "h " + std::to_string(m) + "m " + std::to_string(s) + "s";
    return std::to_string(m) + "m " + std::to_string(s) + "s";
}

std::mutex& registryMutex()
{
    static std::mutex m;
    return m;
}

std::map<std::string, std::unique_ptr<Logger>>& registry()
{
    static std::map<std::string, std::unique_ptr<Logger>> r;
    return r;
}

// reset() ke baad purane Logger& references zinda rehne chahiye -> destroy karne
// ke bajaye yahan rakh do (process exit par free honge).
std::vector<std::unique_ptr<Logger>>& retiredLoggers()
{
    static std::vector<std::unique_ptr<Logger>> v;
    return v;
}

} // namespace

// ============================================================
//  levels
// ============================================================

const char* logLevelName(LogLevel level)
{
    switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Fatal: return "FATAL";
        default: return "OFF";
    }
}

LogLevel logLevelFromString(const std::string& name, LogLevel fallback)
{
    std::string s;
    s.reserve(name.size());
    for (char c : name) s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    if (s == "trace") return LogLevel::Trace;
    if (s == "debug") return LogLevel::Debug;
    if (s == "info") return LogLevel::Info;
    if (s == "warn" || s == "warning") return LogLevel::Warn;
    if (s == "error" || s == "err") return LogLevel::Error;
    if (s == "fatal") return LogLevel::Fatal;
    if (s == "off" || s == "none") return LogLevel::Off;
    return fallback;
}

// ============================================================
//  colours
// ============================================================

const char* logColorCode(LogColor color)
{
    switch (color) {
        case LogColor::Black: return "\033[30m";
        case LogColor::Red: return "\033[31m";
        case LogColor::Green: return "\033[32m";
        case LogColor::Yellow: return "\033[33m";
        case LogColor::Blue: return "\033[34m";
        case LogColor::Magenta: return "\033[35m";
        case LogColor::Cyan: return "\033[36m";
        case LogColor::White: return "\033[37m";
        case LogColor::Gray: return "\033[90m";
        case LogColor::BrightRed: return "\033[91m";
        case LogColor::BrightGreen: return "\033[92m";
        case LogColor::BrightYellow: return "\033[93m";
        case LogColor::BrightBlue: return "\033[94m";
        case LogColor::BrightMagenta: return "\033[95m";
        case LogColor::BrightCyan: return "\033[96m";
        case LogColor::BrightWhite: return "\033[97m";
        default: return "";
    }
}

std::string logColorize(const std::string& text, LogColor color)
{
    if (color == LogColor::Default || !logColorEnabled()) return text;
    return std::string(logColorCode(color)) + text + "\033[0m";
}

bool logColorEnabled() { return g_colorEnabled.load(); }
void logSetColorEnabled(bool on) { g_colorEnabled.store(on); }

bool logSupportsColor()
{
#if defined(_WIN32)
    return _isatty(_fileno(stdout)) != 0;
#else
    return ::isatty(fileno(stdout)) != 0;
#endif
}

// ============================================================
//  pattern formatting
// ============================================================

std::string formatLogRecord(const LogRecord& record, const std::string& pattern, bool color)
{
    std::string out;
    out.reserve(pattern.size() + record.message.size() + 32);

    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] != '{') {
            out += pattern[i];
            continue;
        }
        const std::size_t end = pattern.find('}', i);
        if (end == std::string::npos) {
            out += pattern[i];
            continue;
        }
        const std::string key = pattern.substr(i + 1, end - i - 1);

        if (key == "time") {
            out += record.time;
        } else if (key == "level") {
            const std::string name = logLevelName(record.level);
            out += color ? logColorize(name, levelColor(record.level)) : name;
        } else if (key == "msg") {
            out += record.message;
        } else if (key == "name") {
            out += record.logger;
        } else if (key == "file") {
            out += record.file;
        } else if (key == "line") {
            out += std::to_string(record.line);
        } else if (key == "thread") {
            out += std::to_string(record.threadId);
        } else {
            out += '{' + key + '}';          // unknown placeholder: leave it as it was
        }
        i = end;
    }
    return out;
}

std::string formatLogRecordJson(const LogRecord& record)
{
    auto escape = [](const std::string& text) {
        std::string out;
        for (char ch : text) {
            switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default:
                // Baaki control bytes (\0, \x01, \b, \f, ESC ...) raw chhodne se
                // line invalid JSON ban jaati thi -> \u00XX.
                if (static_cast<unsigned char>(ch) < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof buffer, "\\u%04x",
                                  static_cast<unsigned>(static_cast<unsigned char>(ch)));
                    out += buffer;
                } else {
                    out += ch;
                }
                break;
            }
        }
        return out;
    };

    std::string levelName = logLevelName(record.level);
    for (char& ch : levelName) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    std::string out = "{\"time\":\"" + escape(record.time) + "\",\"level\":\"" + escape(levelName) +
                      "\",\"logger\":\"" + escape(record.logger) + "\",\"msg\":\"" + escape(record.message) + "\"";
    if (!record.file.empty()) {
        out += ",\"file\":\"" + escape(record.file) + "\"";
        out += ",\"line\":" + std::to_string(record.line);
    }
    out += ",\"thread\":" + std::to_string(record.threadId) + "}";
    return out;
}


// ============================================================
//  sinks
// ============================================================

ConsoleSink::ConsoleSink(bool useColor, bool useStderr) : color_(useColor), useStderr_(useStderr) {}

void ConsoleSink::write(const LogRecord&, const std::string& formatted)
{
    std::ostream& out = useStderr_ ? std::cerr : std::cout;
    out << (color_ ? formatted : stripAnsi(formatted)) << '\n';
    if (autoFlush_) out.flush();
}

void ConsoleSink::flush()
{
    (useStderr_ ? std::cerr : std::cout).flush();
}

FileSink::FileSink(const std::string& path, std::size_t maxBytes, int maxFiles)
    : path_(path), maxBytes_(maxBytes), maxFiles_(maxFiles)
{
    stream_.open(path_, std::ios::out | std::ios::app);
    if (!stream_.is_open()) {
        // pehle chup-chaap sab lines gayab ho jati thin -> ek baar warn karo
        std::cerr << "nova::FileSink: file open nahi ho saki: " << path_ << " (logs discard honge)\n";
    }

    std::error_code ec;
    const auto existing = std::filesystem::file_size(path_, ec);
    if (!ec) bytes_ = existing;      // the file may already have content
}

bool FileSink::isOpen() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return stream_.is_open();
}

bool FileSink::hasError() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return failed_;
}

void FileSink::reportFailure(const char* what)
{
    failed_ = true;
    if (errorReported_) return;      // har line par shikayat nahi
    errorReported_ = true;
    std::cerr << "nova::FileSink: " << what << " (" << path_ << ") — logs loss ho sakte hain\n";
}

void FileSink::write(const LogRecord&, const std::string& formatted)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!stream_.is_open()) return;   // constructor ne open fail par warn kar diya hai

    const std::string line = stripAnsi(formatted) + "\n";
    stream_ << line;                 // no flush per line: flush() / destructor does it
    if (!stream_.good()) {
        // disk full / quota / NFS error: pehle chup-chaap lines gayab hoti thin
        // aur written_/bytes_ un lines ko bhi gin rahe the.
        reportFailure("write fail hua");
        return;
    }
    ++written_;
    bytes_ += line.size();

    if (maxBytes_ > 0 && bytes_ >= maxBytes_) rotate();
}

void FileSink::flush()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (stream_.is_open()) stream_.flush();
}

FileSink::~FileSink()
{
    flush();
}

void FileSink::rotate()
{
    stream_.close();

    if (maxFiles_ > 0) {
        for (int i = maxFiles_ - 1; i >= 1; --i) {
            const std::string from = path_ + "." + std::to_string(i);
            const std::string to = path_ + "." + std::to_string(i + 1);
            std::remove(to.c_str());       // Windows: rename target pehle se ho to fail hota hai
            std::rename(from.c_str(), to.c_str());
        }
        std::remove((path_ + ".1").c_str());
        std::rename(path_.c_str(), (path_ + ".1").c_str());
    } else {
        std::remove(path_.c_str());
    }

    stream_.open(path_, std::ios::out | std::ios::trunc);
    if (!stream_.is_open()) reportFailure("rotate ke baad reopen fail hua");
    bytes_ = 0;
}

void MemorySink::write(const LogRecord&, const std::string& formatted)
{
    // Logger::log() sinks ko lock ke bahar call karta hai -> sink ko khud lock lagana
    // padta hai, warna do thread ek hi vector me push_back karte the.
    std::lock_guard<std::mutex> lock(mutex_);
    lines_.push_back(stripAnsi(formatted));     // plain text, readable back
}

std::vector<std::string> MemorySink::lines() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lines_;                              // copy — caller ke paas apna snapshot
}

std::size_t MemorySink::count() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lines_.size();
}

std::string MemorySink::last() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lines_.empty() ? std::string() : lines_.back();
}

std::string MemorySink::join(const std::string& sep) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::string out;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        if (i > 0) out += sep;
        out += lines_[i];
    }
    return out;
}

void MemorySink::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    lines_.clear();
}

// ============================================================
//  Logger
// ============================================================

Logger::Logger(std::string name) : name_(std::move(name)) {}

// pattern_ / sinks_ ko log() ke saath share karna hai -> ye sab mutex ke andar
void Logger::setPattern(const std::string& pattern)
{
    std::lock_guard<std::mutex> lock(mutex_);
    pattern_ = pattern;
}

std::string Logger::pattern() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return pattern_;
}

void Logger::clearSinks()
{
    std::lock_guard<std::mutex> lock(mutex_);
    sinks_.clear();
}

std::size_t Logger::sinkCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return sinks_.size();
}

void Logger::addSink(std::shared_ptr<LogSink> sink)
{
    if (!sink) return;
    std::lock_guard<std::mutex> lock(mutex_);
    sinks_.push_back(std::move(sink));
}

void Logger::log(LogLevel level, const std::string& message, const char* file, int line)
{
    if (!shouldLog(level)) return;

    LogRecord record;
    record.level = level;
    record.message = message;
    record.logger = name_;
    record.file = file ? file : "";
    record.line = line;
    record.time = nowTimeText();
    record.threadId = currentThreadId();

    // mutex_ ko user sinks ke call ke dauraan pakad kar rakhna re-entrant
    // logging me self-deadlock kar deta tha (sink ka write() khud log kare).
    // Text aur sinks ka snapshot lock ke andar lo, phir lock chhod do.
    std::string text;
    std::vector<std::shared_ptr<LogSink>> sinks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        text = json_.load() ? formatLogRecordJson(record) : formatLogRecord(record, pattern_, true);
        sinks = sinks_;
    }
    for (const auto& sink : sinks) {
        if (sink) sink->write(record, text);
    }
}

void Logger::trace(const std::string& message, const char* file, int line) { log(LogLevel::Trace, message, file, line); }
void Logger::debug(const std::string& message, const char* file, int line) { log(LogLevel::Debug, message, file, line); }
void Logger::info(const std::string& message, const char* file, int line) { log(LogLevel::Info, message, file, line); }
void Logger::warn(const std::string& message, const char* file, int line) { log(LogLevel::Warn, message, file, line); }
void Logger::error(const std::string& message, const char* file, int line) { log(LogLevel::Error, message, file, line); }
void Logger::fatal(const std::string& message, const char* file, int line) { log(LogLevel::Fatal, message, file, line); }

void Logger::flush()
{
    std::vector<std::shared_ptr<LogSink>> sinks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sinks = sinks_;
    }
    for (const auto& sink : sinks) {
        if (sink) sink->flush();
    }
}

bool Logger::hasFileSink(const std::string& path) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& sink : sinks_) {
        const auto* fs = dynamic_cast<const FileSink*>(sink.get());
        if (fs && fs->path() == path) return true;
    }
    return false;
}

Logger& Logger::get(const std::string& name)
{
    std::lock_guard<std::mutex> lock(registryMutex());
    auto& reg = registry();

    auto it = reg.find(name);
    if (it != reg.end()) return *it->second;

    auto logger = std::make_unique<Logger>(name);
    logger->addSink(std::make_shared<ConsoleSink>());
    // NOVA_LOG_LEVEL (.env) set ho to naye logger ka level wahi se
    const char* envLevel = std::getenv("NOVA_LOG_LEVEL");
    if (envLevel != nullptr && *envLevel != '\0') {
        logger->setLevel(logLevelFromString(envLevel, logger->level()));
    }
    Logger& ref = *logger;
    reg[name] = std::move(logger);
    return ref;
}

Logger& Logger::defaultLogger()
{
    return get("default");
}

void Logger::reset()
{
    std::lock_guard<std::mutex> lock(registryMutex());
    // clear() se Logger::get() ke diye hue references dangling ho jate the ->
    // objects ko retire kar do, destroy mat karo
    for (auto& kv : registry()) retiredLoggers().push_back(std::move(kv.second));
    registry().clear();
}

// ============================================================
//  Log — static shortcuts
// ============================================================

void Log::setLevel(LogLevel level) { Logger::defaultLogger().setLevel(level); }
LogLevel Log::level() { return Logger::defaultLogger().level(); }
void Log::setPattern(const std::string& pattern) { Logger::defaultLogger().setPattern(pattern); }
void Log::setJson(bool on) { Logger::defaultLogger().setJson(on); }
bool Log::json() { return Logger::defaultLogger().json(); }

void Log::setLevelFromEnv(const std::string& envName)
{
    const char* value = std::getenv(envName.c_str());
    if (value == nullptr || *value == '\0') return;
    Logger::defaultLogger().setLevel(logLevelFromString(value, Logger::defaultLogger().level()));
}
void Log::setColor(bool on) { logSetColorEnabled(on); }
bool Log::color() { return logColorEnabled(); }

void Log::setFile(const std::string& path, std::size_t maxBytes, int maxFiles)
{
    if (Logger::defaultLogger().hasFileSink(path)) return;   // already logging to it
    Logger::defaultLogger().addSink(std::make_shared<FileSink>(path, maxBytes, maxFiles));
}

void Log::flush() { Logger::defaultLogger().flush(); }

void Log::trace(const std::string& message, const char* file, int line) { Logger::defaultLogger().log(LogLevel::Trace, message, file, line); }
void Log::debug(const std::string& message, const char* file, int line) { Logger::defaultLogger().log(LogLevel::Debug, message, file, line); }
void Log::info(const std::string& message, const char* file, int line) { Logger::defaultLogger().log(LogLevel::Info, message, file, line); }
void Log::warn(const std::string& message, const char* file, int line) { Logger::defaultLogger().log(LogLevel::Warn, message, file, line); }
void Log::error(const std::string& message, const char* file, int line) { Logger::defaultLogger().log(LogLevel::Error, message, file, line); }
void Log::fatal(const std::string& message, const char* file, int line) { Logger::defaultLogger().log(LogLevel::Fatal, message, file, line); }

// ============================================================
//  ProgressBar
// ============================================================

ProgressBar::ProgressBar(std::size_t total, std::string label, std::size_t width, bool showEta)
    : total_(total), width_(width == 0 ? 40 : width), label_(std::move(label)), showEta_(showEta)
{
    start_ = std::chrono::steady_clock::now();
}

ProgressBar::~ProgressBar()
{
    if (printed_ && !finished_) std::cout << '\n';
}

void ProgressBar::set(std::size_t value)
{
    value_ = value > total_ ? total_ : value;
    std::cout << '\r' << render() << std::flush;
    printed_ = true;

    if (total_ > 0 && value_ >= total_ && !finished_) {
        std::cout << '\n' << std::flush;      // 100%: end the line
        finished_ = true;
    }
}

void ProgressBar::increment(std::size_t by)
{
    set(value_ + by);
}

void ProgressBar::finish()
{
    value_ = total_;
    std::cout << '\r' << render() << '\n' << std::flush;
    printed_ = true;
    finished_ = true;
}

void ProgressBar::reset(std::size_t total)
{
    total_ = total;
    value_ = 0;
    finished_ = false;
    start_ = std::chrono::steady_clock::now();
}

double ProgressBar::percent() const
{
    if (total_ == 0) return 100.0;
    return 100.0 * static_cast<double>(value_) / static_cast<double>(total_);
}

double ProgressBar::elapsed() const
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
}

double ProgressBar::rate() const
{
    const double e = elapsed();
    return e > 0.0 ? static_cast<double>(value_) / e : 0.0;
}

double ProgressBar::eta() const
{
    const double r = rate();
    if (r <= 0.0) return 0.0;
    return static_cast<double>(total_ - value_) / r;
}

std::string ProgressBar::render() const
{
    const double pct = percent();
    const std::size_t filled = total_ == 0
            ? width_
            : static_cast<std::size_t>((static_cast<double>(value_) / static_cast<double>(total_)) * width_);

    std::string bar;
    bar.reserve(width_);
    for (std::size_t i = 0; i < width_; ++i) bar += (i < filled ? '#' : '-');

    if (color_ && logColorEnabled()) bar = logColorize(bar, LogColor::Green);

    char pctBuf[16];
    std::snprintf(pctBuf, sizeof(pctBuf), "%3.0f%%", pct);

    std::string out = "[";
    out += bar;
    out += "] ";
    out += pctBuf;
    out += ' ';
    out += std::to_string(value_) + "/" + std::to_string(total_);

    char rateBuf[32];
    std::snprintf(rateBuf, sizeof(rateBuf), " %.1f/s", rate());
    out += rateBuf;

    if (showEta_) out += " ETA " + formatDuration(eta());
    if (!label_.empty()) out += "  " + label_;

    return out;
}

// ============================================================
//  Spinner
// ============================================================

Spinner::Spinner(std::string label, int intervalMs)
    : label_(std::move(label)), intervalMs_(intervalMs)
{
    last_ = std::chrono::steady_clock::now();
}

Spinner::~Spinner()
{
    if (!stopped_) stop();
}

void Spinner::tick()
{
    static const char frames[] = "|/-\\";

    const auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_).count() < intervalMs_) return;
    last_ = now;

    std::cout << '\r' << frames[frame_ % 4] << ' ' << label_ << std::flush;
    ++frame_;
}

void Spinner::stop(const std::string& finalMessage)
{
    std::cout << '\r' << std::string(2 + label_.size(), ' ') << '\r' << std::flush;
    if (!finalMessage.empty()) std::cout << finalMessage << '\n';
    stopped_ = true;
}

// ============================================================
//  Stopwatch
// ============================================================

Stopwatch::Stopwatch()
{
    start_ = stop_ = std::chrono::steady_clock::now();
}

void Stopwatch::start()
{
    start_ = std::chrono::steady_clock::now();
    running_ = true;
}

void Stopwatch::stop()
{
    stop_ = std::chrono::steady_clock::now();
    running_ = false;
}

void Stopwatch::reset()
{
    start_ = stop_ = std::chrono::steady_clock::now();
    running_ = false;
}

double Stopwatch::elapsed() const
{
    const auto end = running_ ? std::chrono::steady_clock::now() : stop_;
    return std::chrono::duration<double>(end - start_).count();
}

std::string Stopwatch::elapsedText() const
{
    return formatDuration(elapsed());
}

} // namespace nova
