#include <nova/Queue/FileQueue.hpp>

#include <nova/File/FileSystem.hpp>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <utility>

namespace nova {

namespace {

// temp file ka unique naam (do writers ek doosre ki temp file na mitayein)
std::string uniqueSuffix()
{
    static std::atomic<unsigned long long> counter{0};
    return std::to_string(static_cast<unsigned long long>(counter.fetch_add(1)));
}

// Atomic replace: temp me poora likho, phir rename. Windows par target pehle se
// ho to rename fail hota hai, isliye remove + rename fallback.
void writeAtomic(const std::string& path, const std::string& text)
{
    const std::string tmp = path + ".tmp." + uniqueSuffix();
    FileSystem::writeAll(tmp, text);
    if (std::rename(tmp.c_str(), path.c_str()) == 0) return;
    std::remove(path.c_str());
    if (std::rename(tmp.c_str(), path.c_str()) != 0) FileSystem::remove(tmp);
}

// path ka sirf file ka naam (sort isi par hota hai)
std::string baseName(const std::string& path)
{
    const std::size_t pos = path.find_last_of("/\\");
    return pos == std::string::npos ? path : path.substr(pos + 1);
}

bool endsWith(const std::string& text, const std::string& tail)
{
    return text.size() >= tail.size() && text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

} // namespace

FileQueue::FileQueue(std::string directory) : directory_(std::move(directory))
{
    if (!FileSystem::exists(jobsDir())) FileSystem::createDirectories(jobsDir());
    if (!FileSystem::exists(failedDir())) FileSystem::createDirectories(failedDir());
}

std::string FileQueue::safeName(const std::string& text)
{
    // id me / ya .. ho to bhi file ka naam safe rehta hai
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '-' || c == '_' || c == '.';
        out.push_back(ok && c != '.' ? c : (c == '.' ? '_' : '_'));
    }
    if (out.empty()) out = "job";
    return out;
}

std::vector<std::string> FileQueue::filesIn(const std::string& dir) const
{
    std::vector<std::string> out;
    if (!FileSystem::exists(dir)) return out;
    for (const std::string& p : FileSystem::listFiles(dir)) {
        if (endsWith(baseName(p), ".json")) out.push_back(p);
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        return baseName(a) < baseName(b);
    });
    return out;
}

std::string FileQueue::nextPrefix(const std::string& dir) const
{
    long long maxSeq = 0;
    for (const std::string& p : filesIn(dir)) {
        const std::string name = baseName(p);
        const std::size_t pos = name.find('_');
        if (pos == std::string::npos || pos == 0) continue;
        try {
            maxSeq = std::max(maxSeq, std::stoll(name.substr(0, pos)));
        } catch (...) {
            // naam alag hai, chhod do
        }
    }
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%010lld", maxSeq + 1);
    return std::string(buffer);
}

bool FileQueue::readJob(const std::string& path, Job& out) const
{
    try {
        const Json parsed = Json::parse(FileSystem::readAll(path));
        out = Job::fromJson(parsed);
        return true;
    } catch (...) {
        return false;   // adhoori/kharab file
    }
}

void FileQueue::writeJob(const std::string& dir, const Job& job)
{
    const std::string name = nextPrefix(dir) + "_" + safeName(job.id) + ".json";
    writeAtomic(dir + "/" + name, job.toJson().dump(2));
}

void FileQueue::push(const Job& job)
{
    std::lock_guard<std::mutex> lock(mutex_);
    writeJob(jobsDir(), job);
}

bool FileQueue::pop(Job& out, std::int64_t now)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::string& path : filesIn(jobsDir())) {
        Job job;
        if (!readJob(path, job)) continue;      // kharab file: aage badho
        if (!job.due(now)) continue;            // delayed: abhi nahi
        out = job;
        FileSystem::remove(path);
        return true;
    }
    return false;
}

std::size_t FileQueue::size()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return filesIn(jobsDir()).size();
}

void FileQueue::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::string& p : filesIn(jobsDir())) FileSystem::remove(p);
}

void FileQueue::fail(const Job& job)
{
    std::lock_guard<std::mutex> lock(mutex_);
    writeJob(failedDir(), job);
}

std::vector<Job> FileQueue::failedList()
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Job> out;
    for (const std::string& p : filesIn(failedDir())) {
        Job job;
        if (readJob(p, job)) out.push_back(job);
    }
    return out;
}

bool FileQueue::failedRetry(const std::string& id, std::int64_t now)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::string& p : filesIn(failedDir())) {
        Job job;
        if (!readJob(p, job) || job.id != id) continue;
        FileSystem::remove(p);
        job.attempts = 0;
        job.lastError.clear();
        job.availableAt = now;
        writeJob(jobsDir(), job);   // queue ke end me
        return true;
    }
    return false;
}

bool FileQueue::failedForget(const std::string& id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    bool removed = false;
    for (const std::string& p : filesIn(failedDir())) {
        Job job;
        if (!readJob(p, job) || job.id != id) continue;
        FileSystem::remove(p);
        removed = true;
    }
    return removed;
}

std::size_t FileQueue::failedCount()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return filesIn(failedDir()).size();
}

void FileQueue::clearFailed()
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::string& p : filesIn(failedDir())) FileSystem::remove(p);
}

} // namespace nova
