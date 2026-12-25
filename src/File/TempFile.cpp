#include <nova/File/TempFile.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <system_error>

#include <nova/File/FileSystem.hpp>

namespace nova {
namespace {

std::uint64_t randomNumber()
{
    static std::mt19937_64 engine(static_cast<std::uint64_t>(
        std::chrono::system_clock::now().time_since_epoch().count()));
    return engine();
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

TempFile::TempFile(const std::string& prefix) : path_(uniquePath(prefix))
{
    std::ofstream out(path_, std::ios::binary | std::ios::trunc);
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
