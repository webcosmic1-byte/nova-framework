// ============================================================
//  system_kit — Section K chunk 3 ka demo
//
//  Terminal, Progress, SystemInfo, Process, Signals, Telemetry, Tracing
//  sab ek chhoti si CLI me.
//
//  Build:  cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//          cmake --build build --target example_system_kit
//  Run:    ./build/example_system_kit
// ============================================================

#include <nova/Process.hpp>
#include <nova/Progress.hpp>
#include <nova/Signals.hpp>
#include <nova/SystemInfo.hpp>
#include <nova/Terminal.hpp>
#include <nova/Telemetry.hpp>
#include <nova/Tracing.hpp>

#include <chrono>
#include <iostream>
#include <string>
#include <thread>

namespace {

namespace T = nova::Terminal;

void section(const std::string& title)
{
    std::cout << "\n" << T::bold(title) << "\n";
}

void demoTerminal()
{
    section("1. Terminal — colour, box, table, spinner");

    std::cout << T::paint("green", T::Color::Green) << " "
              << T::paint("red", T::Color::Red) << " "
              << T::paint("bright cyan", T::Color::BrightCyan) << " "
              << T::fg256("256-colour", 208) << " "
              << T::fgRgb("truecolor", T::Rgb{255, 128, 0}) << " "
              << T::bold("bold") << " " << T::underline("underline") << "\n";

    T::Box box("nova::Terminal::Box");
    box.setBorder(T::Box::Border::Rounded);
    box.setText("border: single / double / rounded / ascii\ntitle top border me aata hai\n"
                "aur ANSI-aware width se alignment kabhi nahi tootta");
    std::cout << box.render() << "\n\n";

    T::Table table;
    table.setBorder(T::Table::Border::Single);
    table.setHeader({"module", "status", "lines"});
    table.setAlign(2, T::Table::Align::Right);
    table.addRow({"Terminal", T::paint("done", T::Color::Green), "1200"});
    table.addRow({"Progress", T::paint("done", T::Color::Green), "980"});
    table.addRow({"Process", T::paint("done", T::Color::Yellow), "1150"});
    std::cout << table.render() << "\n";

    std::cout << "supportsAnsi()  = " << (T::supportsAnsi() ? "true" : "false") << "\n";
    std::cout << "supportsColor() = " << (T::supportsColor() ? "true" : "false") << "\n";

    T::Spinner spinner("spinner ghoom raha hai", T::Spinner::Frames::Braille);
    spinner.start();
    for (int i = 0; i < 12; ++i) {
        spinner.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
    spinner.stop(T::paint("ho gaya", T::Color::Green));
}

void demoProgress()
{
    section("2. Progress — bar + parallel task runner");

    nova::Progress::Bar bar(20, "kaam", 30);
    for (int i = 0; i < 20; ++i) {
        bar.advance();
        bar.draw();
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    bar.done();

    nova::Progress::TaskRunner runner(3);
    runner.add("compile", []() { std::this_thread::sleep_for(std::chrono::milliseconds(60)); });
    runner.add("unit tests", []() { std::this_thread::sleep_for(std::chrono::milliseconds(40)); });
    runner.add("lint", []() { throw std::runtime_error("warning: unused variable"); });
    runner.add("package", []() { std::this_thread::sleep_for(std::chrono::milliseconds(20)); });

    const std::vector<nova::Progress::TaskResult> results = runner.run();
    (void)results;
    std::cout << "\n" << runner.summaryTable() << "\n";
}

void demoSystemInfo()
{
    section("3. SystemInfo — machine ka bhoogol");
    std::cout << nova::SystemInfo::summary();
    std::cout << "env NOVA_DEMO = "
              << nova::SystemInfo::env("NOVA_DEMO", "(set nahi hai)") << "\n";
}

void demoProcess()
{
    section("4. Process — run / which");

    const auto which = nova::Process::which(
#if defined(_WIN32)
        "cmd"
#else
        "sh"
#endif
    );
    std::cout << "which -> " << (which.empty() ? "(nahi mila)" : which) << "\n";

    const nova::Process::Result result = nova::Process::runShell("echo namaste from a child process");
    std::cout << "exit code: " << result.exitCode << "\n";
    std::cout << "stdout   : " << result.stdoutText;

    nova::Process::Options options;
    options.timeoutSeconds = 0.5;
    const nova::Process::Result slow = nova::Process::run(
#if defined(_WIN32)
        "ping", {"-n", "5", "127.0.0.1"}, options
#else
        "sleep", {"5"}, options
#endif
    );
    std::cout << "timeout demo -> timedOut=" << (slow.timedOut ? "true" : "false") << "\n";
}

void demoSignals()
{
    section("5. Signals — SIGINT/SIGTERM aur graceful shutdown");

    nova::Signals::onShutdown([]() { std::cout << "  shutdown callback chala\n"; });
    nova::Signals::install();
    std::cout << "handler laga: " << (nova::Signals::installed() ? "haan" : "nahi") << "\n";

    // demo ke liye khud hi stop maang lete hain
    nova::Signals::requestStop(nova::Signals::signalNumber("SIGTERM"));
    std::cout << "stopRequested: " << (nova::Signals::stopRequested() ? "true" : "false")
              << " (signal " << nova::Signals::signalName(nova::Signals::lastSignal()) << ")\n";
    nova::Signals::runShutdown();
    nova::Signals::uninstall();
    nova::Signals::reset();
}

void demoTelemetry()
{
    section("6. Telemetry — counters, gauges, histograms");

    nova::Telemetry::Registry registry;
    registry.setPrefix("demo_");

    auto& requests = registry.counter("requests_total", {{"method", "GET"}}, "total requests");
    auto& memory = registry.gauge("memory_bytes", {}, "memory usage");
    auto& latency = registry.histogram("request_seconds", {}, "request latency");

    for (int i = 0; i < 5; ++i) {
        requests.inc();
        {
            nova::Telemetry::ScopedTimer timer(latency);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    memory.set(64 * 1024 * 1024);

    std::cout << registry.render();
    std::cout << "\nJSON snapshot:\n" << registry.snapshotText(2) << "\n";
}

void demoProcessWithTracing()
{
    section("7. Tracing — request id, spans, JSON export");

    nova::Tracing::Tracer tracer;
    tracer.setMaxFinished(64);

    const std::string requestId = nova::Tracing::newRequestId();
    std::cout << "request id: " << requestId << "\n";

    {
        nova::Tracing::SpanScope request("GET /api/users", &tracer);
        request.span().setAttribute("request.id", requestId)
                     .setAttribute("http.method", "GET")
                     .setAttribute("http.route", "/api/users");

        const int rows = nova::Tracing::trace("db.query", []() {
            nova::Tracing::currentSpan()->setAttribute("db.system", "sqlite")
                                         .setAttribute("db.rows", 42);
            return 42;
        });

        nova::Tracing::SpanScope child("render", &tracer);
        child.span().setAttribute("rows", rows);
        child.span().addEvent("template-loaded");
    }

    std::cout << tracer.exportJsonString(2) << "\n";
    std::cout << "finished spans: " << tracer.finishedCount() << "\n";
}

} // namespace

int main()
{
    std::cout << T::bold("nova Section K3 — system + terminal + observability") << "\n";
    if (!T::supportsColor()) {
        std::cout << "(terminal colour support nahi hai — plain output)\n";
    }

    demoTerminal();
    demoProgress();
    demoSystemInfo();
    demoProcess();
    demoSignals();
    demoTelemetry();
    demoProcessWithTracing();

    std::cout << "\n" << T::paint("sab demo ho gaye", T::Color::Green) << "\n";
    return 0;
}
