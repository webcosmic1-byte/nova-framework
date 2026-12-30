#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nova/Queue/Job.hpp>

namespace nova {

// ============================================================
//  nova::QueueDriver — queue ka storage interface
//
//  MemoryQueue (RAM) aur FileQueue (disk) isko implement karte hain.
//  Driver sirf storage ka kaam karta hai: kaun sa job kab chalega,
//  retry/backoff ka faisla Queue karta hai.
//
//  pop() ko `now` diya jaata hai taaki delayed job time se pehle na nikle
//  (aur tests bina sleep kiye aage ka time de sakein).
// ============================================================
class QueueDriver {
public:
    virtual ~QueueDriver() = default;

    // job queue me daalo (FIFO order, push ke waqt)
    virtual void push(const Job& job) = 0;

    // sabse pehla due job (availableAt <= now) nikalo aur hatao.
    // true = mila (out me job), false = koi due job nahi.
    virtual bool pop(Job& out, std::int64_t now) = 0;

    // queue me kitne job bache hain (delayed bhi gine jaate hain)
    virtual std::size_t size() = 0;

    // queue ke saare job hatao (failed store ko nahi chhedta)
    virtual void clear() = 0;

    // job ko failed store me daalo (yani kabhi retry nahi hoga)
    virtual void fail(const Job& job) = 0;

    // failed store ke saare job (purane pehle)
    virtual std::vector<Job> failedList() = 0;

    // failed job wapas queue me: attempts 0, availableAt = now, lastError saaf.
    // true = mila aur wapas aaya
    virtual bool failedRetry(const std::string& id, std::int64_t now) = 0;

    // failed job hamesha ke liye hatao. true = hata
    virtual bool failedForget(const std::string& id) = 0;

    virtual std::size_t failedCount() = 0;

    // failed store khali karo
    virtual void clearFailed() = 0;

    // "memory" / "file"
    virtual std::string name() const = 0;
};

} // namespace nova
