// ============================================================
//  examples/log_example.cpp — nova::Log, Logger, sinks, ProgressBar, Stopwatch
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_log_example
//      ./build/example_log_example
// ============================================================

#include <nova/Log.hpp>

#include <chrono>
#include <iostream>
#include <memory>
#include <thread>

int main()
{
    // ---- static shortcuts (default logger) ----
    nova::Log::setLevel(nova::LogLevel::Debug);
    nova::Log::setColor(false);                     // plain output, file me bhi theek
    nova::Log::info("server started");
    nova::Log::warn("slow query: 1200 ms");
    nova::Log::debug("debug detail");

    // macros: file + line ke saath
    NOVA_LOG_INFO("macro log line");

    // ---- apna named logger + sinks ----
    nova::Logger& dbLog = nova::Logger::get("db");
    dbLog.setLevel(nova::LogLevel::Debug);
    dbLog.setPattern("{time} [{level}] {name}: {msg}");

    auto memory = std::make_shared<nova::MemorySink>();
    dbLog.addSink(memory);
    dbLog.info("connected");
    dbLog.error("timeout");
    std::cout << "memory sink lines = " << memory->count() << "\n";
    std::cout << "last line: " << memory->last() << "\n";

    // file sink (size par rotate)
    auto file = std::make_shared<nova::FileSink>("nova_log_example.log", 1024 * 1024, 2);
    dbLog.addSink(file);
    dbLog.info("written to file too");
    dbLog.flush();
    std::cout << "file sink open = " << (file->isOpen() ? "yes" : "no")
              << " written = " << file->written() << "\n";

    // ---- ProgressBar ----
    nova::ProgressBar bar(10, "work");
    for (int i = 0; i < 10; ++i) bar.increment();
    bar.finish();

    // ---- Spinner ----
    nova::Spinner sp("loading");
    for (int i = 0; i < 3; ++i) {
        sp.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    sp.stop("done");

    // ---- Stopwatch ----
    nova::Stopwatch sw;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    sw.stop();
    std::cout << "stopwatch: " << sw.elapsedText() << " (" << sw.elapsed() << "s)\n";

    // ---- helpers ----
    std::cout << "level name: " << nova::logLevelName(nova::LogLevel::Warn) << "\n";
    std::cout << "from string: " << nova::logLevelName(nova::logLevelFromString("error")) << "\n";

    return 0;
}
