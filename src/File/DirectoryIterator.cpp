#include <nova/File/DirectoryIterator.hpp>

#include <filesystem>
#include <system_error>

#include <nova/File/FileError.hpp>

namespace nova {
namespace {

[[noreturn]] void fail(const std::error_code& ec, const std::string& path)
{
    const std::string msg = "nova::DirectoryIterator: " + ec.message() + ": " + path;
    if (ec == std::errc::no_such_file_or_directory) throw FileNotFoundError(msg);
    if (ec == std::errc::permission_denied) throw FileAccessError(msg);
    throw FileError(msg);
}

} // namespace

DirectoryIterator::DirectoryIterator(const std::string& path, bool recursive)
{
    std::error_code ec;

    // Pehle error chup-chaap swallow ho jati thi -> missing/unreadable directory
    // ka pata hi nahi chalta tha (khali list milti thi). Ab FileSystem::list()
    // jaisa hi throw karo.
    if (recursive) {
        for (std::filesystem::recursive_directory_iterator it(path, ec), end;
             !ec && it != end; it.increment(ec)) {
            entries_.push_back(it->path().string());
        }
    } else {
        for (std::filesystem::directory_iterator it(path, ec), end;
             !ec && it != end; it.increment(ec)) {
            entries_.push_back(it->path().string());
        }
    }
    if (ec) fail(ec, path);
}

std::string DirectoryIterator::next()
{
    if (index_ >= entries_.size()) return std::string();
    return entries_[index_++];
}

const std::string& DirectoryIterator::current() const
{
    static const std::string empty;
    if (index_ >= entries_.size()) return empty;
    return entries_[index_];
}

} // namespace nova
