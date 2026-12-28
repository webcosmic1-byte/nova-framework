#include <nova/File/TempFile.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <system_error>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include <nova/File/FileError.hpp>
#include <nova/File/FileSystem.hpp>

namespace nova {
namespace {

unsigned long pidValue()
{
#if defined(_WIN32)
    return static_cast<unsigned long>(_getpid());
#else
    return static_cast<unsigned long>(::getpid());
#endif
}

std::uint64_t randomNumber()
{
    // thread_local: shared engine par concurrent call data race thi
    static thread_local std::mt19937_64 engine(static_cast<std::uint64_t>(
        std::chrono::system_clock::now().time_since_epoch().count()) ^
        (static_cast<std::uint64_t>(pidValue()) << 32));
    return engine();
}

// File ko O_EXCL ke saath banao: check-then-create (TOCTOU) nahi.
// Pehle exists() dekh kar open(trunc) hota tha -> beech me symlink plant ho
// sakta tha. Ab create khud atomic hai: file pehle se ho to fail.
bool createExclusive(const std::string& path)
{
#if defined(_WIN32)
    const int fd = ::_open(path.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY,
                           _S_IREAD | _S_IWRITE);
    if (fd < 0) return false;
    ::_close(fd);
    return true;
#else
    const int fd = ::open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600);
    if (fd < 0) return false;
    ::close(fd);
    return true;
#endif
}

} // namespace

std::string TempFile::uniquePath(const std::string& prefix)
{
    const std::string dir = FileSystem::tempPath();
    for (int tries = 0; tries < 1000; ++tries) {
        const std::string name = prefix + "-" + std::to_string(randomNumber()) + ".tmp";
        const std::string candidate = dir.empty() ? name : FileSystem::join(dir, name);
        if (!std::filesystem::exists(candidate)) return candidate;
    }
    return FileSystem::join(dir, prefix + "-fallback.tmp");
}

TempFile::TempFile() : TempFile("nova") {}

TempFile::TempFile(const std::string& prefix)
{
    const std::string dir = FileSystem::tempPath();
    for (int tries = 0; tries < 1000; ++tries) {
        const std::string name = prefix + "-" + std::to_string(randomNumber()) + ".tmp";
        const std::string candidate = dir.empty() ? name : FileSystem::join(dir, name);
        if (createExclusive(candidate)) {
            path_ = candidate;
            return;
        }
    }
    // 1000 tries ke baad bhi na mile: koi fallback naam (exclusive create phir bhi)
    const std::string fallback = FileSystem::join(dir, prefix + "-" + std::to_string(randomNumber()) + "-fallback.tmp");
    if (createExclusive(fallback)) {
        path_ = fallback;
        return;
    }
    // pehle chupchap khaali path_ reh jata tha — ab saaf error
    throw FileAccessError("nova::TempFile: temp file nahi ban payi (dir=" + dir + ")");
}

TempFile::~TempFile()
{
    if (!keep_ && !path_.empty()) {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }
}

TempFile::TempFile(TempFile&& other) noexcept : path_(std::move(other.path_)), keep_(other.keep_)
{
    other.path_.clear();
    other.keep_ = true;
}

TempFile& TempFile::operator=(TempFile&& other) noexcept
{
    if (this != &other) {
        if (!keep_ && !path_.empty()) {
            std::error_code ec;
            std::filesystem::remove(path_, ec);
        }
        path_ = std::move(other.path_);
        keep_ = other.keep_;
        other.path_.clear();
        other.keep_ = true;
    }
    return *this;
}

bool TempFile::exists() const
{
    return !path_.empty() && std::filesystem::exists(path_);
}

void TempFile::keep() { keep_ = true; }

void TempFile::write(const std::string& content) const { FileSystem::writeAll(path_, content); }
void TempFile::append(const std::string& content) const { FileSystem::appendAll(path_, content); }
std::string TempFile::read() const { return FileSystem::readAll(path_); }
std::uintmax_t TempFile::size() const { return FileSystem::size(path_); }

} // namespace nova
