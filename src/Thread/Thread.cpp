// ============================================================
//  nova::Thread — implementation
// ============================================================

#include <nova/Thread/Thread.hpp>

namespace nova {

Thread::Thread(Thread&& other) noexcept : thread_(std::move(other.thread_)) {}

Thread& Thread::operator=(Thread&& other) noexcept
{
    if (this == &other) return *this;
    if (thread_.joinable()) thread_.join();   // purani thread pehle khatam karo
    thread_ = std::move(other.thread_);
    return *this;
}

Thread::~Thread()
{
    // std::thread ki tarah terminate nahi karte — joinable ho to join kar dete hain
    if (thread_.joinable()) thread_.join();
}

bool Thread::joinable() const noexcept { return thread_.joinable(); }

void Thread::join()
{
    if (thread_.joinable()) thread_.join();
}

void Thread::detach()
{
    if (thread_.joinable()) thread_.detach();
}

std::thread::id Thread::id() const noexcept { return thread_.get_id(); }

std::thread::id Thread::currentId() noexcept { return std::this_thread::get_id(); }

unsigned int Thread::hardwareConcurrency() noexcept
{
    const unsigned int count = std::thread::hardware_concurrency();
    return count == 0 ? 1u : count;
}

void Thread::yield() noexcept { std::this_thread::yield(); }

void Thread::sleepMillis(std::int64_t milliseconds)
{
    if (milliseconds <= 0) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

} // namespace nova
