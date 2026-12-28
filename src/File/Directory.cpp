#include <nova/File/Directory.hpp>

#include <filesystem>

#include <nova/File/FileSystem.hpp>

namespace nova {

Directory::Directory(const std::string& path) : path_(path) {}

bool Directory::exists() const
{
    std::error_code ec;
    return std::filesystem::is_directory(path_, ec);   // throwing overload FileError hierarchy se bahar tha
}

bool Directory::isEmpty() const
{
    return FileSystem::isEmpty(path_);     // stops at the first entry
}

std::size_t Directory::count() const
{
    return FileSystem::entryCount(path_);
}

std::size_t Directory::fileCount() const
{
    return FileSystem::listFiles(path_).size();
}

std::size_t Directory::directoryCount() const
{
    return FileSystem::listDirectories(path_).size();
}

std::uintmax_t Directory::size() const
{
    return FileSystem::directorySize(path_);
}

std::vector<std::string> Directory::entries() const
{
    return FileSystem::list(path_);
}

std::vector<std::string> Directory::files() const
{
    return FileSystem::listFiles(path_);
}

std::vector<std::string> Directory::subdirectories() const
{
    return FileSystem::listDirectories(path_);
}

std::vector<std::string> Directory::recursiveEntries() const
{
    return FileSystem::listRecursive(path_);
}

std::vector<DirectoryEntry> Directory::entryObjects() const
{
    std::vector<DirectoryEntry> out;
    for (const std::string& p : entries()) out.emplace_back(p);
    return out;
}

DirectoryEntry Directory::entry(const std::string& name) const
{
    return DirectoryEntry(FileSystem::join(path_, name));
}

bool Directory::create() const
{
    std::error_code ec;
    const bool ok = std::filesystem::create_directory(path_, ec);
    return !ec && ok;
}

bool Directory::createAll() const
{
    std::error_code ec;
    const bool ok = std::filesystem::create_directories(path_, ec);
    return !ec && ok;
}

bool Directory::remove() const
{
    std::error_code ec;
    const bool ok = std::filesystem::remove(path_, ec);
    return !ec && ok;
}

bool Directory::removeAll() const
{
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
    return !ec;
}

} // namespace nova
