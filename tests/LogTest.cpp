// ============================================================
//  nova::Log self-check
// ============================================================

#include <nova/Log.hpp>
#include <nova/File/FileSystem.hpp>

#include <cstdio>
#include <memory>
#include <string>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// FileSink rotates to path.1 .. path.N — remove the file and every rotated copy.
void removeLogFiles(const std::string& path, int maxFiles = 3)
{
    std::remove(path.c_str());
    for (int i = 1; i <= maxFiles; ++i) {
        std::remove((path + "." + std::to_string(i)).c_str());
    }
}

} // namespace

int main()
{
    std::printf("nova::Log self-check\n");
    std::printf("====================\n\n");

    // ---- levels ----
    checkStr("levelName/Info", logLevelName(LogLevel::Info), "INFO");
    checkStr("levelName/Warn", logLevelName(LogLevel::Warn), "WARN");
    checkStr("levelFromString/info", logLevelName(logLevelFromString("info")), "INFO");
    checkStr("levelFromString/WARNING", logLevelName(logLevelFromString("WARNING")), "WARN");
    checkStr("levelFromString/unknown", logLevelName(logLevelFromString("nope", LogLevel::Debug)), "DEBUG");

    // ---- colours ----
    logSetColorEnabled(true);
    checkStr("colorize/red", logColorize("x", LogColor::Red), "\033[31mx\033[0m");
    checkStr("colorize/default", logColorize("x", LogColor::Default), "x");
    logSetColorEnabled(false);
    checkStr("colorize/disabled", logColorize("x", LogColor::Red), "x");
    logSetColorEnabled(true);

    // ---- pattern ----
    {
        LogRecord r;
        r.level = LogLevel::Warn;
        r.message = "hello";
        r.logger = "app";
        r.file = "main.cpp";
        r.line = 42;
        r.threadId = 7;
        r.time = "T";
        logSetColorEnabled(false);
        checkStr("pattern", formatLogRecord(r, "{time} [{level}] {msg}", true), "T [WARN] hello");
        checkStr("pattern/all", formatLogRecord(r, "{name}:{file}:{line} {msg} ({thread})", true),
                 "app:main.cpp:42 hello (7)");
        checkStr("pattern/unknown", formatLogRecord(r, "{nope} {msg}", true), "{nope} hello");
        logSetColorEnabled(true);
    }

    // ---- Logger + MemorySink ----
    {
        Logger lg("test");
        auto sink = std::make_shared<MemorySink>();
        lg.addSink(sink);
        lg.setLevel(LogLevel::Info);
        lg.setPattern("{level} {msg}");

        lg.trace("no");
        lg.debug("no");
        lg.info("one");
        lg.warn("two");
        lg.error("three");
        checkInt("logger count", static_cast<long long>(sink->count()), 3);
        checkBool("logger level filter", contains(sink->last(), "three"), true);
        checkBool("logger message", contains(sink->join(), "one"), true);
        checkBool("logger skipped trace", contains(sink->join(), "no"), false);

        sink->clear();
        checkInt("memory clear", static_cast<long long>(sink->count()), 0);
        lg.setLevel(LogLevel::Off);
        lg.fatal("nothing");
        checkInt("logger Off", static_cast<long long>(sink->count()), 0);
    }

    // ---- Logger registry ----
    {
        Logger::reset();
        Logger& a = Logger::get("alpha");
        Logger& b = Logger::get("alpha");
        checkBool("registry same object", &a == &b, true);
        checkBool("defaultLogger", &Logger::defaultLogger() == &Logger::get("default"), true);
        Logger::reset();
    }

    // ---- FileSink + rotation ----
    {
        const std::string path = "nova_log_test.tmp";
        removeLogFiles(path, 3);
        {
            FileSink fs(path, 40, 3);       // rotate every 40 bytes
            Logger lg("filetest");
            lg.addSink(std::make_shared<FileSink>(path, 40, 3));
            lg.setPattern("{msg}");
            lg.setLevel(LogLevel::Info);
            for (int i = 0; i < 20; ++i) lg.info("line-" + std::to_string(i) + "-abcdef");
            lg.flush();
        }
        checkBool("file sink wrote", FileSystem::exists(path), true);
        checkBool("file sink rotated", FileSystem::exists(path + ".1"), true);
        const std::string content = FileSystem::readAll(path);
        checkBool("file content has line", contains(content, "line-"), true);
        checkBool("file content has no ansi", contains(content, "\033"), false);
        removeLogFiles(path, 3);
    }

    // ---- Log facade ----
    {
        Logger::reset();
        auto sink = std::make_shared<MemorySink>();
        Logger::defaultLogger().addSink(sink);
        Logger::defaultLogger().setPattern("{msg}");
        Log::setLevel(LogLevel::Debug);
        Log::debug("d");
        Log::info("i");
        Log::setLevel(LogLevel::Warn);
        Log::info("skipped");
        Log::error("e");
        checkInt("Log facade count", static_cast<long long>(sink->count()), 3);
        checkStr("Log facade last", sink->last(), "e");
        checkBool("Log::level", Log::level() == LogLevel::Warn, true);
        Logger::reset();
    }

    // ---- ProgressBar ----
    {
        ProgressBar bar(10, "dl");
        checkInt("bar total", static_cast<long long>(bar.total()), 10);
        checkInt("bar value 0", static_cast<long long>(bar.value()), 0);
        checkBool("bar percent 0", bar.percent() == 0.0, true);
        bar.increment(5);
        checkInt("bar value 5", static_cast<long long>(bar.value()), 5);
        checkBool("bar percent 50", bar.percent() > 49.9 && bar.percent() < 50.1, true);
        const std::string line = bar.render();
        checkBool("bar render has %", contains(line, "%"), true);
        checkBool("bar render has label", contains(line, "dl"), true);
        checkBool("bar render has ETA", contains(line, "ETA"), true);
        bar.set(999);
        checkInt("bar clamps to total", static_cast<long long>(bar.value()), 10);
        bar.finish();
    }

    // ---- Spinner ----
    {
        Spinner sp("working", 0);
        sp.tick();
        sp.tick();
        checkBool("spinner not stopped", sp.stopped(), false);
        sp.stop("done");
        checkBool("spinner stopped", sp.stopped(), true);
    }

    // ---- Stopwatch ----
    {
        Stopwatch sw;
        sw.start();
        checkBool("stopwatch running", sw.running(), true);
        sw.stop();
        checkBool("stopwatch stopped", sw.running(), false);
        checkBool("stopwatch elapsed >= 0", sw.elapsed() >= 0.0, true);
        checkBool("stopwatch text ends with s", !sw.elapsedText().empty() && sw.elapsedText().back() == 's', true);
        sw.reset();
    }

    // ---- regression: MemorySink plain text, Off never logs, FileSink existing size ----
    {
        Logger lg("reg");
        auto m = std::make_shared<MemorySink>();
        lg.addSink(m);
        lg.setPattern("{level} {msg}");
        lg.setLevel(LogLevel::Info);
        logSetColorEnabled(true);
        lg.info("plain");
        checkBool("memory sink has no ansi", m->last().find('\033') == std::string::npos, true);
        checkBool("memory sink keeps text", contains(m->last(), "plain"), true);
        lg.log(LogLevel::Off, "off msg");
        checkInt("log(Off) is rejected", static_cast<long long>(m->count()), 1);
    }
    {
        const std::string path = "nova_log_rotate_test.tmp";
        removeLogFiles(path, 2);
        FileSystem::writeAll(path, std::string(40, 'x'));      // 40 bytes already there
        {
            FileSink fs(path, 10, 2);                          // limit 10: must rotate at once
            fs.write(LogRecord{}, "line");
        }
        checkBool("existing file size counted", FileSystem::exists(path + ".1"), true);
        removeLogFiles(path, 2);
    }
    {
        Logger::reset();
        Log::setFile("nova_log_setfile_test.tmp");
        Log::setFile("nova_log_setfile_test.tmp");
        checkInt("setFile twice = one sink", static_cast<long long>(Logger::defaultLogger().sinkCount()), 2);
        Logger::reset();
        std::remove("nova_log_setfile_test.tmp");
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
