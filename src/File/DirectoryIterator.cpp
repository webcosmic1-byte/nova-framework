#include <nova/File/DirectoryIterator.hpp>

#include <filesystem>

namespace nova {

DirectoryIterator::DirectoryIterator(const std::string& path, bool recursive)
{
    std::error_code ec;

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
