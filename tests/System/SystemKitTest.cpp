// ============================================================
//  SystemKitTest — Section K chunk 3 ka poora system kit
//
//  Terminal, Progress, SystemInfo, Process, Signals, Telemetry, Tracing.
//  Sab offline + deterministic; pipe me bhi chal jaata hai (ctest aise hi
//  chalata hai), isliye ANSI/colour sirf explicit option se check karte hain.
// ============================================================

#include <nova/Process.hpp>
#include <nova/Progress.hpp>
#include <nova/Signals.hpp>
#include <nova/SystemInfo.hpp>
#include <nova/Terminal.hpp>
#include <nova/Test.hpp>
#include <nova/Telemetry.hpp>
#include <nova/Tracing.hpp>

#include <atomic>
#include <chrono>
#include <csignal>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

std::vector<std::string> splitLines(const std::string& text)
{
    std::vector<std::string> lines;
    std::string current;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            lines.push_back(current);
            current.clear();
            continue;
        }
        current.push_back(text[i]);
    }
    if (!current.empty()) {
        lines.push_back(current);
    }
    return lines;
}

// Saari lines ki visible width barabar hai? (ANSI-aware alignment check)
bool linesAligned(const std::string& text)
{
    const std::vector<std::string> lines = splitLines(text);
    if (lines.empty()) {
        return false;
    }
    const std::size_t expected = nova::Terminal::visibleWidth(lines[0]);
    for (const auto& line : lines) {
        if (nova::Terminal::visibleWidth(line) != expected) {
            return false;
        }
    }
    return true;
}

} // namespace

// ------------------------------------------------------------
//  Terminal
// ------------------------------------------------------------

void testTerminal()
{
    using namespace nova::Terminal;

    // ---- style / colour codes ----
    NOVA_CHECK_STR_EQ(std::string(styleCode(Style::Bold)), "\x1b[1m");
    NOVA_CHECK_STR_EQ(std::string(styleCode(Style::Reset)), "\x1b[0m");
    NOVA_CHECK_STR_EQ(std::string(colorCode(Color::Red)), "\x1b[31m");
    NOVA_CHECK_STR_EQ(std::string(colorCode(Color::BrightCyan)), "\x1b[96m");
    NOVA_CHECK_STR_EQ(std::string(bgColorCode(Color::Blue)), "\x1b[44m");
    NOVA_CHECK_STR_EQ(std::string(colorCode(Color::Default)), "");
    NOVA_CHECK_STR_EQ(reset(), "\x1b[0m");

    NOVA_CHECK_STR_EQ(paint("hi", Color::Green), "\x1b[32mhi\x1b[0m");
    NOVA_CHECK_STR_EQ(paint("hi", Color::Red, Color::White), "\x1b[31;47mhi\x1b[0m");
    NOVA_CHECK_STR_EQ(paint("hi", Color::Default), "hi");
    NOVA_CHECK_STR_EQ(bold("x"), "\x1b[1mx\x1b[0m");
    NOVA_CHECK_STR_EQ(underline("x"), "\x1b[4mx\x1b[0m");
    NOVA_CHECK_STR_EQ(fg256("x", 200), "\x1b[38;5;200mx\x1b[0m");
    NOVA_CHECK_STR_EQ(bg256("x", 9), "\x1b[48;5;9mx\x1b[0m");
    NOVA_CHECK_STR_EQ(fg256("x", 999), "\x1b[38;5;255mx\x1b[0m");       // clamp
    NOVA_CHECK_STR_EQ(fgRgb("x", Rgb{1, 2, 3}), "\x1b[38;2;1;2;3mx\x1b[0m");
    NOVA_CHECK_STR_EQ(bgRgb("x", Rgb{10, 20, 30}), "\x1b[48;2;10;20;30mx\x1b[0m");
    NOVA_CHECK_STR_EQ(red("r"), "\x1b[31mr\x1b[0m");

    // ---- cursor ----
    NOVA_CHECK_STR_EQ(cursorUp(), "\x1b[1A");
    NOVA_CHECK_STR_EQ(cursorDown(3), "\x1b[3B");
    NOVA_CHECK_STR_EQ(cursorTo(4, 2), "\x1b[2;4H");
    NOVA_CHECK_STR_EQ(cursorToColumn(7), "\x1b[7G");
    NOVA_CHECK_STR_EQ(cursorHide(), "\x1b[?25l");
    NOVA_CHECK_STR_EQ(cursorShow(), "\x1b[?25h");
    NOVA_CHECK_STR_EQ(clearLine(), "\x1b[2K");
    NOVA_CHECK_STR_EQ(cursorHome(), "\x1b[H");

    // ---- strip / width ----
    NOVA_CHECK_STR_EQ(stripAnsi("\x1b[31mred\x1b[0m!"), "red!");
    NOVA_CHECK_STR_EQ(stripAnsi("plain"), "plain");
    NOVA_CHECK_EQ(visibleWidth("\x1b[31mred\x1b[0m"), static_cast<std::size_t>(3));
    NOVA_CHECK_EQ(visibleWidth("abcde"), static_cast<std::size_t>(5));
    NOVA_CHECK_EQ(visibleWidth(""), static_cast<std::size_t>(0));
    // box drawing char = 1 column (UTF-8 me 3 bytes hote hain)
    NOVA_CHECK_EQ(visibleWidth("\xE2\x94\x80"), static_cast<std::size_t>(1));

    NOVA_CHECK_STR_EQ(padRight("ab", 5), "ab   ");
    NOVA_CHECK_STR_EQ(padLeft("ab", 5), "   ab");
    NOVA_CHECK_STR_EQ(padCenter("ab", 6), "  ab  ");
    NOVA_CHECK_STR_EQ(padRight("\x1b[31mab\x1b[0m", 4), "\x1b[31mab\x1b[0m  ");   // ANSI aware
    NOVA_CHECK_STR_EQ(padRight("abcdef", 3), "abcdef");                          // chhota nahi karta

    NOVA_CHECK_STR_EQ(truncateVisible("abcdefgh", 5), "abcde");
    NOVA_CHECK_STR_EQ(truncateVisible("abc", 5), "abc");
    NOVA_CHECK_STR_EQ(truncateVisible("abcdefgh", 5, "..."), "ab...");
    {
        const std::string colored = truncateVisible(paint("abcdefgh", Color::Red), 4);
        NOVA_CHECK_EQ(visibleWidth(colored), static_cast<std::size_t>(4));
        NOVA_CHECK_TRUE(colored.find("\x1b[0m") != std::string::npos);           // reset laga
    }

    // ---- detection (pipe me false, explicit option se true) ----
    setColorAuto();
    NOVA_CHECK_FALSE(colorForced());
    NOVA_CHECK_FALSE(supportsColor());          // ctest pipe se chalata hai
    setColorEnabled(true);
    NOVA_CHECK_TRUE(colorForced());
    NOVA_CHECK_TRUE(supportsColor());
    setColorEnabled(false);
    NOVA_CHECK_FALSE(supportsColor());
    setColorAuto();
    NOVA_CHECK_FALSE(colorForced());

    // ---- Table ----
    {
        Table table;
        table.setBorder(Table::Border::Single);
        table.setHeader({"name", "status"});
        table.addRow({"build", paint("pass", Color::Green)});
        table.addRow({"lint", "ok"});
        table.addRow({"unit-tests", "ok"});
        const std::string text = table.render();

        NOVA_CHECK_TRUE(linesAligned(text));                 // coloured cell alignment nahi todta
        NOVA_CHECK_TRUE(text.find("name") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("unit-tests") != std::string::npos);
        const std::vector<std::string> lines = splitLines(text);
        NOVA_CHECK_EQ(lines.size(), static_cast<std::size_t>(7));    // 3 borders + header + 3 rows
        NOVA_CHECK_STR_EQ(stripAnsi(lines[0]).substr(0, 3), "\xE2\x94\x8C");   // single top-left corner
        NOVA_CHECK_EQ(table.columnCount(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(table.rowCount(), static_cast<std::size_t>(3));

        const std::vector<std::size_t> widths = table.columnWidths();
        NOVA_CHECK_EQ(widths.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(widths[0], static_cast<std::size_t>(10));   // "unit-tests"
        NOVA_CHECK_EQ(widths[1], static_cast<std::size_t>(6));    // "status"
    }
    {
        Table table;
        table.setBorder(Table::Border::None);
        table.setHeader({"a", "b"});
        table.addRow({"1", "2"});
        const std::string text = table.render();
        NOVA_CHECK_TRUE(text.find("+-") == std::string::npos);      // koi border nahi
        NOVA_CHECK_TRUE(text.find("a") != std::string::npos);
    }
    {
        Table table;
        table.setBorder(Table::Border::Ascii);
        table.setAlign(1, Table::Align::Right);
        table.addRow({"x", "1"});
        table.addRow({"yy", "22"});
        const std::string text = table.render();
        const std::vector<std::string> lines = splitLines(text);
        NOVA_CHECK_TRUE(lines.size() >= 4);
        NOVA_CHECK_TRUE(text.find("|  1 |") != std::string::npos);  // right aligned
        NOVA_CHECK_TRUE(linesAligned(text));
    }
    {
        Table table;                                   // maxWidth -> columns sikudte hain
        table.setBorder(Table::Border::Ascii);
        table.addRow({"aaaaaaaaaaaaaaaaaaaa", "bbbbbbbbbbbbbbbbbbbb"});
        table.setMaxWidth(24);
        const std::string text = table.render();
        NOVA_CHECK_TRUE(visibleWidth(splitLines(text)[0]) <= 24);
    }
    {
        Table empty;                                   // khaali table -> khaali string
        NOVA_CHECK_STR_EQ(empty.render(), "");
    }

    // ---- Box ----
    {
        Box box("Deploy");
        box.setBorder(Box::Border::Rounded);
        box.setText("version 1.2.3\nregion: ap-south-1");
        const std::string text = box.render();
        const std::vector<std::string> lines = splitLines(text);
        NOVA_CHECK_EQ(lines.size(), static_cast<std::size_t>(4));   // top + 2 lines + bottom
        NOVA_CHECK_TRUE(linesAligned(text));
        NOVA_CHECK_TRUE(text.find("Deploy") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("version 1.2.3") != std::string::npos);
        NOVA_CHECK_STR_EQ(text.substr(0, 3), "\xE2\x95\xAD");       // rounded top-left
        NOVA_CHECK_STR_EQ(lines[3].substr(0, 3), "\xE2\x95\xB0");   // rounded bottom-left
        NOVA_CHECK_EQ(box.lineCount(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(box.renderedWidth(), visibleWidth(lines[0]));
    }
    {
        Box box("", Box::Border::Double);
        box.addLine("hello");
        const std::string text = box.render();
        NOVA_CHECK_TRUE(text.find("hello") != std::string::npos);
        NOVA_CHECK_STR_EQ(text.substr(0, 3), "\xE2\x95\x94");       // double top-left
        NOVA_CHECK_TRUE(linesAligned(text));
    }
    {
        Box box("T", Box::Border::Ascii);
        box.setWidth(30);
        box.addLine("x");
        const std::string text = box.render();
        const std::vector<std::string> lines = splitLines(text);
        NOVA_CHECK_EQ(visibleWidth(lines[0]), static_cast<std::size_t>(30));
        NOVA_CHECK_TRUE(linesAligned(text));
    }

    // ---- Spinner ----
    {
        Spinner spinner("loading");
        spinner.setColor(false);
        NOVA_CHECK_EQ(spinner.frameCount(), static_cast<std::size_t>(4));
        NOVA_CHECK_STR_EQ(spinner.frame(), "|");
        NOVA_CHECK_STR_EQ(spinner.render(), "| loading");
        spinner.advance();
        NOVA_CHECK_STR_EQ(spinner.frame(), "/");
        spinner.advance();
        spinner.advance();
        NOVA_CHECK_STR_EQ(spinner.frame(), "\\");
        spinner.advance();
        NOVA_CHECK_STR_EQ(spinner.frame(), "|");            // wrap around
        NOVA_CHECK_STR_EQ(spinner.renderLine(), "\r| loading");

        spinner.setFrames(Spinner::Frames::Dots);
        NOVA_CHECK_EQ(spinner.frameCount(), static_cast<std::size_t>(3));
        spinner.setFrames(Spinner::Frames::Braille);
        NOVA_CHECK_EQ(spinner.frameCount(), static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(visibleWidth(spinner.frame()), static_cast<std::size_t>(1));
    }
}

// ------------------------------------------------------------
//  Progress
// ------------------------------------------------------------

void testProgressBar()
{
    using nova::Progress::Bar;

    {
        Bar bar(10, "items", 20);
        bar.setColor(false);
        bar.setShowRate(false);
        bar.setShowEta(false);
        NOVA_CHECK_EQ(bar.total(), static_cast<std::size_t>(10));
        NOVA_CHECK_FALSE(bar.indeterminate());
        NOVA_CHECK_EQ(bar.percent(), 0.0);

        bar.advance(5);
        NOVA_CHECK_EQ(bar.value(), static_cast<std::size_t>(5));
        NOVA_CHECK_NEAR(bar.percent(), 50.0, 0.001);

        const std::string line = bar.render();
        NOVA_CHECK_TRUE(line.find('[') == 0);
        NOVA_CHECK_TRUE(line.find(" 50%") != std::string::npos);
        NOVA_CHECK_TRUE(line.find("5/10") != std::string::npos);
        NOVA_CHECK_TRUE(line.find("items") != std::string::npos);
        // bar ke andar 20 slots: 10 bhar gaye
        const std::size_t open = line.find(']');
        NOVA_CHECK_EQ(open, static_cast<std::size_t>(21));    // '[' + 20 chars
        NOVA_CHECK_EQ(line.substr(1, 20).find('-'), static_cast<std::size_t>(10));

        bar.advance(100);                                     // clamp
        NOVA_CHECK_EQ(bar.value(), static_cast<std::size_t>(10));
        NOVA_CHECK_NEAR(bar.percent(), 100.0, 0.001);
        bar.set(2);
        NOVA_CHECK_EQ(bar.value(), static_cast<std::size_t>(2));

        bar.finish();
        NOVA_CHECK_TRUE(bar.finished());
        NOVA_CHECK_EQ(bar.value(), static_cast<std::size_t>(10));

        bar.reset(4);
        NOVA_CHECK_EQ(bar.value(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(bar.total(), static_cast<std::size_t>(4));
        NOVA_CHECK_FALSE(bar.finished());
    }
    {
        Bar bar;                                              // indeterminate (total = 0)
        bar.setColor(false);
        bar.setWidth(10);
        NOVA_CHECK_TRUE(bar.indeterminate());
        NOVA_CHECK_EQ(bar.percent(), 0.0);
        const std::string first = bar.render();
        bar.advance();
        const std::string second = bar.render();
        NOVA_CHECK_STR_NE(first, second);                     // segment aage badha
        NOVA_CHECK_TRUE(first.find('[') == 0);
        NOVA_CHECK_TRUE(bar.eta() < 0.0);
    }
    {
        Bar bar(4);
        bar.setStyle(Bar::Style::Ascii);
        bar.setShowPercent(false);
        bar.setShowCount(false);
        bar.setShowRate(false);
        bar.setShowEta(false);
        bar.setColor(false);
        bar.advance(2);
        const std::string expected = "[" + std::string(15, '=') + std::string(15, ' ') + "]";
        NOVA_CHECK_STR_EQ(bar.render(), expected);             // 30 width, 2/4 = 50%
        NOVA_CHECK_TRUE(bar.elapsedSeconds() >= 0.0);
    }
    {
        Bar bar(2);
        bar.setFill("*", ".");
        bar.setWidth(4);
        bar.setShowPercent(false);
        bar.setShowCount(false);
        bar.setShowRate(false);
        bar.setShowEta(false);
        bar.setColor(false);
        bar.advance(1);
        NOVA_CHECK_STR_EQ(bar.render(), "[**..]");
    }
}

void testTaskRunner()
{
    using nova::Progress::TaskRunner;
    using nova::Progress::TaskStatus;

    NOVA_CHECK_STR_EQ(std::string(nova::Progress::taskStatusName(TaskStatus::Done)), "done");
    NOVA_CHECK_STR_EQ(std::string(nova::Progress::taskStatusName(TaskStatus::Failed)), "failed");

    {
        TaskRunner runner(3);
        std::atomic<int> counter(0);
        std::vector<std::string> order;
        std::mutex orderMutex;

        for (int i = 0; i < 6; ++i) {
            const std::string name = "task-" + std::to_string(i);
            runner.add(name, [&counter]() {
                counter.fetch_add(1);
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            });
        }
        runner.onTaskDone([&order, &orderMutex](const nova::Progress::TaskResult& result) {
            std::lock_guard<std::mutex> lock(orderMutex);
            order.push_back(result.name);
        });

        NOVA_CHECK_EQ(runner.taskCount(), static_cast<std::size_t>(6));
        const std::vector<nova::Progress::TaskResult> results = runner.run();
        NOVA_CHECK_EQ(results.size(), static_cast<std::size_t>(6));
        NOVA_CHECK_EQ(counter.load(), 6);
        NOVA_CHECK_EQ(runner.doneCount(), static_cast<std::size_t>(6));
        NOVA_CHECK_EQ(runner.failedCount(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(order.size(), static_cast<std::size_t>(6));      // callback har task par

        for (std::size_t i = 0; i < results.size(); ++i) {
            NOVA_CHECK_EQ(results[i].status, TaskStatus::Done);
            NOVA_CHECK_STR_EQ(results[i].name, "task-" + std::to_string(i));   // order safe
            NOVA_CHECK_EQ(results[i].index, i);
            NOVA_CHECK_TRUE(results[i].error.empty());
            NOVA_CHECK_TRUE(results[i].seconds >= 0.0);
        }

        const std::string table = runner.summaryTable();
        NOVA_CHECK_TRUE(table.find("task-3") != std::string::npos);
        NOVA_CHECK_TRUE(table.find("done") != std::string::npos);
        NOVA_CHECK_TRUE(table.find("status") != std::string::npos);
    }
    {
        TaskRunner runner(2);                                 // ek fail, baaki pass
        runner.add("ok", []() {});
        runner.add("boom", []() { throw std::runtime_error("kuch toota"); });
        runner.add("ok2", []() {});
        const std::vector<nova::Progress::TaskResult> results = runner.run();
        NOVA_CHECK_EQ(results[0].status, TaskStatus::Done);
        NOVA_CHECK_EQ(results[1].status, TaskStatus::Failed);
        NOVA_CHECK_TRUE(results[1].error.find("kuch toota") != std::string::npos);
        NOVA_CHECK_EQ(results[2].status, TaskStatus::Done);
        NOVA_CHECK_EQ(runner.failedCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(runner.doneCount(), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(runner.result("boom").status, TaskStatus::Failed);
    }
    {
        TaskRunner runner(2);                                 // cancel -> kuch nahi chala
        std::atomic<int> ran(0);
        runner.add("a", [&ran]() { ran.fetch_add(1); });
        runner.add("b", [&ran]() { ran.fetch_add(1); });
        runner.cancel();
        NOVA_CHECK_TRUE(runner.cancelled());
        const std::vector<nova::Progress::TaskResult> results = runner.run();
        NOVA_CHECK_EQ(ran.load(), 0);
        NOVA_CHECK_EQ(results[0].status, TaskStatus::Pending);
    }
    {
        TaskRunner runner(2);                                 // async + wait
        std::atomic<int> ran(0);
        runner.add("x", [&ran]() { ran.fetch_add(1); });
        runner.add("y", [&ran]() { ran.fetch_add(1); });
        runner.runAsync();
        runner.wait();
        NOVA_CHECK_EQ(ran.load(), 2);
        NOVA_CHECK_EQ(runner.results().size(), static_cast<std::size_t>(2));
        NOVA_CHECK_FALSE(runner.running());
        runner.clear();
        NOVA_CHECK_EQ(runner.taskCount(), static_cast<std::size_t>(0));
    }
    {
        std::vector<nova::Progress::TaskItem> items;
        std::atomic<int> ran(0);
        items.push_back({"one", [&ran]() { ran.fetch_add(1); }});
        items.push_back({"two", [&ran]() { ran.fetch_add(1); }});
        const std::vector<nova::Progress::TaskResult> results = nova::Progress::runTasks(items, 2);
        NOVA_CHECK_EQ(results.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(ran.load(), 2);
        NOVA_CHECK_STR_EQ(results[0].name, "one");
    }
    {
        TaskRunner runner;                                    // khaali runner
        const std::vector<nova::Progress::TaskResult> results = runner.run();
        NOVA_CHECK_EQ(results.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_TRUE(runner.threadCount() >= 1);
    }
}

// ------------------------------------------------------------
//  SystemInfo
// ------------------------------------------------------------

void testSystemInfo()
{
    using namespace nova::SystemInfo;

    const OsInfo osInfo = os();
    NOVA_CHECK_TRUE(!osInfo.name.empty());
    NOVA_CHECK_STR_NE(osInfo.name, "Unknown");
    NOVA_CHECK_TRUE(!osInfo.arch.empty());
    NOVA_CHECK_TRUE(!arch().empty());
    NOVA_CHECK_TRUE(!osVersion().empty());
    NOVA_CHECK_TRUE(!hostname().empty());

    NOVA_CHECK_TRUE(cpuCount() >= 1);
    const CpuInfo cpuInfo = cpu();
    NOVA_CHECK_TRUE(cpuInfo.logicalCores >= 1);
    NOVA_CHECK_TRUE(cpuInfo.physicalCores >= 1);
    NOVA_CHECK_TRUE(cpuInfo.physicalCores <= cpuInfo.logicalCores);

    const MemoryInfo mem = memory();
    NOVA_CHECK_TRUE(mem.totalBytes > 0);
    NOVA_CHECK_TRUE(mem.availableBytes > 0);
    NOVA_CHECK_TRUE(mem.availableBytes <= mem.totalBytes);
    NOVA_CHECK_TRUE(uptimeSeconds() > 0.0);

    const DiskInfo root = disk();
    NOVA_CHECK_TRUE(root.ok);
    NOVA_CHECK_TRUE(root.totalBytes > 0);
    NOVA_CHECK_TRUE(root.availableBytes <= root.totalBytes);

    const DiskInfo bogus = disk("/nova/no/such/path/xyz");
    NOVA_CHECK_FALSE(bogus.ok);
    NOVA_CHECK_EQ(bogus.totalBytes, static_cast<std::uint64_t>(0));   // throw nahi, 0

    // ---- env helpers ----
    NOVA_CHECK_FALSE(hasEnv("NOVA_SYSTEMKIT_TEST_VAR"));
    NOVA_CHECK_STR_EQ(env("NOVA_SYSTEMKIT_TEST_VAR", "fallback"), "fallback");
    NOVA_CHECK_TRUE(setEnv("NOVA_SYSTEMKIT_TEST_VAR", "hello"));
    NOVA_CHECK_TRUE(hasEnv("NOVA_SYSTEMKIT_TEST_VAR"));
    NOVA_CHECK_STR_EQ(env("NOVA_SYSTEMKIT_TEST_VAR"), "hello");
    NOVA_CHECK_TRUE(environment().size() > 0);
    NOVA_CHECK_TRUE(unsetEnv("NOVA_SYSTEMKIT_TEST_VAR"));
    NOVA_CHECK_FALSE(hasEnv("NOVA_SYSTEMKIT_TEST_VAR"));
    NOVA_CHECK_FALSE(setEnv("", "x"));
    NOVA_CHECK_STR_EQ(env(""), "");

    // ---- formatting ----
    NOVA_CHECK_STR_EQ(humanBytes(0), "0 B");
    NOVA_CHECK_STR_EQ(humanBytes(512), "512 B");
    NOVA_CHECK_STR_EQ(humanBytes(1536), "1.5 KB");
    NOVA_CHECK_STR_EQ(humanBytes(1024ULL * 1024ULL * 1024ULL), "1.0 GB");
    NOVA_CHECK_STR_EQ(humanDuration(0), "0s");
    NOVA_CHECK_STR_EQ(humanDuration(3661), "1h 1m 1s");
    NOVA_CHECK_STR_EQ(humanDuration(90061), "1d 1h 1m 1s");

    const std::string text = summary();
    NOVA_CHECK_TRUE(text.find("OS") != std::string::npos);
    NOVA_CHECK_TRUE(text.find("Memory") != std::string::npos);
    NOVA_CHECK_TRUE(text.find("CPU") != std::string::npos);
}

// ------------------------------------------------------------
//  Process
// ------------------------------------------------------------

void testProcess()
{
    using namespace nova::Process;

    // ---- pure helpers ----
    NOVA_CHECK_STR_EQ(shellQuote("plain"), "plain");
    NOVA_CHECK_STR_EQ(shellQuote("a b"), "'a b'");
    NOVA_CHECK_STR_EQ(shellQuote(""), "''");
    NOVA_CHECK_STR_EQ(shellQuote("it's"), "'it'\\''s'");
    NOVA_CHECK_TRUE(joinCommand("echo", {"a b", "c"}).find("echo") == 0);

    NOVA_CHECK_TRUE(currentPid() > 0);
    NOVA_CHECK_TRUE(!cwd().empty());
    NOVA_CHECK_TRUE(nova::Process::chdir(cwd()));
    NOVA_CHECK_FALSE(nova::Process::chdir("/nova/no/such/dir"));
    NOVA_CHECK_FALSE(nova::Process::chdir(""));

    // ---- env helpers ----
    NOVA_CHECK_STR_EQ(env("NOVA_PROCESS_TEST_VAR", "none"), "none");
    NOVA_CHECK_TRUE(setEnv("NOVA_PROCESS_TEST_VAR", "42"));
    NOVA_CHECK_STR_EQ(env("NOVA_PROCESS_TEST_VAR"), "42");
    NOVA_CHECK_TRUE(unsetEnv("NOVA_PROCESS_TEST_VAR"));
    NOVA_CHECK_STR_EQ(env("NOVA_PROCESS_TEST_VAR", "none"), "none");

    // ---- which ----
    NOVA_CHECK_TRUE(which("nova-no-such-binary-xyz").empty());
    NOVA_CHECK_FALSE(exists("nova-no-such-binary-xyz"));
#if defined(_WIN32)
    NOVA_CHECK_TRUE(!which("cmd").empty());
#else
    NOVA_CHECK_TRUE(!which("sh").empty());
    NOVA_CHECK_TRUE(which("sh").find("sh") != std::string::npos);
    NOVA_CHECK_TRUE(exists("sh"));
#endif

    // ---- run: shell se echo (dono platform par chalta hai) ----
    {
        const Result r = runShell("echo hello-nova");
        NOVA_CHECK_EQ(r.exitCode, 0);
        NOVA_CHECK_TRUE(r.ok());
        NOVA_CHECK_FALSE(r.timedOut);
        NOVA_CHECK_TRUE(r.stdoutText.find("hello-nova") != std::string::npos);
        NOVA_CHECK_TRUE(r.stderrText.empty());
        NOVA_CHECK_TRUE(r.output().find("hello-nova") != std::string::npos);
    }

    // ---- run: seedhe args (POSIX par execvp, Windows par CreateProcess) ----
#if defined(_WIN32)
    {
        const Result r = run("cmd", {"/C", "echo direct-args"});
        NOVA_CHECK_EQ(r.exitCode, 0);
        NOVA_CHECK_TRUE(r.stdoutText.find("direct-args") != std::string::npos);
    }
#else
    {
        const Result r = run("echo", {"direct", "args"});
        NOVA_CHECK_EQ(r.exitCode, 0);
        NOVA_CHECK_STR_EQ(r.stdoutText, "direct args\n");
        NOVA_CHECK_TRUE(r.stderrText.empty());
    }
    {
        const Result r = run("echo", {"a b"});               // args quote nahi hote (shell nahi)
        NOVA_CHECK_STR_EQ(r.stdoutText, "a b\n");
    }
    {
        Options opt;
        opt.maxOutputBytes = 8;
        const Result r = run("echo", {"0123456789abcdef"}, opt);
        NOVA_CHECK_EQ(r.exitCode, 0);
        NOVA_CHECK_EQ(r.stdoutText.size(), static_cast<std::size_t>(8));   // truncate
    }
    {
        Options opt;
        opt.workingDir = "/tmp";
        const Result r = run("pwd", {}, opt);
        NOVA_CHECK_EQ(r.exitCode, 0);
        NOVA_CHECK_TRUE(r.stdoutText.find("/tmp") != std::string::npos);
    }
    {
        Options opt;
        opt.env["NOVA_RUN_TEST"] = "from-env";
        const Result r = run("sh", {"-c", "echo $NOVA_RUN_TEST"}, opt);
        NOVA_CHECK_EQ(r.exitCode, 0);
        NOVA_CHECK_TRUE(r.stdoutText.find("from-env") != std::string::npos);
    }
    {
        const Result r = run("sh", {"-c", "exit 7"});
        NOVA_CHECK_EQ(r.exitCode, 7);
        NOVA_CHECK_FALSE(r.ok());
    }
#endif

    // ---- run: stderr capture ----
    {
        const Result r = runShell("echo oops 1>&2");
        NOVA_CHECK_EQ(r.exitCode, 0);
        NOVA_CHECK_TRUE(r.stderrText.find("oops") != std::string::npos);
        NOVA_CHECK_TRUE(r.stdoutText.find("oops") == std::string::npos);
    }

    // ---- run: command nahi mila -> fail (throw nahi) ----
    {
        const Result r = run("nova-no-such-binary-xyz", {"x"});
        NOVA_CHECK_FALSE(r.ok());
        NOVA_CHECK_TRUE(r.exitCode != 0);
    }

    // ---- run: timeout ----
    {
        Options opt;
        opt.timeoutSeconds = 0.3;
        const Result r = run(
#if defined(_WIN32)
            "ping", {"-n", "6", "127.0.0.1"}, opt
#else
            "sleep", {"5"}, opt
#endif
        );
        NOVA_CHECK_TRUE(r.timedOut);
        NOVA_CHECK_FALSE(r.ok());
    }

    // ---- spawn / kill / wait ----
    {
        Child child = spawn(
#if defined(_WIN32)
            "cmd", {"/C", "ping -n 6 127.0.0.1 > NUL"}
#else
            "sleep", {"5"}
#endif
        );
        NOVA_CHECK_TRUE(child.valid());
        NOVA_CHECK_TRUE(child.pid() > 0);
        NOVA_CHECK_TRUE(child.running());
        NOVA_CHECK_TRUE(child.kill());
        const int code = child.wait();
        NOVA_CHECK_TRUE(code != 0);                    // SIGTERM (143) / TerminateProcess (1)
        NOVA_CHECK_FALSE(child.running());
        NOVA_CHECK_EQ(child.exitCode(), code);
        NOVA_CHECK_FALSE(child.valid() && child.running());
    }
    {
        Child child = spawn(
#if defined(_WIN32)
            "cmd", {"/C", "exit 3"}
#else
            "sh", {"-c", "exit 3"}
#endif
        );
        NOVA_CHECK_TRUE(child.valid());
        NOVA_CHECK_EQ(child.wait(), 3);
        NOVA_CHECK_EQ(child.exitCode(), 3);
    }
    {
        Child none;                                    // khaali handle
        NOVA_CHECK_FALSE(none.valid());
        NOVA_CHECK_EQ(none.pid(), 0L);
        NOVA_CHECK_FALSE(none.running());
        NOVA_CHECK_EQ(none.wait(), -1);
        NOVA_CHECK_FALSE(none.kill());
    }
}

// ------------------------------------------------------------
//  Signals
// ------------------------------------------------------------

void testSignals()
{
    using namespace nova::Signals;

    NOVA_CHECK_STR_EQ(signalName(SIGINT), "SIGINT");
    NOVA_CHECK_STR_EQ(signalName(SIGTERM), "SIGTERM");
    NOVA_CHECK_EQ(signalNumber("SIGTERM"), SIGTERM);
    NOVA_CHECK_EQ(signalNumber("int"), SIGINT);
    NOVA_CHECK_EQ(signalNumber("SIGNO_SUCH"), -1);
    NOVA_CHECK_STR_EQ(signalName(-42), "SIG?");

    reset();
    NOVA_CHECK_FALSE(stopRequested());
    NOVA_CHECK_EQ(lastSignal(), 0);
    NOVA_CHECK_FALSE(shutdownRun());

    // timeout ke saath wait -> kuch nahi aaya
    NOVA_CHECK_FALSE(waitForStopFlag(0.05));
    NOVA_CHECK_EQ(waitForStop(0.05), 0);

    std::atomic<int> handlerCalls(0);
    std::atomic<int> handlerSignal(0);
    std::atomic<int> shutdownCalls(0);
    std::atomic<int> shutdownOrder(0);

    NOVA_CHECK_TRUE(install([&handlerCalls, &handlerSignal](int signum) {
        handlerCalls.fetch_add(1);
        handlerSignal.store(signum);
    }));
    NOVA_CHECK_TRUE(installed());
    onShutdown([&shutdownCalls, &shutdownOrder]() {
        shutdownCalls.fetch_add(1);
        shutdownOrder.store(1);
    });
    onShutdown([&shutdownOrder]() { shutdownOrder.fetch_add(10); });
    NOVA_CHECK_EQ(shutdownCallbackCount(), static_cast<std::size_t>(2));

    // signal bhejo — handler sirf flag set karta hai
    NOVA_CHECK_TRUE(nova::Signals::raise(SIGINT));
    NOVA_CHECK_TRUE(stopRequested());
    NOVA_CHECK_EQ(lastSignal(), SIGINT);
    NOVA_CHECK_EQ(handlerCalls.load(), 0);            // callbacks abhi nahi chale

    // graceful shutdown: callbacks ek hi baar
    NOVA_CHECK_TRUE(runShutdown());
    NOVA_CHECK_EQ(handlerCalls.load(), 1);
    NOVA_CHECK_EQ(handlerSignal.load(), SIGINT);
    NOVA_CHECK_EQ(shutdownCalls.load(), 1);
    NOVA_CHECK_EQ(shutdownOrder.load(), 11);          // register order: 1 phir 10
    NOVA_CHECK_TRUE(shutdownRun());

    NOVA_CHECK_FALSE(runShutdown());                  // dobara nahi
    NOVA_CHECK_EQ(shutdownCalls.load(), 1);

    NOVA_CHECK_EQ(waitForStop(0.0), SIGINT);          // flag pehle se set hai

    uninstall();
    NOVA_CHECK_FALSE(installed());
    reset();
    NOVA_CHECK_FALSE(stopRequested());
    NOVA_CHECK_EQ(lastSignal(), 0);
    NOVA_CHECK_EQ(shutdownCallbackCount(), static_cast<std::size_t>(0));

    // requestStop se bhi flag set
    requestStop(0);
    NOVA_CHECK_TRUE(stopRequested());
    reset();
    NOVA_CHECK_FALSE(stopRequested());
}

// ------------------------------------------------------------
//  Telemetry
// ------------------------------------------------------------

void testTelemetry()
{
    using namespace nova::Telemetry;

    NOVA_CHECK_STR_EQ(std::string(metricTypeName(MetricType::Counter)), "counter");
    NOVA_CHECK_STR_EQ(std::string(metricTypeName(MetricType::Histogram)), "histogram");
    NOVA_CHECK_STR_EQ(sanitizeMetricName("my-metric.name"), "my_metric_name");
    NOVA_CHECK_STR_EQ(sanitizeMetricName("9lives"), "_9lives");
    NOVA_CHECK_STR_EQ(escapeLabelValue("a\"b\\c"), "a\\\"b\\\\c");
    NOVA_CHECK_STR_EQ(escapeLabelValue("line1\nline2"), "line1\\nline2");

    {
        Registry reg;
        NOVA_CHECK_EQ(reg.metricCount(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(reg.has("requests_total"));

        Counter& requests = reg.counter("requests_total", {{"method", "GET"}}, "total requests");
        requests.inc();
        requests.inc(4);
        requests.inc(-100);                            // counter kam nahi hota
        NOVA_CHECK_NEAR(requests.value(), 5.0, 1e-9);
        NOVA_CHECK_TRUE(&requests == &reg.counter("requests_total", {{"method", "GET"}}));  // wahi object

        Gauge& memory = reg.gauge("memory_bytes", {}, "memory usage");
        memory.set(100);
        memory.inc(50);
        memory.dec(30);
        NOVA_CHECK_NEAR(memory.value(), 120.0, 1e-9);
        memory.reset();
        NOVA_CHECK_NEAR(memory.value(), 0.0, 1e-9);

        Histogram& latency = reg.histogram("request_seconds", {}, "latency", {0.1, 0.5, 1.0});
        NOVA_CHECK_EQ(latency.count(), static_cast<std::uint64_t>(0));
        latency.observe(0.05);
        latency.observe(0.2);
        latency.observe(0.9);
        latency.observe(2.0);
        NOVA_CHECK_EQ(latency.count(), static_cast<std::uint64_t>(4));
        NOVA_CHECK_NEAR(latency.sum(), 3.15, 1e-9);
        NOVA_CHECK_NEAR(latency.mean(), 0.7875, 1e-9);
        const std::vector<std::uint64_t> buckets = latency.buckets();
        NOVA_CHECK_EQ(buckets.size(), static_cast<std::size_t>(4));       // 3 bounds + +Inf
        NOVA_CHECK_EQ(buckets[0], static_cast<std::uint64_t>(1));
        NOVA_CHECK_EQ(buckets[1], static_cast<std::uint64_t>(2));
        NOVA_CHECK_EQ(buckets[2], static_cast<std::uint64_t>(3));
        NOVA_CHECK_EQ(buckets[3], static_cast<std::uint64_t>(4));
        NOVA_CHECK_NEAR(latency.quantile(0.5), 0.5, 1e-9);
        NOVA_CHECK_NEAR(latency.quantile(0.0), 0.1, 1e-9);
        NOVA_CHECK_EQ(latency.bounds().size(), static_cast<std::size_t>(3));

        NOVA_CHECK_EQ(reg.metricCount(), static_cast<std::size_t>(3));
        NOVA_CHECK_TRUE(reg.has("request_seconds"));

        // ---- Prometheus text ----
        const std::string text = reg.render();
        NOVA_CHECK_TRUE(text.find("# TYPE requests_total counter") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("# HELP requests_total total requests") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("requests_total{method=\"GET\"} 5") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("# TYPE memory_bytes gauge") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("memory_bytes 0") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("# TYPE request_seconds histogram") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("request_seconds_bucket{le=\"0.1\"} 1") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("request_seconds_bucket{le=\"+Inf\"} 4") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("request_seconds_count 4") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("request_seconds_sum 3.15") != std::string::npos);

        // ---- JSON snapshot ----
        const nova::Json snap = reg.snapshot();
        NOVA_CHECK_TRUE(snap.isObject());
        NOVA_CHECK_EQ(snap["counters"].size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(snap["counters"][0]["name"].asString(), "requests_total");
        NOVA_CHECK_NEAR(snap["counters"][0]["value"].toDouble(), 5.0, 1e-9);
        NOVA_CHECK_STR_EQ(snap["counters"][0]["labels"]["method"].asString(), "GET");
        NOVA_CHECK_EQ(snap["histograms"][0]["count"].toULongLong(), static_cast<unsigned long long>(4));
        NOVA_CHECK_EQ(snap["histograms"][0]["buckets"].size(), static_cast<std::size_t>(3));
        NOVA_CHECK_TRUE(reg.snapshotText().find("requests_total") != std::string::npos);

        reg.setPrefix("nova_");
        NOVA_CHECK_STR_EQ(reg.prefix(), "nova_");
        NOVA_CHECK_TRUE(reg.render().find("nova_requests_total{method=\"GET\"} 5") != std::string::npos);
        NOVA_CHECK_TRUE(reg.render().find("# TYPE nova_memory_bytes gauge") != std::string::npos);

        reg.clear();
        NOVA_CHECK_EQ(reg.metricCount(), static_cast<std::size_t>(0));
        NOVA_CHECK_STR_EQ(reg.render(), "");
    }
    {
        Histogram histogram;                           // default bounds (latency seconds)
        NOVA_CHECK_TRUE(Histogram::defaultBounds().size() >= 5);
        NOVA_CHECK_TRUE(histogram.bounds().size() == Histogram::defaultBounds().size());
        histogram.observe(0.03);
        histogram.observe(100.0);
        NOVA_CHECK_EQ(histogram.count(), static_cast<std::uint64_t>(2));
        const std::vector<std::uint64_t> buckets = histogram.buckets();
        NOVA_CHECK_EQ(buckets[buckets.size() - 1], static_cast<std::uint64_t>(2));
        NOVA_CHECK_TRUE(histogram.quantile(0.5) > 0.0);
        NOVA_CHECK_TRUE(Histogram::linearBounds(1.0, 1.0, 3).size() == 3);
        NOVA_CHECK_TRUE(Histogram(std::vector<double>{}).bounds().empty());
    }
    {
        Registry reg;
        Histogram& h = reg.histogram("timed_seconds", {}, "timed", {0.001, 1.0});
        {
            ScopedTimer timer(h);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        NOVA_CHECK_EQ(h.count(), static_cast<std::uint64_t>(1));
        NOVA_CHECK_TRUE(h.sum() >= 0.0);
    }
    {
        Registry reg;                                  // thread safety
        Counter& counter = reg.counter("hits");
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&counter]() {
                for (int i = 0; i < 1000; ++i) {
                    counter.inc();
                }
            });
        }
        for (auto& thread : threads) {
            thread.join();
        }
        NOVA_CHECK_NEAR(counter.value(), 4000.0, 1e-9);
    }
    {
        reset();                                       // global registry shortcuts
        NOVA_CHECK_EQ(Registry::global().metricCount(), static_cast<std::size_t>(0));
        counter("global_requests_total", {{"code", "200"}}).inc(3);
        gauge("global_up").set(1);
        histogram("global_latency", {}, "", {0.1, 1.0}).observe(0.05);
        NOVA_CHECK_EQ(Registry::global().metricCount(), static_cast<std::size_t>(3));
        const std::string text = render();
        NOVA_CHECK_TRUE(text.find("global_requests_total{code=\"200\"} 3") != std::string::npos);
        NOVA_CHECK_TRUE(text.find("global_up 1") != std::string::npos);
        NOVA_CHECK_TRUE(snapshot()["counters"].size() == 1);
        reset();
        NOVA_CHECK_EQ(Registry::global().metricCount(), static_cast<std::size_t>(0));
    }
}

// ------------------------------------------------------------
//  Tracing
// ------------------------------------------------------------

void testTracing()
{
    using namespace nova::Tracing;

    // ---- ids ----
    const std::string traceId = newTraceId();
    NOVA_CHECK_EQ(traceId.size(), static_cast<std::size_t>(32));
    NOVA_CHECK_STR_NE(traceId, newTraceId());
    NOVA_CHECK_EQ(newSpanId().size(), static_cast<std::size_t>(16));
    const std::string requestId = newRequestId();
    NOVA_CHECK_TRUE(requestId.find("req-") == 0);
    NOVA_CHECK_EQ(requestId.size(), static_cast<std::size_t>(20));
    NOVA_CHECK_EQ(randomHex(4).size(), static_cast<std::size_t>(8));

    // ---- Span ----
    {
        Span span("db.query", "trace-1", "span-1", "");
        NOVA_CHECK_STR_EQ(span.name(), "db.query");
        NOVA_CHECK_STR_EQ(span.traceId(), "trace-1");
        NOVA_CHECK_STR_EQ(span.spanId(), "span-1");
        NOVA_CHECK_TRUE(span.isRoot());
        NOVA_CHECK_FALSE(span.ended());
        NOVA_CHECK_TRUE(span.ok());

        span.setAttribute("db.system", "sqlite")
            .setAttribute("rows", 12)
            .setAttribute("ms", 1.5)
            .setAttribute("cached", true)
            .setAttribute("table", "users");
        NOVA_CHECK_EQ(span.attributeCount(), static_cast<std::size_t>(5));
        NOVA_CHECK_STR_EQ(span.attribute("db.system"), "sqlite");
        NOVA_CHECK_STR_EQ(span.attribute("rows"), "12");
        NOVA_CHECK_STR_EQ(span.attribute("cached"), "true");
        NOVA_CHECK_STR_EQ(span.attribute("missing", "def"), "def");

        span.addEvent("start").addEvent("row-read");
        NOVA_CHECK_EQ(span.eventCount(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(span.events()[1], "row-read");

        span.setStatus(false, "timeout");
        NOVA_CHECK_FALSE(span.ok());
        NOVA_CHECK_STR_EQ(span.statusMessage(), "timeout");
        span.setStatus(true);
        NOVA_CHECK_TRUE(span.ok());

        NOVA_CHECK_TRUE(span.durationMs() >= 0.0);
        NOVA_CHECK_TRUE(span.startEpochMs() > 0);
        span.end();
        NOVA_CHECK_TRUE(span.ended());
        const double first = span.durationMs();
        span.end();                                   // dobara asar nahi
        NOVA_CHECK_NEAR(span.durationMs(), first, 1e-9);
        NOVA_CHECK_TRUE(span.endEpochMs() >= span.startEpochMs());

        const nova::Json json = span.toJson();
        NOVA_CHECK_STR_EQ(json["name"].asString(), "db.query");
        NOVA_CHECK_STR_EQ(json["traceId"].asString(), "trace-1");
        NOVA_CHECK_STR_EQ(json["parentId"].asString(), "");
        NOVA_CHECK_EQ(json["attributes"]["rows"].asString(), "12");
        NOVA_CHECK_EQ(json["events"].size(), static_cast<std::size_t>(2));
        NOVA_CHECK_TRUE(json["ok"].toBool());
        NOVA_CHECK_TRUE(span.toJsonString().find("db.query") != std::string::npos);
    }

    // ---- Tracer: parent/child, collection, JSON export ----
    {
        Tracer tracer(16);
        NOVA_CHECK_TRUE(tracer.enabled());
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(0));

        std::shared_ptr<Span> root = tracer.startSpan("GET /users");
        NOVA_CHECK_TRUE(root->isRoot());
        std::shared_ptr<Span> child = tracer.startSpan("db.query", root);
        NOVA_CHECK_STR_EQ(child->traceId(), root->traceId());      // same trace
        NOVA_CHECK_STR_EQ(child->parentId(), root->spanId());
        NOVA_CHECK_FALSE(child->isRoot());
        NOVA_CHECK_STR_NE(child->spanId(), root->spanId());
        NOVA_CHECK_EQ(tracer.startCount(), static_cast<std::size_t>(2));

        tracer.record(root);
        tracer.record(child);
        NOVA_CHECK_TRUE(root->ended());
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(2));

        const nova::Json exported = tracer.exportJson();
        NOVA_CHECK_TRUE(exported.isArray());
        NOVA_CHECK_EQ(exported.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(exported[0]["name"].asString(), "GET /users");
        NOVA_CHECK_STR_EQ(exported[1]["parentId"].asString(), root->spanId());
        NOVA_CHECK_TRUE(tracer.exportJsonString().find("GET /users") != std::string::npos);

        tracer.clear();
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(tracer.startCount(), static_cast<std::size_t>(0));
    }
    {
        Tracer tracer(2);                              // maxFinished se purane girte hain
        for (int i = 0; i < 5; ++i) {
            tracer.record(tracer.startSpan("span-" + std::to_string(i)));
        }
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(tracer.finished()[0]->name(), "span-3");
        NOVA_CHECK_STR_EQ(tracer.finished()[1]->name(), "span-4");
        NOVA_CHECK_EQ(tracer.maxFinished(), static_cast<std::size_t>(2));
    }
    {
        Tracer tracer;                                 // enabled=false -> record nahi
        tracer.setEnabled(false);
        NOVA_CHECK_FALSE(tracer.enabled());
        tracer.record(tracer.startSpan("ignored"));
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(0));
        tracer.setEnabled(true);
        NOVA_CHECK_TRUE(tracer.logHook() == false);    // default off
        tracer.setLogHook(true);
        NOVA_CHECK_TRUE(tracer.logHook());
        tracer.setLogHook(false);
    }

    // ---- SpanScope: current span (thread-local) ----
    {
        Tracer tracer;
        NOVA_CHECK_TRUE(currentSpan() == nullptr);
        {
            SpanScope outer("outer", &tracer);
            NOVA_CHECK_TRUE(currentSpan() == outer.get());
            NOVA_CHECK_STR_EQ(currentSpan()->name(), "outer");
            NOVA_CHECK_TRUE(outer.span().isRoot());
            {
                SpanScope inner("inner", &tracer);
                NOVA_CHECK_STR_EQ(currentSpan()->name(), "inner");
                NOVA_CHECK_STR_EQ(inner.span().parentId(), outer.span().spanId());
                NOVA_CHECK_STR_EQ(inner.span().traceId(), outer.span().traceId());
                NOVA_CHECK_EQ(tracer.startCount(), static_cast<std::size_t>(2));
            }
            NOVA_CHECK_TRUE(currentSpan() == outer.get());       // parent wapas current
            NOVA_CHECK_TRUE(tracer.finished()[0]->ended());       // inner end ho gaya
        }
        NOVA_CHECK_TRUE(currentSpan() == nullptr);
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(tracer.finished()[0]->name(), "inner");
        NOVA_CHECK_STR_EQ(tracer.finished()[1]->name(), "outer");
        NOVA_CHECK_TRUE(tracer.finished()[1]->ended());

        // startChild current span ka child banata hai
        SpanScope scope("root", &tracer);
        std::shared_ptr<Span> child = tracer.startChild("leaf");
        NOVA_CHECK_STR_EQ(child->parentId(), scope.span().spanId());
    }

    // ---- trace(name, fn) ----
    {
        Tracer tracer;

        std::string insideName;
        {
            SpanScope scope("scope-manual", &tracer);
            insideName = trace("auto-span", []() {
                return currentSpan() ? currentSpan()->name() : std::string("none");
            });
            NOVA_CHECK_STR_EQ(currentSpan()->name(), "scope-manual");   // trace ke baad wapas
        }
        NOVA_CHECK_STR_EQ(insideName, "auto-span");
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(1));

        bool ran = false;
        trace("void-span", [&ran]() { ran = true; });
        NOVA_CHECK_TRUE(ran);

        // global tracer me span chala gaya
        Tracer::global().clear();
        const std::string inner = trace("global-span", []() {
            return currentSpan() ? currentSpan()->name() : std::string("none");
        });
        NOVA_CHECK_STR_EQ(inner, "global-span");
        NOVA_CHECK_TRUE(Tracer::global().finishedCount() >= 1);
        NOVA_CHECK_STR_EQ(Tracer::global().finished()[0]->name(), "global-span");
        Tracer::global().clear();
        NOVA_CHECK_TRUE(currentSpan() == nullptr);
    }

    // ---- exception: span error status ke saath band hota hai ----
    {
        Tracer tracer;
        bool threw = false;
        try {
            SpanScope scope("boom", &tracer);
            throw std::runtime_error("fail");
        } catch (const std::exception&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_FALSE(tracer.finished()[0]->ok());
        NOVA_CHECK_STR_EQ(tracer.finished()[0]->statusMessage(), "exception");
        NOVA_CHECK_TRUE(currentSpan() == nullptr);
    }

    // ---- threads: har thread ka apna current span ----
    {
        Tracer tracer;
        std::atomic<int> correct(0);
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&tracer, &correct, t]() {
                SpanScope scope("worker-" + std::to_string(t), &tracer);
                if (currentSpan() && currentSpan()->name() == "worker-" + std::to_string(t)) {
                    correct.fetch_add(1);
                }
            });
        }
        for (auto& thread : threads) {
            thread.join();
        }
        NOVA_CHECK_EQ(correct.load(), 4);
        NOVA_CHECK_EQ(tracer.finishedCount(), static_cast<std::size_t>(4));
    }
}

// ------------------------------------------------------------
//  main
// ------------------------------------------------------------

NOVA_TEST_MAIN("nova Section K3 SystemKit")
{
    testTerminal();
    testProgressBar();
    testTaskRunner();
    testSystemInfo();
    testProcess();
    testSignals();
    testTelemetry();
    testTracing();
}
NOVA_TEST_END();
