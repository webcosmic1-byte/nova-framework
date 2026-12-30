#pragma once

// ============================================================
//  <nova/Queue.hpp> — poora Queue/Jobs module ek include me
//
//      #include <nova/Queue.hpp>
//
//      nova::Queue queue;                    // memory
//      nova::Worker worker(queue);
//      worker.on("mail.send", [](const nova::Json& p) { /* ... */ });
//      queue.push("mail.send", nova::Json::object({{"to", "a@b.c"}}));
//      worker.run(10);
// ============================================================

#include <nova/Queue/FileQueue.hpp>
#include <nova/Queue/Job.hpp>
#include <nova/Queue/JobRegistry.hpp>
#include <nova/Queue/MemoryQueue.hpp>
#include <nova/Queue/Queue.hpp>
#include <nova/Queue/QueueDriver.hpp>
#include <nova/Queue/Worker.hpp>
