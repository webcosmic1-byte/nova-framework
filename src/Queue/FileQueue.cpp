#include <nova/Queue/FileQueue.hpp>

#include <nova/File/FileError.hpp>
#include <nova/File/FileSystem.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <string>
#include <thread>
#include <utility>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#endif

namespace nova {

namespace {

// temp file ka unique naam (do writers ek doosre ki temp file na mitayein)
std::string uniqueSuffix()
{
    static std::atomic<unsigned long long> counter{0};
    return std::to_string(static_cast<unsigned long long>(counter.fetch_add(1)));
}

// is process ka pid — claimed file ke naam me, taaki doosra process wahi naam
// na le
long long currentPid()
{
#if defined(_WIN32)
    return static_cast<long long>(_getpid());
#else
    return static_cast<long long>(::getpid());
#endif
}

// "<seq>_<id>.json" — 10 digit zero-padded counter (FIFO order isi se)
std::string paddedSequence(long long seq)
{
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%010lld", seq);
    return std::string(buffer);
}

// text ko path par publish karo, PAR path pehle se ho to kuch nahi chhedo:
// exclusive create (POSIX: temp + link(), Windows: CREATE_NEW jaisa
// _O_CREAT|_O_EXCL) — isliye do process ek hi naam par likh kar ek doosre ki
// job overwrite nahi kar sakte (finding #25).
// Fail hua to FileIoError — pehle yahan chup-chaap temp delete ho jaata tha
// aur job gum ho jaati thi (finding #30).
enum class Publish { Ok, Exists };

Publish publishExclusive(const std::string& path, const std::string& text)
{
#if defined(_WIN32)
    // Windows: naam pehle exclusive create se reserve karo, phir usi handle
    // par likho (rename destination ke existing hone par fail hota hai).
    const int fd = _open(path.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY,
                         _S_IREAD | _S_IWRITE);
    if (fd < 0) {
        const int err = errno;
        // Windows par agar wo naam pehle se koi DIRECTORY le rakhi ho to
        // _open(_O_CREAT|_O_EXCL) EEXIST ke bajaye EACCES deta hai. Path ka
        // exist karna hi "naam taken" hai -> agla sequence try karo, warna
        // push() bekaar throw karta tha (Windows par Bugfix3DatabaseTest abort).
        if (err == EEXIST || FileSystem::exists(path)) return Publish::Exists;
        throw FileIoError("FileQueue: '" + path + "' nahi ban payi (errno " +
                          std::to_string(err) + ")");
    }
    const char* data = text.data();
    std::size_t left = text.size();
    bool ok = true;
    while (left > 0) {
        const unsigned int chunk = static_cast<unsigned int>(left > 65536 ? 65536 : left);
        const int written = _write(fd, data, chunk);
        if (written <= 0) {
            ok = false;
            break;
        }
        data += written;
        left -= static_cast<std::size_t>(written);
    }
    _close(fd);
    if (!ok) {
        std::remove(path.c_str());
        throw FileIoError("FileQueue: '" + path + "' me poora likha nahi ja saka");
    }
    return Publish::Ok;
#else
    const std::string tmp = path + ".tmp." + uniqueSuffix();
    FileSystem::writeAll(tmp, text);          // fail hua to FileIoError khud aata hai
    if (::link(tmp.c_str(), path.c_str()) == 0) {
        ::unlink(tmp.c_str());
        return Publish::Ok;
    }
    const int err = errno;
    ::unlink(tmp.c_str());
    if (err == EEXIST) return Publish::Exists;
    throw FileIoError("FileQueue: '" + path + "' nahi ban payi (errno " +
                      std::to_string(err) + ")");
#endif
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
    return paddedSequence(maxSeq + 1);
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
    const std::string text = job.toJson().dump(2);
    const std::string id = safeName(job.id);

    // Sequence directory scan se aata hai, isliye do process ek saath push
    // karein to wahi number nikal sakta hai. File exclusive create hoti hai:
    // naam takraya (EEXIST) to agla number lo — koi job overwrite nahi hoti
    // (finding #25). Fail hone par FileIoError, chup-chaap gum nahi (finding #30).
    long long seq = 0;
    try {
        seq = std::stoll(nextPrefix(dir));
    } catch (...) {
        seq = 1;
    }
    for (int attempt = 0; attempt < 100000; ++attempt, ++seq) {
        const std::string name = paddedSequence(seq) + "_" + id + ".json";
        if (publishExclusive(dir + "/" + name, text) == Publish::Ok) return;
    }
    throw FileIoError("FileQueue: '" + dir + "' me job ke liye khaali sequence nahi mila");
}

void FileQueue::push(const Job& job)
{
    std::lock_guard<std::mutex> lock(mutex_);
    writeJob(jobsDir(), job);
}

bool FileQueue::pop(Job& out, std::int64_t now)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string dir = jobsDir();
    for (const std::string& path : filesIn(dir)) {
        // Claim: file ka naam badal do. rename atomic hai, isliye do worker
        // (ya do process) ek hi job nahi utha sakte — jo pehle rename karta
        // hai wahi jeetta hai, doosre ka rename fail hota hai (finding #25).
        // Claimed naam ".json" par khatam nahi hota, isliye listing me nahi
        // aata aur on-disk layout wahi rehta hai.
        const std::string claimed =
            path + ".claimed-" + std::to_string(currentPid()) + "-" + uniqueSuffix();
        if (std::rename(path.c_str(), claimed.c_str()) != 0) continue;   // koi aur le gaya
        Job job;
        bool readOk = readJob(claimed, job);
        if (!readOk) {
            // Windows par file abhi kuch der ke liye locked ho sakti hai
            // (antivirus / doosra handle) — turant "kharab" maan kar job delete
            // karne se job chup-chaap gum ho jaati thi (Bugfix3DatabaseTest
            // Windows par 40 me se 39 hi deta tha). Thoda retry karo.
            for (int attempt = 0; attempt < 10 && !readOk; ++attempt) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                readOk = readJob(claimed, job);
            }
        }
        if (!readOk) {
            // sach me kharab/adhoori file: delete ki jagah ".bad" naam se rakho
            // taaki job gum na ho aur listing me bhi na aaye.
            std::rename(claimed.c_str(), (claimed + ".bad").c_str());
            continue;
        }
        if (!job.due(now)) {                     // delayed: abhi nahi
            // wapas usi naam par rakho (khaali hai to), warna naya sequence
            if (publishExclusive(path, job.toJson().dump(2)) != Publish::Ok) {
                FileSystem::remove(claimed);
                writeJob(dir, job);
                continue;
            }
            FileSystem::remove(claimed);
            continue;
        }
        out = job;
        FileSystem::remove(claimed);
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
