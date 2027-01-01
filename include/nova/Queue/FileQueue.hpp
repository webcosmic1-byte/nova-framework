#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Queue/QueueDriver.hpp>

namespace nova {

// ============================================================
//  nova::FileQueue — disk queue (ek JSON file per job)
//
//      nova::FileQueue disk("queue_dir");
//      disk.push(job);                      // queue_dir/jobs/<seq>_<id>.json
//
//  Folder structure:
//      <dir>/jobs/<seq>_<id>.json      queue me pada job
//      <dir>/failed/<seq>_<id>.json    failed store
//
//  <seq> 10 digit zero-padded counter hai, isliye file ke naam se hi
//  FIFO order milta hai — doosra instance (naya process) bhi wahi
//  order dekhta hai. Job ki ginti disk par hai, isliye process restart
//  ke baad queue waisi hi rehti hai.
//
//  Do process ek saath wahi folder use kar sakte hain:
//      push  — nayi file exclusive create hoti hai (POSIX: temp + link(),
//              Windows: _O_CREAT|_O_EXCL); naam takraya to agla sequence.
//              Kisi doosre process ki job overwrite nahi hoti.
//      pop   — pehle file ka naam badal kar claim (<naam>.claimed-<pid>-<n>,
//              rename atomic hai), phir padhta hai. Do worker ek hi job
//              nahi utha sakte; claimed file *.json nahi hai isliye ginti
//              me nahi aati.
//      fail  — likhna/rename fail ho to nova::FileIoError aata hai, chup-chaap
//              job gum nahi hoti.
// ============================================================
class FileQueue : public QueueDriver {
public:
    explicit FileQueue(std::string directory);

    void push(const Job& job) override;
    bool pop(Job& out, std::int64_t now) override;
    std::size_t size() override;
    void clear() override;

    void fail(const Job& job) override;
    std::vector<Job> failedList() override;
    bool failedRetry(const std::string& id, std::int64_t now) override;
    bool failedForget(const std::string& id) override;
    std::size_t failedCount() override;
    void clearFailed() override;

    std::string name() const override { return "file"; }

    const std::string& directory() const noexcept { return directory_; }

private:
    std::string jobsDir() const { return directory_ + "/jobs"; }
    std::string failedDir() const { return directory_ + "/failed"; }

    // folder ki saari *.json files, naam ke order me (FIFO)
    std::vector<std::string> filesIn(const std::string& dir) const;
    // ek file padho; kharab/adhoori file par false
    bool readJob(const std::string& path, Job& out) const;
    void writeJob(const std::string& dir, const Job& job);
    std::string nextPrefix(const std::string& dir) const;
    static std::string safeName(const std::string& text);

    std::string directory_;
    mutable std::mutex mutex_;
};

} // namespace nova
