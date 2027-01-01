#include <nova/Progress.hpp>

#include <nova/Terminal.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>

namespace nova {
namespace Progress {

namespace {

std::string fmtSeconds(double seconds)
{
    if (seconds < 0 || !(seconds == seconds)) {
        return "--";
    }
    if (seconds < 1.0) {
        return std::to_string(static_cast<int>(seconds * 1000.0 + 0.5)) + "ms";
    }
    if (seconds < 60.0) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%.1fs", seconds);
        return std::string(buffer);
    }
    const int total = static_cast<int>(seconds + 0.5);
    const int minutes = total / 60;
    const int rest = total % 60;
    if (minutes < 60) {
        return std::to_string(minutes) + "m" + std::to_string(rest) + "s";
    }
    return std::to_string(minutes / 60) + "h" + std::to_string(minutes % 60) + "m";
}

} // namespace

// ------------------------------------------------------------
//  Bar
// ------------------------------------------------------------

Bar::Bar(std::size_t total, std::string label, std::size_t width)
    : total_(total), label_(std::move(label)), start_(std::chrono::steady_clock::now())
{
    setWidth(width);
    setStyle(Style::Hash);
}

void Bar::setTotal(std::size_t total)
{
    total_ = total;
    if (total_ > 0 && value_ > total_) {
        value_ = total_;
    }
}

void Bar::set(std::size_t value)
{
    value_ = value;
    if (total_ > 0 && value_ > total_) {
        value_ = total_;
    }
    if (total_ == 0) {
        ++tick_;
    }
}

void Bar::advance(std::size_t by)
{
    if (total_ == 0) {
        ++tick_;
        return;
    }
    value_ += by;
    if (value_ > total_) {
        value_ = total_;
    }
}

void Bar::reset(std::size_t total)
{
    total_ = total;
    value_ = 0;
    tick_ = 0;
    finished_ = false;
    start_ = std::chrono::steady_clock::now();
}

void Bar::setLabel(const std::string& label)
{
    label_ = label;
}

void Bar::setWidth(std::size_t width)
{
    width_ = width < 1 ? 1 : width;
    if (width_ > 400) {
        width_ = 400;
    }
}

void Bar::setStyle(Style style)
{
    switch (style) {
        case Style::Block:
            fillText_ = "\xE2\x96\x88";   // full block
            emptyText_ = "\xE2\x96\x91";  // light shade
            break;
        case Style::Ascii:
            fillText_ = "=";
            emptyText_ = " ";
            break;
        case Style::Hash:
        default:
            fillText_ = "#";
            emptyText_ = "-";
            break;
    }
}

void Bar::setFill(const std::string& filled, const std::string& empty)
{
    fillText_ = filled.empty() ? std::string("#") : filled;
    emptyText_ = empty.empty() ? std::string("-") : empty;
}

void Bar::setShowPercent(bool on) { showPercent_ = on; }
void Bar::setShowCount(bool on) { showCount_ = on; }
void Bar::setShowRate(bool on) { showRate_ = on; }
void Bar::setShowEta(bool on) { showEta_ = on; }
void Bar::setColor(bool on) { color_ = on; }

double Bar::percent() const
{
    if (total_ == 0) {
        return 0.0;
    }
    return (static_cast<double>(value_) / static_cast<double>(total_)) * 100.0;
}

double Bar::elapsedSeconds() const
{
    const std::chrono::duration<double> d = std::chrono::steady_clock::now() - start_;
    return d.count();
}

double Bar::rate() const
{
    const double elapsed = elapsedSeconds();
    if (total_ == 0 || elapsed <= 0.0) {
        return 0.0;
    }
    return static_cast<double>(value_) / elapsed;
}

double Bar::eta() const
{
    if (total_ == 0) {
        return -1.0;
    }
    const double r = rate();
    if (r <= 0.0) {
        return -1.0;
    }
    if (value_ >= total_) {
        return 0.0;
    }
    return static_cast<double>(total_ - value_) / r;
}

std::string Bar::render() const
{
    const std::string fill = fillText_.empty() ? std::string("#") : fillText_;
    const std::string empty = emptyText_.empty() ? std::string("-") : emptyText_;

    std::string bar = "[";
    if (total_ == 0) {
        // indeterminate: ek chhota block jo aage badhta hai
        const std::size_t seg = std::max<std::size_t>(1, width_ / 5);
        const std::size_t span = width_ > seg ? width_ - seg : 0;
        const std::size_t pos = span > 0 ? (tick_ % (span + 1)) : 0;
        for (std::size_t i = 0; i < width_; ++i) {
            const bool inSegment = i >= pos && i < pos + seg;
            bar += inSegment ? fill : empty;
        }
    } else {
        const std::size_t filled = static_cast<std::size_t>((percent() / 100.0) * static_cast<double>(width_) + 0.5);
        const std::size_t clamped = std::min(filled, width_);
        for (std::size_t i = 0; i < width_; ++i) {
            bar += i < clamped ? fill : empty;
        }
    }
    bar += "]";

    std::string line = bar;
    if (showPercent_) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%3.0f%%", total_ == 0 ? 0.0 : percent());
        line += " ";
        line += buffer;
    }
    if (showCount_ && total_ > 0) {
        line += " " + std::to_string(value_) + "/" + std::to_string(total_);
    }
    if (showRate_ && total_ > 0) {
        const double r = rate();
        if (r > 0.0) {
            char buffer[48];
            std::snprintf(buffer, sizeof buffer, " %.1f/s", r);
            line += buffer;
        }
    }
    if (showEta_ && total_ > 0) {
        const double e = eta();
        line += " ETA " + fmtSeconds(e);
    }
    if (!label_.empty()) {
        line += " " + label_;
    }
    if (color_ && Terminal::supportsColor()) {
        line = Terminal::cyan(line);
    }
    return line;
}

void Bar::draw() const
{
    std::cout << "\r" << Terminal::clearToEndOfLine() << render();
    std::cout.flush();
}

void Bar::finish()
{
    finished_ = true;
    if (total_ > 0) {
        value_ = total_;
    }
}

void Bar::done(const std::string& finalMessage)
{
    finish();
    std::cout << "\r" << Terminal::clearToEndOfLine();
    if (!finalMessage.empty()) {
        std::cout << finalMessage;
    } else {
        std::cout << render();
    }
    std::cout << "\n";
    std::cout.flush();
}

void Bar::clear()
{
    std::cout << "\r" << Terminal::clearToEndOfLine();
    std::cout.flush();
}

// ------------------------------------------------------------
//  TaskRunner
// ------------------------------------------------------------

const char* taskStatusName(TaskStatus status)
{
    switch (status) {
        case TaskStatus::Pending:   return "pending";
        case TaskStatus::Running:   return "running";
        case TaskStatus::Done:      return "done";
        case TaskStatus::Failed:    return "failed";
        case TaskStatus::Cancelled: return "cancelled";
    }
    return "unknown";
}

TaskRunner::TaskRunner(std::size_t threads)
    : threads_(threads), cancel_(std::make_shared<std::atomic<bool>>(false))
{
}

TaskRunner& TaskRunner::add(const std::string& name, TaskFn fn)
{
    std::lock_guard<std::mutex> lock(mutex_);
    Task task;
    task.name = name;
    task.fn = std::move(fn);
    tasks_.push_back(std::move(task));
    TaskResult result;
    result.name = name;
    result.index = results_.size();
    results_.push_back(std::move(result));
    return *this;
}

TaskRunner& TaskRunner::setThreads(std::size_t threads)
{
    threads_ = threads;
    return *this;
}

TaskRunner& TaskRunner::onTaskDone(DoneCallback cb)
{
    onDone_ = std::move(cb);
    return *this;
}

TaskRunner& TaskRunner::setCancelFlag(std::shared_ptr<std::atomic<bool>> flag)
{
    cancel_ = flag ? flag : std::make_shared<std::atomic<bool>>(false);
    return *this;
}

std::size_t TaskRunner::threadCount() const
{
    if (threads_ > 0) {
        return threads_;
    }
    unsigned int hw = std::thread::hardware_concurrency();
    if (hw == 0) {
        hw = 2;
    }
    return static_cast<std::size_t>(hw);
}

void TaskRunner::workerLoop()
{
    for (;;) {
        if (cancelled()) {
            return;
        }
        const std::size_t index = next_.fetch_add(1);
        if (index >= tasks_.size()) {
            return;
        }

        if (cancelled()) {
            std::lock_guard<std::mutex> lock(mutex_);
            results_[index].status = TaskStatus::Cancelled;
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            results_[index].status = TaskStatus::Running;
        }

        const std::chrono::steady_clock::time_point begin = std::chrono::steady_clock::now();
        std::string error;
        bool failed = false;
        try {
            tasks_[index].fn();
        } catch (const std::exception& e) {
            failed = true;
            error = e.what();
        } catch (...) {
            failed = true;
            error = "unknown exception";
        }
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - begin;

        TaskResult finished;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            results_[index].status = failed ? TaskStatus::Failed : TaskStatus::Done;
            results_[index].error = error;
            results_[index].seconds = took.count();
            finished = results_[index];
        }
        if (failed) {
            failedCount_.fetch_add(1);
        }
        doneCount_.fetch_add(1);

        if (onDone_) {
            onDone_(finished);
        }
    }
}

std::vector<TaskResult> TaskRunner::run()
{
    if (tasks_.empty()) {
        return results();
    }
    next_.store(0);
    doneCount_.store(0);
    failedCount_.store(0);
    for (auto& result : results_) {
        result.status = TaskStatus::Pending;
        result.error.clear();
        result.seconds = 0.0;
    }

    const std::size_t workerCount = std::min(threadCount(), tasks_.size());
    workers_.clear();
    workers_.reserve(workerCount);
    for (std::size_t i = 0; i < workerCount; ++i) {
        workers_.emplace_back([this]() { this->workerLoop(); });
    }
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    workers_.clear();
    started_ = false;
    return results();
}

void TaskRunner::runAsync()
{
    if (started_) {
        return;
    }
    if (tasks_.empty()) {
        return;
    }
    next_.store(0);
    doneCount_.store(0);
    failedCount_.store(0);
    for (auto& result : results_) {
        result.status = TaskStatus::Pending;
        result.error.clear();
        result.seconds = 0.0;
    }
    const std::size_t workerCount = std::min(threadCount(), tasks_.size());
    workers_.clear();
    workers_.reserve(workerCount);
    started_ = true;
    for (std::size_t i = 0; i < workerCount; ++i) {
        workers_.emplace_back([this]() { this->workerLoop(); });
    }
}

void TaskRunner::wait()
{
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    workers_.clear();
    started_ = false;
}

bool TaskRunner::running() const
{
    return started_;
}

void TaskRunner::cancel()
{
    if (cancel_) {
        cancel_->store(true);
    }
}

bool TaskRunner::cancelled() const
{
    return cancel_ && cancel_->load();
}

std::vector<TaskResult> TaskRunner::results() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return results_;
}

TaskResult TaskRunner::result(const std::string& name) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& r : results_) {
        if (r.name == name) {
            return r;
        }
    }
    return TaskResult{};
}

std::string TaskRunner::summaryTable() const
{
    std::vector<TaskResult> all;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        all = results_;
    }

    Terminal::Table table;
    table.setBorder(Terminal::Table::Border::Ascii);
    table.setHeader({"#", "task", "status", "time", "error"});
    table.setAlign(0, Terminal::Table::Align::Right);
    table.setAlign(3, Terminal::Table::Align::Right);

    for (const auto& r : all) {
        char time[32];
        std::snprintf(time, sizeof time, "%.0fms", r.seconds * 1000.0);
        table.addRow({std::to_string(r.index + 1), r.name, taskStatusName(r.status), time, r.error});
    }
    return table.render();
}

void TaskRunner::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    tasks_.clear();
    results_.clear();
    next_.store(0);
    doneCount_.store(0);
    failedCount_.store(0);
}

std::vector<TaskResult> runTasks(const std::vector<TaskItem>& items, std::size_t threads,
                                 TaskRunner::DoneCallback onDone)
{
    TaskRunner runner(threads);
    if (onDone) {
        runner.onTaskDone(std::move(onDone));
    }
    for (const auto& item : items) {
        runner.add(item.name, item.fn);
    }
    return runner.run();
}

} // namespace Progress
} // namespace nova
