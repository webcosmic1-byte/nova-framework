#include <nova/File/DirectoryEntry.hpp>

#include <filesystem>

#include <nova/File/FileSystem.hpp>

namespace nova {

DirectoryEntry::DirectoryEntry(const std::string& path) : path_(path) {}

std::string DirectoryEntry::name() const
{
    return std::filesystem::path(path_).filename().string();
}

std::string DirectoryEntry::stem() const
{
    return std::filesystem::path(path_).stem().string();
}

std::string DirectoryEntry::extension() const
{
    return std::filesystem::path(path_).extension().string();
}

std::string DirectoryEntry::parentPath() const
{
    return std::filesystem::path(path_).parent_path().string();
}

bool DirectoryEntry::exists() const { std::error_code ec; return std::filesystem::exists(path_, ec); }
bool DirectoryEntry::isDirectory() const { std::error_code ec; return std::filesystem::is_directory(path_, ec); }
bool DirectoryEntry::isRegularFile() const { std::error_code ec; return std::filesystem::is_regular_file(path_, ec); }
bool DirectoryEntry::isSymlink() const { std::error_code ec; return std::filesystem::is_symlink(path_, ec); }

std::uintmax_t DirectoryEntry::size() const { return FileSystem::size(path_); }
std::int64_t DirectoryEntry::lastWriteTime() const { return FileSystem::lastWriteTime(path_); }
FileStatus DirectoryEntry::status() const { return FileSystem::status(path_); }
FileStatus DirectoryEntry::symlinkStatus() const { return FileSystem::symlinkStatus(path_); }

} // namespace nova
