// ============================================================
//  src/Ffmpeg/Job.cpp — background me ffmpeg (progress + cancel)
// ============================================================

#include <nova/Ffmpeg/Job.hpp>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

namespace nova {
namespace Ffmpeg {

struct Job::State {
    mutable std::mutex mutex;
    std::condition_variable cv;
    std::thread worker;

    bool running = false;
    bool done = false;
    bool cancelled = false;

    Progress progress;
    int exitCode = -1;
    std::string error;
    std::string stderrText;
    std::function<void(const Progress&)> onProgress;
};

namespace {

const std::string& emptyString()
{
    static const std::string empty;
    return empty;
}

} // namespace

Job::Job() = default;

Job::Job(Job&& other) noexcept : state_(std::move(other.state_)) {}

Job& Job::operator=(Job&& other) noexcept
{
    if (this != &other) {
        joinWorker();                    // pehle purana worker band karo
        state_ = std::move(other.state_);
    }
    return *this;
}

Job::~Job()
{
    joinWorker();
}

void Job::joinWorker()
{
    if (state_ && state_->worker.joinable()) {
        state_->worker.join();
    }
}

Job Job::start(Command cmd, std::function<void(const Progress&)> onProgress)
{
    Job job;
    job.state_.reset(new State());
    State* st = job.state_.get();

    st->onProgress = std::move(onProgress);
    st->running = true;

    // State* zinda rehta hai kyunki Job apne destructor me thread ko join karta hai.
    st->worker = std::thread([st, cmd]() mutable {
        ProcessResult result;
        std::string error;
        int exitCode = -1;

        try {
            result = cmd.run([st](const Progress& p) {
                {
                    std::lock_guard<std::mutex> lock(st->mutex);
                    st->progress = p;
                }
                if (st->onProgress) {
                    st->onProgress(p);           // user ka callback (thread-safe rehna chahiye)
                }
            });
            exitCode = result.exitCode;
        } catch (const FfmpegError& e) {
            exitCode = e.exitCode();
            error = e.what();
            result.err = e.stderrTail();
        } catch (const std::exception& e) {
            exitCode = -1;
            error = e.what();
        }

        {
            std::lock_guard<std::mutex> lock(st->mutex);
            st->exitCode = exitCode;
            st->error = error;
            st->stderrText = result.err;
            st->running = false;
            st->done = true;
        }
        st->cv.notify_all();
    });

    return job;
}

bool Job::valid() const
{
    return state_ != nullptr;
}

bool Job::running() const
{
    if (!state_) {
        return false;
    }
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->running;
}

bool Job::done() const
{
    if (!state_) {
        return false;
    }
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->done;
}

Progress Job::progress() const
{
    if (!state_) {
        return Progress();
    }
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->progress;
}

bool Job::wait(int timeoutMs)
{
    if (!state_) {
        return true;                     // kuch chal hi nahi raha
    }
    State* st = state_.get();
    std::unique_lock<std::mutex> lock(st->mutex);
    if (timeoutMs < 0) {
        st->cv.wait(lock, [st]() { return st->done; });
        return true;
    }
    return st->cv.wait_for(lock, std::chrono::milliseconds(timeoutMs), [st]() { return st->done; });
}

void Job::cancel()
{
    if (!state_) {
        return;
    }
    State* st = state_.get();

    bool wasRunning = false;
    {
        std::lock_guard<std::mutex> lock(st->mutex);
        wasRunning = !st->done;
        if (wasRunning) {
            st->cancelled = true;
        }
    }

    // Default runner block karta hai (nova::Process::run), isliye join process ke
    // khatam hone tak wait karta hai. Turant band karna ho to apna Runner lagao.
    joinWorker();

    if (wasRunning) {
        std::lock_guard<std::mutex> lock(st->mutex);
        if (st->error.empty()) {
            st->error = "cancelled";
        }
    }
}

int Job::exitCode() const
{
    if (!state_) {
        return -1;
    }
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->exitCode;
}

const std::string& Job::error() const
{
    if (!state_) {
        return emptyString();
    }
    // (yahan lock nahi le sakte kyunki reference return karna hai; error
    //  sirf worker ke aakhir me ek baar likha jaata hai)
    return state_->error;
}

const std::string& Job::stderrText() const
{
    if (!state_) {
        return emptyString();
    }
    return state_->stderrText;
}

} // namespace Ffmpeg
} // namespace nova
