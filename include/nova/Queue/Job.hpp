#pragma once

#include <cstdint>
#include <string>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Job — ek queued kaam
//
//  Job me sirf data hota hai (koi function pointer nahi), isliye
//  ise JSON me likh kar disk par bhi rakha ja sakta hai.
//
//      nova::Job job;
//      job.name = "mail.send";
//      job.payload = nova::Json::object({{"to", "a@b.c"}});
//      job.maxAttempts = 5;
//      job.delay = 30;                 // 30 second baad hi available
// ============================================================
struct Job {
    std::string id;                  // unique id (Queue::push deta hai)
    std::string name;                // handler ka naam, e.g. "mail.send"
    Json payload;                    // handler ko milne wala data
    int attempts = 0;                // kitni baar chala (fail hua tab bhi ginti)
    int maxAttempts = 3;             // isse zyada fail -> failed store
    int delay = 0;                   // push ke waqt ka delay (seconds)
    std::int64_t availableAt = 0;    // epoch seconds; isse pehle pop nahi hoga
    std::int64_t createdAt = 0;      // epoch seconds
    std::string lastError;           // aakhri failure ka message

    // abhi (now) par ye job chalne layak hai?
    bool due(std::int64_t now) const { return availableAt <= now; }

    Json toJson() const;
    static Job fromJson(const Json& j);   // missing field -> default
};

} // namespace nova
