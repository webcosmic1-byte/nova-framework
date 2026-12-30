#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

#include <nova/Queue/JobRegistry.hpp>
#include <nova/Queue/Queue.hpp>

namespace nova {

// ============================================================
//  nova::Worker — queue ka kaam karne wala
//
//      nova::Queue queue;
//      nova::Worker worker(queue);
//      worker.on("mail.send", [](const nova::Json& p) { /* bhejo */ });
//
//      worker.processNext();     // ek job chali? true/false
//      worker.run(10);           // max 10 job, beech me kuch due na mile to ruk jaye
//      worker.run();             // jab tak due job milti rahe
//      worker.stop();            // agla job nahi chalega (doosre thread se bhi)
//      worker.reset();           // stop flag saaf
//
//  Handler throw kare to job fail: attempts badhta hai, Queue::fail()
//  backoff ke saath wapas daalta hai ya failed store me bhejta hai.
//  Us naam ka handler hi na ho to bhi job fail mana jaata hai.
// ============================================================
class Worker {
public:
    explicit Worker(Queue& queue);
    Worker(Queue& queue, JobRegistry& registry);

    // handler registry me daalo (shortcut)
    void on(const std::string& name, JobRegistry::Handler handler);
    JobRegistry& registry() { return *registry_; }
    const JobRegistry& registry() const { return *registry_; }

    // ek due job chalao. true = ek job chali (fail hui to bhi true).
    bool processNext();
    bool processNext(std::int64_t now);

    // maxJobs tak chalao (0 = jab tak due job milti rahe).
    // return: kitni job chali.
    int run(int maxJobs = 0);
    int run(int maxJobs, std::int64_t now);

    void stop();                          // stop flag on
    bool stopping() const { return stop_.load(); }
    void reset();                         // stop flag off

    int processed() const { return processed_.load(); }   // kul chali
    int failed() const { return failed_.load(); }         // kul fail hui

private:
    Queue* queue_;
    std::unique_ptr<JobRegistry> owned_;
    JobRegistry* registry_;
    std::atomic<bool> stop_{false};
    std::atomic<int> processed_{0};
    std::atomic<int> failed_{0};
};

} // namespace nova
