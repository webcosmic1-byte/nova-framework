#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Log — logging with levels, colours, sinks and patterns
//
//  Usage:
//      nova::Log::info("server started");
//      nova::Log::warn("slow query: " + std::to_string(ms) + " ms");
//      nova::Log::setLevel(nova::LogLevel::Debug);
//      nova::Log::setFile("app.log");                 // also write to a file
//
//      nova::ProgressBar bar(100, "download");
//      for (...) bar.increment();
//      bar.finish();
//
//  Levels (low -> high): Trace, Debug, Info, Warn, Error, Fatal, Off.
//  A logger prints a message only when its level is >= its own level.
// ============================================================

enum class LogLevel : int {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warn = 3,
    Error = 4,
    Fatal = 5,
    Off = 6
};

const char* logLevelName(LogLevel level);     // "TRACE", "DEBUG", "INFO", "WARN", "ERROR", "FATAL", "OFF"
LogLevel logLevelFromString(const std::string& name, LogLevel fallback = LogLevel::Info);

// ANSI colours (for terminals).
enum class LogColor : int {
    Default = 0,
    Black, Red, Green, Yellow, Blue, Magenta, Cyan, White, Gray,
    BrightRed, BrightGreen, BrightYellow, BrightBlue, BrightMagenta, BrightCyan, BrightWhite
};

const char* logColorCode(LogColor color);     // "\033[31m" ... or "" for Default
std::string logColorize(const std::string& text, LogColor color);

bool logColorEnabled();                       // global colour switch
void logSetColorEnabled(bool on);
bool logSupportsColor();                      // is stdout a terminal?

// One log line, before formatting.
struct LogRecord {
    LogLevel level = LogLevel::Info;
    std::string message;
    std::string logger;       // logger name
    std::string file;         // source file (optional)
    int line = 0;             // source line (optional)
    std::string time;         // "2026-12-25 12:00:00.123"
    std::uint64_t threadId = 0;
};

// Turns a record into text using a pattern.
// Placeholders: {time} {level} {msg} {name} {file} {line} {thread}
std::string formatLogRecord(const LogRecord& record, const std::string& pattern, bool color);

// Turns a record into one JSON line (structured logs).
// {"time":"...","level":"info","logger":"default","msg":"...","file":"...","line":0,"thread":0}
std::string formatLogRecordJson(const LogRecord& record);

// ============================================================
//  Sinks — where the lines go
// ============================================================

class LogSink {
public:
    virtual ~LogSink() = default;
    virtual void write(const LogRecord& record, const std::string& formatted) = 0;
    virtual void flush() {}
};

// Writes to the console (stdout, or stderr when asked).
class ConsoleSink : public LogSink {
private:
    bool color_;
    bool useStderr_;
    bool autoFlush_ = true;

public:
    explicit ConsoleSink(bool useColor = true, bool useStderr = false);
    void write(const LogRecord& record, const std::string& formatted) override;
    void flush() override;

    void setColor(bool on) { color_ = on; }
    bool color() const { return color_; }
    void setStderr(bool on) { useStderr_ = on; }
    bool useStderr() const { return useStderr_; }
    void setAutoFlush(bool on) { autoFlush_ = on; }     // false = faster, flush() yourself
    bool autoFlush() const { return autoFlush_; }
};

// Writes to a file, with optional size based rotation (app.log -> app.log.1 -> ...).
class FileSink : public LogSink {
private:
    std::string path_;
    std::ofstream stream_;
    std::size_t maxBytes_;
    int maxFiles_;
    std::uint64_t written_ = 0;
    std::uint64_t bytes_ = 0;
    mutable std::mutex mutex_;    // do loggers ek hi FileSink share karein to bhi safe
    bool failed_ = false;         // write / re-open fail hua
    bool errorReported_ = false;  // stderr par ek hi baar shikayat

    void rotate();
    void reportFailure(const char* what);

public:
    explicit FileSink(const std::string& path, std::size_t maxBytes = 0, int maxFiles = 0);
    ~FileSink() override;
    void write(const LogRecord& record, const std::string& formatted) override;
    void flush() override;

    const std::string& path() const { return path_; }
    bool isOpen() const;
    bool hasError() const;                               // write/re-open fail hua tha?
    std::uint64_t written() const { return written_; }   // lines written
    std::uint64_t bytes() const { return bytes_; }       // bytes written

    void setMaxBytes(std::size_t n) { maxBytes_ = n; }
    void setMaxFiles(int n) { maxFiles_ = n; }
};

// Keeps the lines in memory (handy for tests and for reading logs back).
class MemorySink : public LogSink {
private:
    std::vector<std::string> lines_;
    mutable std::mutex mutex_;    // do thread ek hi sink par log karein to bhi safe

public:
    void write(const LogRecord& record, const std::string& formatted) override;

    // snapshot: lock ke andar copy milti hai (pehle reference bahar leak hota tha
    // aur doosra thread usi vector ko badal deta tha -> data race)
    std::vector<std::string> lines() const;
    std::size_t count() const;
    std::string last() const;
    std::string join(const std::string& sep = "\n") const;
    void clear();
};

// ============================================================
//  Logger — one named logger: level + sinks + pattern
// ============================================================

class Logger {
private:
    std::string name_;
    std::atomic<LogLevel> level_{LogLevel::Info};
    std::string pattern_ = "{time} [{level}] {msg}";
    std::atomic<bool> json_{false};
    std::vector<std::shared_ptr<LogSink>> sinks_;
    mutable std::mutex mutex_;

public:
    explicit Logger(std::string name = "default");

    const std::string& name() const { return name_; }

    void setLevel(LogLevel level) { level_.store(level); }
    LogLevel level() const { return level_.load(); }

    // "Off" is never a message level, and nothing passes when the logger is Off
    bool shouldLog(LogLevel level) const
    {
        const LogLevel own = level_.load();
        return level != LogLevel::Off && own != LogLevel::Off && level >= own;
    }

    void setPattern(const std::string& pattern);
    std::string pattern() const;

    // structured JSON lines (pattern ki jagah)
    void setJson(bool on) { json_.store(on); }
    bool json() const { return json_.load(); }

    void addSink(std::shared_ptr<LogSink> sink);
    bool hasFileSink(const std::string& path) const;      // already logging to this file?
    void clearSinks();
    std::size_t sinkCount() const;

    void log(LogLevel level, const std::string& message, const char* file = nullptr, int line = 0);

    void trace(const std::string& message, const char* file = nullptr, int line = 0);
    void debug(const std::string& message, const char* file = nullptr, int line = 0);
    void info(const std::string& message, const char* file = nullptr, int line = 0);
    void warn(const std::string& message, const char* file = nullptr, int line = 0);
    void error(const std::string& message, const char* file = nullptr, int line = 0);
    void fatal(const std::string& message, const char* file = nullptr, int line = 0);

    void flush();

    // ---- the shared loggers (one per name) ----
    static Logger& get(const std::string& name = "default");
    static Logger& defaultLogger();
    static void reset();          // drop all named loggers (tests / restart)
};

// ============================================================
//  Log — static shortcuts that use the default logger
// ============================================================

class Log {
public:
    static void setLevel(LogLevel level);
    static LogLevel level();

    static void setPattern(const std::string& pattern);
    static void setJson(bool on);          // JSON line format on/off
    static bool json();
    static void setLevelFromEnv(const std::string& envName = "NOVA_LOG_LEVEL");   // env se level
    static void setColor(bool on);
    static bool color();
    static void setFile(const std::string& path, std::size_t maxBytes = 0, int maxFiles = 0);
    static void flush();

    static void trace(const std::string& message, const char* file = nullptr, int line = 0);
    static void debug(const std::string& message, const char* file = nullptr, int line = 0);
    static void info(const std::string& message, const char* file = nullptr, int line = 0);
    static void warn(const std::string& message, const char* file = nullptr, int line = 0);
    static void error(const std::string& message, const char* file = nullptr, int line = 0);
    static void fatal(const std::string& message, const char* file = nullptr, int line = 0);
};

// ============================================================
//  ProgressBar — [####------] 40% 4/10 | 2.1/s | ETA 2.8s
// ============================================================

class ProgressBar {
private:
    std::size_t total_ = 0;
    std::size_t value_ = 0;
    std::size_t width_ = 40;
    std::string label_;
    bool showEta_ = true;
    bool color_ = true;
    bool finished_ = false;
    bool printed_ = false;
    std::chrono::steady_clock::time_point start_;

public:
    explicit ProgressBar(std::size_t total, std::string label = "", std::size_t width = 40,
                         bool showEta = true);
    ~ProgressBar();

    void set(std::size_t value);
    void increment(std::size_t by = 1);
    void finish();
    void reset(std::size_t total);
    void setLabel(const std::string& label) { label_ = label; }
    void setColor(bool on) { color_ = on; }

    std::size_t value() const { return value_; }
    std::size_t total() const { return total_; }
    std::size_t width() const { return width_; }

    double percent() const;      // 0 .. 100
    double elapsed() const;      // seconds
    double rate() const;         // units per second
    double eta() const;          // seconds left
    std::string render() const;  // the line (without the leading \r)
};

// ============================================================
//  Spinner — | / - \  while something is running
// ============================================================

class Spinner {
private:
    std::string label_;
    int intervalMs_;
    std::size_t frame_ = 0;
    bool stopped_ = false;
    std::chrono::steady_clock::time_point last_;

public:
    explicit Spinner(std::string label = "", int intervalMs = 80);
    ~Spinner();

    void tick();                             // advance one frame (prints "\r ...")
    void stop(const std::string& finalMessage = "");
    bool stopped() const { return stopped_; }
};

// ============================================================
//  Stopwatch — measure elapsed time
// ============================================================

class Stopwatch {
private:
    std::chrono::steady_clock::time_point start_;
    std::chrono::steady_clock::time_point stop_;
    bool running_ = false;

public:
    Stopwatch();
    void start();
    void stop();
    void reset();
    bool running() const { return running_; }

    double elapsed() const;              // seconds
    std::string elapsedText() const;     // "1.23s", "1m 2s", "1h 2m 3s"
};

} // namespace nova

// ============================================================
//  Short macros: level + file + line in one line of code
// ============================================================

#define NOVA_LOG_TRACE(msg) ::nova::Logger::defaultLogger().log(::nova::LogLevel::Trace, (msg), __FILE__, __LINE__)
#define NOVA_LOG_DEBUG(msg) ::nova::Logger::defaultLogger().log(::nova::LogLevel::Debug, (msg), __FILE__, __LINE__)
#define NOVA_LOG_INFO(msg)  ::nova::Logger::defaultLogger().log(::nova::LogLevel::Info,  (msg), __FILE__, __LINE__)
#define NOVA_LOG_WARN(msg)  ::nova::Logger::defaultLogger().log(::nova::LogLevel::Warn,  (msg), __FILE__, __LINE__)
#define NOVA_LOG_ERROR(msg) ::nova::Logger::defaultLogger().log(::nova::LogLevel::Error, (msg), __FILE__, __LINE__)
#define NOVA_LOG_FATAL(msg) ::nova::Logger::defaultLogger().log(::nova::LogLevel::Fatal, (msg), __FILE__, __LINE__)
