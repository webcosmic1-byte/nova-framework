#pragma once

// ============================================================
//  <nova/Progress.hpp> — progress bar + parallel task runner
//
//  sab kuch nova::Progress namespace me:
//
//      #include <nova/Progress.hpp>
//
//      nova::Progress::Bar bar(100, "download");
//      for (int i = 0; i < 100; ++i) { bar.advance(); bar.draw(); }
//      bar.done("done");
//
//      nova::Progress::TaskRunner runner(4);
//      runner.add("compile", []{ ... });
//      runner.add("test",    []{ ... });
//      auto results = runner.run();                 // parallel, order same
//      std::cout << runner.summaryTable() << "\n";
//
//  Bar ka render() ek pure string deta hai (koi terminal I/O nahi) —
//  isliye test me deterministic check ho jaata hai. draw() hi stdout par likhta hai.
//
//  NOTE: nova::Log.hpp me bhi ek `nova::ProgressBar` hai (chhota, Log ke saath).
//  Ye wala `nova::Progress::Bar` hai — alag class, zyada options.
// ============================================================

#include <atomic>
#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace nova {
namespace Progress {

// ------------------------------------------------------------
//  Bar — determinate / indeterminate progress bar
// ------------------------------------------------------------

class Bar {
public:
    enum class Style { Block, Ascii, Hash };

private:
    std::size_t total_ = 0;            // 0 = indeterminate
    std::size_t value_ = 0;
    std::size_t width_ = 30;
    std::string label_;
    std::string fillText_;
    std::string emptyText_;
    bool showPercent_ = true;
    bool showCount_ = true;
    bool showRate_ = true;
    bool showEta_ = true;
    bool color_ = true;
    bool finished_ = false;
    std::size_t tick_ = 0;             // indeterminate ke liye
    std::chrono::steady_clock::time_point start_;

public:
    explicit Bar(std::size_t total = 0, std::string label = "", std::size_t width = 30);

    // ---- setters ----
    void setTotal(std::size_t total);
    void set(std::size_t value);
    void advance(std::size_t by = 1);
    void reset(std::size_t total);            // naya run, timer bhi reset
    void setLabel(const std::string& label);
    void setWidth(std::size_t width);
    void setStyle(Style style);
    void setFill(const std::string& filled, const std::string& empty);
    void setShowPercent(bool on);
    void setShowCount(bool on);
    void setShowRate(bool on);
    void setShowEta(bool on);
    void setColor(bool on);

    // ---- state ----
    std::size_t value() const { return value_; }
    std::size_t total() const { return total_; }
    std::size_t width() const { return width_; }
    bool finished() const { return finished_; }
    bool indeterminate() const { return total_ == 0; }
    double percent() const;                   // 0..100 (indeterminate -> 0)
    double elapsedSeconds() const;
    double rate() const;                      // items per second (0 = unknown)
    double eta() const;                       // seconds bache, -1 = unknown

    // ---- output ----
    std::string render() const;               // ek line, bina "\r"
    void draw() const;                        // "\r" + render(), stdout
    void finish();                            // 100% par le jao, band
    void done(const std::string& finalMessage = "");   // finish + newline (+ message)
    void clear();                             // line mita do
};

// ------------------------------------------------------------
//  TaskRunner — N named tasks, thread pool, per-task status
// ------------------------------------------------------------

enum class TaskStatus { Pending, Running, Done, Failed, Cancelled };

const char* taskStatusName(TaskStatus status);     // "pending" / "running" / "done" / "failed" / "cancelled"

struct TaskResult {
    std::string name;
    TaskStatus status = TaskStatus::Pending;
    std::string error;          // Failed hua to what() ka message
    double seconds = 0.0;
    std::size_t index = 0;      // add() ka order
};

class TaskRunner {
public:
    using TaskFn = std::function<void()>;
    using DoneCallback = std::function<void(const TaskResult&)>;

private:
    struct Task {
        std::string name;
        TaskFn fn;
    };

    std::vector<Task> tasks_;
    std::vector<TaskResult> results_;
    mutable std::mutex mutex_;
    std::size_t threads_ = 0;                       // 0 = hardware_concurrency
    DoneCallback onDone_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    std::atomic<std::size_t> next_{0};
    std::atomic<std::size_t> doneCount_{0};
    std::atomic<std::size_t> failedCount_{0};
    std::vector<std::thread> workers_;
    bool started_ = false;

    void workerLoop();

public:
    explicit TaskRunner(std::size_t threads = 0);

    TaskRunner& add(const std::string& name, TaskFn fn);
    TaskRunner& setThreads(std::size_t threads);
    TaskRunner& onTaskDone(DoneCallback cb);
    TaskRunner& setCancelFlag(std::shared_ptr<std::atomic<bool>> flag);

    std::size_t taskCount() const { return tasks_.size(); }
    std::size_t threadCount() const;
    std::size_t doneCount() const { return doneCount_.load(); }
    std::size_t failedCount() const { return failedCount_.load(); }

    // Saare tasks chalao (block karta hai), results order me wapas.
    std::vector<TaskResult> run();

    // Background me chalao, phir wait().
    void runAsync();
    void wait();
    bool running() const;

    void cancel();                    // pending tasks skip ho jaate hain
    bool cancelled() const;

    // Ab tak ke results (run() ke baad poore).
    std::vector<TaskResult> results() const;
    TaskResult result(const std::string& name) const;

    // Human-readable summary table (nova::Terminal::Table se bana).
    std::string summaryTable() const;

    void clear();                     // tasks + results saaf
};

// Chhota helper: items ko parallel chalao aur results lo.
struct TaskItem {
    std::string name;
    TaskRunner::TaskFn fn;
};

std::vector<TaskResult> runTasks(const std::vector<TaskItem>& items, std::size_t threads = 0,
                                 TaskRunner::DoneCallback onDone = nullptr);

} // namespace Progress
} // namespace nova
