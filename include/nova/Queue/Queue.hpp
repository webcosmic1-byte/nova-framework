#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <nova/Queue/FileQueue.hpp>
#include <nova/Queue/Job.hpp>
#include <nova/Queue/MemoryQueue.hpp>
#include <nova/Queue/QueueDriver.hpp>

namespace nova {

// ============================================================
//  nova::Queue — jobs ka darwaza (driver ke upar patli layer)
//
//      nova::Queue queue;                       // memory driver
//      nova::Queue disk = nova::Queue::file("queue_dir");
//
//      std::string id = queue.push("mail.send", nova::Json::object({{"to", "a@b.c"}}));
//      queue.push("report.build", nova::Json(), 60);   // 60s baad
//
//      queue.size();            // kitne job bache
//      queue.failed();          // failed store me kitne
//      queue.failedJobs();      // failed job ki list
//      queue.retryFailed(id);   // ek failed job wapas
//      queue.retryAllFailed();  // saare failed wapas
//      queue.forgetFailed(id);  // ek failed job hamesha ke liye hatao
//
//  Fail hone par: attempts < maxAttempts -> backoff (base * 2^(attempts-1))
//  ke baad wapas queue me; warna failed store me. Ye faisla Worker karta
//  hai, Queue::fail() usko lagoo karta hai.
// ============================================================
class Queue {
public:
    Queue();                                                        // memory driver
    explicit Queue(std::shared_ptr<QueueDriver> driver);
    Queue(Queue&&) noexcept = default;
    Queue& operator=(Queue&&) noexcept = default;

    static Queue memory();
    static Queue file(const std::string& directory);

    // naya job banao aur daalo; job ka id wapas
    std::string push(const std::string& name, const Json& payload = Json(), int delay = 0);
    // ready job daalo (id khaali ho to Queue bhar dega)
    void push(Job job);

    // sabse pehla due job nikalo (FIFO)
    bool pop(Job& out);
    bool pop(Job& out, std::int64_t now);

    std::size_t size();
    void clear();

    // ---- failure handling ----
    // job fail hua. true = failed store me gaya, false = retry ke liye
    // wapas queue me (backoff ke saath).
    bool fail(Job job, const std::string& error, std::int64_t now);

    // ---- failed store ----
    std::size_t failed();
    std::vector<Job> failedJobs();
    bool retryFailed(const std::string& id);
    int retryAllFailed();
    bool forgetFailed(const std::string& id);
    void clearFailed();

    // ---- settings ----
    void setMaxAttempts(int n);            // naye jobs ke liye (default 3)
    int maxAttempts() const { return maxAttempts_; }
    void setBackoff(int baseSeconds);      // 0 = turant retry (default 1)
    int backoff() const { return backoff_; }

    QueueDriver& driver() { return *driver_; }
    const QueueDriver& driver() const { return *driver_; }
    std::string driverName() const { return driver_->name(); }

    static std::int64_t now();             // epoch seconds

private:
    std::shared_ptr<QueueDriver> driver_;
    int maxAttempts_ = 3;
    int backoff_ = 1;
};

} // namespace nova
