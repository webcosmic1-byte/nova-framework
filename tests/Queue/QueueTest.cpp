// ============================================================
//  tests/Queue/QueueTest.cpp — Queue / Jobs / Worker tests
//  (memory + file driver, delay, retry, failed store, worker)
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Queue.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using nova::Job;
using nova::JobRegistry;
using nova::Json;
using nova::Queue;
using nova::Worker;

namespace {

// handler jo hamesha throw karta hai
JobRegistry::Handler throwing(const std::string& message)
{
    return [message](const Json&) { throw std::runtime_error(message); };
}

} // namespace

NOVA_TEST_MAIN("nova::Queue")
{
    // ---- Job: JSON round trip ----
    {
        Job job;
        job.id = "id-1";
        job.name = "mail.send";
        job.payload = Json::object({{"to", Json("a@b.c")}, {"n", Json(7)}});
        job.attempts = 2;
        job.maxAttempts = 5;
        job.delay = 30;
        job.availableAt = 1000;
        job.createdAt = 900;
        job.lastError = "boom";

        const Json text = job.toJson();
        NOVA_CHECK_STR_EQ(text["id"].asString(), "id-1");
        NOVA_CHECK_STR_EQ(text["name"].asString(), "mail.send");
        NOVA_CHECK_EQ(text["attempts"].toInt(), 2);
        NOVA_CHECK_EQ(text["maxAttempts"].toInt(), 5);
        NOVA_CHECK_EQ(text["delay"].toInt(), 30);

        const Job back = Job::fromJson(Json::parse(text.dump()));
        NOVA_CHECK_STR_EQ(back.id, "id-1");
        NOVA_CHECK_STR_EQ(back.name, "mail.send");
        NOVA_CHECK_STR_EQ(back.payload["to"].asString(), "a@b.c");
        NOVA_CHECK_EQ(back.payload["n"].toInt(), 7);
        NOVA_CHECK_EQ(back.attempts, 2);
        NOVA_CHECK_EQ(back.maxAttempts, 5);
        NOVA_CHECK_EQ(back.delay, 30);
        NOVA_CHECK_EQ(back.availableAt, static_cast<std::int64_t>(1000));
        NOVA_CHECK_EQ(back.createdAt, static_cast<std::int64_t>(900));
        NOVA_CHECK_STR_EQ(back.lastError, "boom");
        NOVA_CHECK_FALSE(back.due(999));
        NOVA_CHECK_TRUE(back.due(1000));
        NOVA_CHECK_TRUE(back.due(2000));

        // galat/khaali input se safe default
        const Job empty = Job::fromJson(Json());
        NOVA_CHECK_TRUE(empty.id.empty());
        NOVA_CHECK_EQ(empty.attempts, 0);
        NOVA_CHECK_EQ(empty.maxAttempts, 3);
    }

    // ---- memory queue: push / pop FIFO ----
    {
        Queue queue;
        NOVA_CHECK_STR_EQ(queue.driverName(), "memory");
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));

        queue.push("a", Json(1));
        queue.push("b", Json(2));
        queue.push("c", Json(3));
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(3));

        Job out;
        NOVA_CHECK_TRUE(queue.pop(out));
        NOVA_CHECK_STR_EQ(out.name, "a");
        NOVA_CHECK_EQ(out.payload.toInt(), 1);
        NOVA_CHECK_TRUE(queue.pop(out));
        NOVA_CHECK_STR_EQ(out.name, "b");
        NOVA_CHECK_EQ(out.payload.toInt(), 2);
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_TRUE(queue.pop(out));
        NOVA_CHECK_STR_EQ(out.name, "c");
        NOVA_CHECK_FALSE(queue.pop(out));
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(out.name.empty());   // out me aakhri job hi rehti hai

        // clear
        queue.push("x");
        queue.push("y");
        queue.clear();
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(queue.pop(out));
    }

    // ---- push(Job) id aur availableAt bhar deta hai ----
    {
        Queue queue;
        Job job;
        job.name = "report.build";
        queue.push(job);
        Job out;
        NOVA_CHECK_TRUE(queue.pop(out));
        NOVA_CHECK_FALSE(out.id.empty());
        NOVA_CHECK_TRUE(out.createdAt > 0);
        NOVA_CHECK_EQ(out.maxAttempts, queue.maxAttempts());
        NOVA_CHECK_TRUE(out.due(Queue::now()));
    }

    // ---- delay: time se pehle pop nahi hota ----
    {
        Queue queue;
        const std::int64_t start = Queue::now();
        const std::string id = queue.push("delayed", Json("late"), 120);
        NOVA_CHECK_FALSE(id.empty());
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));

        Job out;
        NOVA_CHECK_FALSE(queue.pop(out));                       // abhi nahi
        NOVA_CHECK_FALSE(queue.pop(out, start + 60));           // 60s baad bhi nahi
        NOVA_CHECK_FALSE(queue.pop(out, start + 119));          // 119s par bhi nahi
        NOVA_CHECK_TRUE(queue.pop(out, start + 500));           // ab mil gaya
        NOVA_CHECK_STR_EQ(out.name, "delayed");
        NOVA_CHECK_STR_EQ(out.id, id);
        NOVA_CHECK_STR_EQ(out.payload.asString(), "late");
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
    }

    // ---- delay: turant wala job pehle nikalta hai ----
    {
        Queue queue;
        queue.push("late", Json(), 300);
        queue.push("now", Json());
        Job out;
        NOVA_CHECK_TRUE(queue.pop(out));
        NOVA_CHECK_STR_EQ(out.name, "now");
        NOVA_CHECK_FALSE(queue.pop(out));                        // late abhi nahi
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_TRUE(queue.pop(out, Queue::now() + 400));
        NOVA_CHECK_STR_EQ(out.name, "late");
    }

    // ---- retry with backoff, phir failed store ----
    {
        Queue queue;
        queue.setBackoff(0);                 // turant retry (test me sleep nahi)
        queue.setMaxAttempts(3);
        NOVA_CHECK_EQ(queue.maxAttempts(), 3);
        NOVA_CHECK_EQ(queue.backoff(), 0);

        Worker worker(queue);
        int calls = 0;
        worker.on("boom", [&calls](const Json&) {
            ++calls;
            throw std::runtime_error("fail");
        });
        NOVA_CHECK_TRUE(worker.registry().has("boom"));

        const std::string id = queue.push("boom", Json(9));

        NOVA_CHECK_TRUE(worker.processNext());          // attempt 1
        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));   // wapas queue me
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(0));

        NOVA_CHECK_TRUE(worker.processNext());          // attempt 2
        NOVA_CHECK_EQ(calls, 2);
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(0));

        NOVA_CHECK_TRUE(worker.processNext());          // attempt 3 -> failed
        NOVA_CHECK_EQ(calls, 3);
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(1));
        NOVA_CHECK_FALSE(worker.processNext());         // kuch due nahi

        const std::vector<Job> failed = queue.failedJobs();
        NOVA_CHECK_EQ(failed.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(failed[0].id, id);
        NOVA_CHECK_STR_EQ(failed[0].name, "boom");
        NOVA_CHECK_EQ(failed[0].attempts, 3);
        NOVA_CHECK_STR_EQ(failed[0].lastError, "fail");
        NOVA_CHECK_EQ(failed[0].payload.toInt(), 9);
        NOVA_CHECK(worker.processed() == 0);
        NOVA_CHECK(worker.failed() == 3);

        // ---- failed job ko wapas laao ----
        NOVA_CHECK_TRUE(queue.retryFailed(id));
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_FALSE(queue.retryFailed(id));        // ab nahi milta

        // ab handler theek karo aur chala do
        worker.on("boom", [&calls](const Json&) { ++calls; });
        NOVA_CHECK_TRUE(worker.processNext());
        NOVA_CHECK_EQ(calls, 4);
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(0));
        NOVA_CHECK(worker.processed() == 1);
    }

    // ---- backoff: retry turant due nahi hota ----
    {
        Queue queue;
        queue.setBackoff(10);
        queue.setMaxAttempts(2);
        Worker worker(queue);
        worker.on("slow", throwing("slow-fail"));

        queue.push("slow");
        NOVA_CHECK_TRUE(worker.processNext());          // attempt 1 fail -> requeue
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(worker.processNext());         // 10s baad hi milega
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));

        // 10 second aage ka time de kar chalao -> attempt 2 -> failed
        Job job;
        NOVA_CHECK_TRUE(queue.pop(job, Queue::now() + 10));
        NOVA_CHECK_EQ(job.attempts, 1);
        job.attempts += 1;                                      // worker attempt badhata hai
        NOVA_CHECK_TRUE(queue.fail(job, "second", Queue::now() + 10));  // attempts(2) >= max(2)
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(queue.failedJobs()[0].attempts, 2);
        NOVA_CHECK_STR_EQ(queue.failedJobs()[0].lastError, "second");
    }

    // ---- handler hi nahi hai -> job fail ----
    {
        Queue queue;
        queue.setMaxAttempts(1);
        Worker worker(queue);
        queue.push("nobody", Json("x"));
        NOVA_CHECK_TRUE(worker.processNext());
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
        const std::vector<Job> failed = queue.failedJobs();
        NOVA_CHECK_EQ(failed.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_TRUE(failed[0].lastError.find("nobody") != std::string::npos);
    }

    // ---- failed store: forget / retryAll / clear ----
    {
        Queue queue;
        queue.setBackoff(0);
        queue.setMaxAttempts(1);
        Worker worker(queue);
        worker.on("bad", throwing("nope"));

        const std::string id1 = queue.push("bad");
        const std::string id2 = queue.push("bad");
        const std::string id3 = queue.push("bad");
        NOVA_CHECK_EQ(worker.run(), 3);
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(3));

        NOVA_CHECK_TRUE(queue.forgetFailed(id2));
        NOVA_CHECK_FALSE(queue.forgetFailed(id2));
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(2));

        NOVA_CHECK_EQ(queue.retryAllFailed(), 2);
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(2));

        // dobara fail karao aur failed store khali karo
        NOVA_CHECK_EQ(worker.run(), 2);
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(2));
        queue.clearFailed();
        NOVA_CHECK_EQ(queue.failed(), static_cast<std::size_t>(0));
        NOVA_CHECK_TRUE(id1 != id3);
    }

    // ---- worker: maxJobs par rukta hai, stop flag ----
    {
        Queue queue;
        Worker worker(queue);
        int runs = 0;
        worker.on("count", [&runs](const Json&) { ++runs; });
        for (int i = 0; i < 5; ++i) queue.push("count");
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(5));

        NOVA_CHECK_EQ(worker.run(2), 2);                 // sirf 2 job
        NOVA_CHECK_EQ(runs, 2);
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(3));

        worker.stop();
        NOVA_CHECK_TRUE(worker.stopping());
        NOVA_CHECK_EQ(worker.run(10), 0);                // stop flag -> kuch nahi
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(3));

        worker.reset();
        NOVA_CHECK_FALSE(worker.stopping());
        NOVA_CHECK_EQ(worker.run(), 3);                  // 0 = jab tak due hai
        NOVA_CHECK_EQ(runs, 5);
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
        NOVA_CHECK(worker.processed() == 5);
        NOVA_CHECK(worker.failed() == 0);
        NOVA_CHECK_EQ(worker.run(), 0);                  // queue khali
    }

    // ---- worker: payload handler tak pahunchta hai ----
    {
        Queue queue;
        Worker worker(queue);
        std::string seen;
        int total = 0;
        worker.on("sum", [&seen, &total](const Json& payload) {
            seen = payload["to"].asString();
            total += payload["n"].toInt();
        });
        queue.push("sum", Json::object({{"to", Json("x@y.z")}, {"n", Json(4)}}));
        queue.push("sum", Json::object({{"to", Json("p@q.r")}, {"n", Json(6)}}));
        NOVA_CHECK_EQ(worker.run(5), 2);
        NOVA_CHECK_EQ(total, 10);
        NOVA_CHECK_STR_EQ(seen, "p@q.r");
    }

    // ---- JobRegistry ----
    {
        JobRegistry registry;
        NOVA_CHECK_FALSE(registry.has("a"));
        NOVA_CHECK_EQ(registry.size(), static_cast<std::size_t>(0));
        registry.on("a", [](const Json&) {});
        registry.on("b", [](const Json&) {});
        NOVA_CHECK_TRUE(registry.has("a"));
        NOVA_CHECK_EQ(registry.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(registry.names().size(), static_cast<std::size_t>(2));
        NOVA_CHECK_TRUE(registry.find("a") != nullptr);   // std::function -> bool
        NOVA_CHECK_FALSE(registry.find("zzz"));

        Json seen;
        registry.on("c", [&seen](const Json& p) { seen = p; });
        NOVA_CHECK_TRUE(registry.handle("c", Json(42)));
        NOVA_CHECK_EQ(seen.toInt(), 42);
        NOVA_CHECK_FALSE(registry.handle("zzz", Json()));

        NOVA_CHECK_TRUE(registry.forget("a"));
        NOVA_CHECK_FALSE(registry.has("a"));
        NOVA_CHECK_FALSE(registry.forget("a"));
        registry.clear();
        NOVA_CHECK_EQ(registry.size(), static_cast<std::size_t>(0));
    }

    // ---- file driver: persistence (naya instance, wahi folder) ----
    const std::string dir = nova::TempFile::uniquePath("nova-queue");
    {
        Queue fileQueue = Queue::file(dir);
        NOVA_CHECK_STR_EQ(fileQueue.driverName(), "file");
        fileQueue.push("one", Json(1));
        fileQueue.push("two", Json(2));
        fileQueue.push("three", Json(3));
        NOVA_CHECK_EQ(fileQueue.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_TRUE(nova::FileSystem::exists(dir + "/jobs"));
        NOVA_CHECK_EQ(nova::FileSystem::listFiles(dir + "/jobs").size(), static_cast<std::size_t>(3));
    }
    {
        Queue again = Queue::file(dir);                 // naya object, wahi disk
        NOVA_CHECK_EQ(again.size(), static_cast<std::size_t>(3));
        Job out;
        NOVA_CHECK_TRUE(again.pop(out));
        NOVA_CHECK_STR_EQ(out.name, "one");
        NOVA_CHECK_EQ(out.payload.toInt(), 1);
        NOVA_CHECK_TRUE(again.pop(out));
        NOVA_CHECK_STR_EQ(out.name, "two");
        NOVA_CHECK_EQ(out.payload.toInt(), 2);
        NOVA_CHECK_TRUE(again.pop(out));
        NOVA_CHECK_STR_EQ(out.name, "three");
        NOVA_CHECK_FALSE(again.pop(out));
        NOVA_CHECK_EQ(again.size(), static_cast<std::size_t>(0));
    }
    {
        // delay disk par bhi kaam karta hai
        Queue fileQueue = Queue::file(dir);
        const std::int64_t start = Queue::now();
        fileQueue.push("late", Json(), 600);
        NOVA_CHECK_EQ(fileQueue.size(), static_cast<std::size_t>(1));

        Queue again = Queue::file(dir);
        Job out;
        NOVA_CHECK_FALSE(again.pop(out));
        NOVA_CHECK_TRUE(again.pop(out, start + 900));
        NOVA_CHECK_STR_EQ(out.name, "late");
        NOVA_CHECK_EQ(again.size(), static_cast<std::size_t>(0));
    }
    {
        // failed store bhi disk par rehta hai
        Queue fileQueue = Queue::file(dir);
        fileQueue.setMaxAttempts(1);
        fileQueue.setBackoff(0);
        Worker worker(fileQueue);
        worker.on("bad", throwing("disk-fail"));
        const std::string id = fileQueue.push("bad", Json("p"));
        NOVA_CHECK_EQ(worker.run(1), 1);
        NOVA_CHECK_EQ(fileQueue.failed(), static_cast<std::size_t>(1));

        Queue again = Queue::file(dir);
        NOVA_CHECK_EQ(again.failed(), static_cast<std::size_t>(1));
        const std::vector<Job> failed = again.failedJobs();
        NOVA_CHECK_EQ(failed.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(failed[0].id, id);
        NOVA_CHECK_STR_EQ(failed[0].name, "bad");
        NOVA_CHECK_STR_EQ(failed[0].lastError, "disk-fail");
        NOVA_CHECK_STR_EQ(failed[0].payload.asString(), "p");

        NOVA_CHECK_TRUE(again.retryFailed(id));          // wapas queue me
        NOVA_CHECK_EQ(again.failed(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(again.size(), static_cast<std::size_t>(1));

        // ek aur fail karao, phir forget
        Worker worker2(again);
        worker2.on("bad", throwing("disk-fail-2"));
        NOVA_CHECK_EQ(worker2.run(1), 1);
        NOVA_CHECK_EQ(again.failed(), static_cast<std::size_t>(1));
        const std::string id2 = again.failedJobs()[0].id;
        NOVA_CHECK_TRUE(again.forgetFailed(id2));
        NOVA_CHECK_EQ(again.failed(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(again.forgetFailed(id2));
    }
    nova::FileSystem::removeAll(dir);
    NOVA_CHECK_FALSE(nova::FileSystem::exists(dir));

    // ---- Queue::memory() factory + shared driver ----
    {
        auto driver = std::make_shared<nova::MemoryQueue>();
        Queue one(driver);
        Queue two(driver);                     // wahi driver, do facade
        one.push("shared");
        NOVA_CHECK_EQ(two.size(), static_cast<std::size_t>(1));
        Job out;
        NOVA_CHECK_TRUE(two.pop(out));
        NOVA_CHECK_STR_EQ(out.name, "shared");
        NOVA_CHECK_EQ(one.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_STR_EQ(Queue::memory().driverName(), "memory");
    }
}
NOVA_TEST_END()
