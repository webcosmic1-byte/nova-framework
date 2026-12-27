// ============================================================
//  nova::FileWatcher — implementation (polling based)
// ============================================================

#include <nova/File/FileWatcher.hpp>

#include <filesystem>
#include <thread>

namespace nova {

namespace fs = std::filesystem;

namespace {

// path ko ek hi shakal me lo — har platform par forward slash (Windows ka '\\' bhi '/')
std::string normalizePath(const std::string& path)
{
    return fs::path(path).generic_string();
}

} // namespace

FileWatcher::Entry FileWatcher::snapshot(const std::string& path) const
{
    Entry entry;
    std::error_code ec;
    entry.exists = fs::exists(path, ec);
    if (!entry.exists || ec) return entry;

    const auto time = fs::last_write_time(path, ec);
    if (!ec) {
        entry.mtime = static_cast<std::int64_t>(time.time_since_epoch().count());
    }
    const auto size = fs::file_size(path, ec);
    if (!ec) entry.size = size;
    return entry;
}

void FileWatcher::add(const std::string& filePath)
{
    const std::string key = normalizePath(filePath);
    watched_[key] = snapshot(key);
}

void FileWatcher::scanDirectory(const std::string& directory, bool recursive)
{
    std::error_code ec;
    if (!fs::exists(directory, ec) || !fs::is_directory(directory, ec)) return;

    if (recursive) {
        for (auto it = fs::recursive_directory_iterator(directory, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec)) {
                const std::string key = normalizePath(it->path().string());
                watched_[key] = snapshot(key);
            }
        }
    } else {
        for (auto it = fs::directory_iterator(directory, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec)) {
                const std::string key = normalizePath(it->path().string());
                watched_[key] = snapshot(key);
            }
        }
    }
}

void FileWatcher::addDirectory(const std::string& directory, bool recursive)
{
    directories_.push_back(directory);
    recursive_ = recursive;
    scanDirectory(directory, recursive);
}

void FileWatcher::remove(const std::string& path) { watched_.erase(normalizePath(path)); }

void FileWatcher::clear()
{
    watched_.clear();
    directories_.clear();
}

std::vector<FileWatcher::Event> FileWatcher::poll()
{
    // naye files jo directory me aaye
    for (const auto& directory : directories_) {
        std::error_code ec;
        if (!fs::exists(directory, ec) || !fs::is_directory(directory, ec)) continue;

        if (recursive_) {
            for (auto it = fs::recursive_directory_iterator(directory, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                const std::string path = normalizePath(it->path().string());
                if (watched_.find(path) == watched_.end()) watched_[path] = Entry{};   // pehle se "nahi tha"
            }
        } else {
            for (auto it = fs::directory_iterator(directory, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                const std::string path = normalizePath(it->path().string());
                if (watched_.find(path) == watched_.end()) watched_[path] = Entry{};
            }
        }
    }

    std::vector<Event> events;
    for (auto& item : watched_) {
        const Entry current = snapshot(item.first);
        const Entry& previous = item.second;

        if (!previous.exists && current.exists) {
            events.push_back(Event{EventType::Created, item.first});
        } else if (previous.exists && !current.exists) {
            events.push_back(Event{EventType::Deleted, item.first});
        } else if (previous.exists && current.exists && (previous.mtime != current.mtime || previous.size != current.size)) {
            events.push_back(Event{EventType::Modified, item.first});
        }

        item.second = current;
    }
    return events;
}

std::vector<FileWatcher::Event> FileWatcher::pollFor(std::chrono::milliseconds interval)
{
    std::this_thread::sleep_for(interval);
    return poll();
}

bool FileWatcher::hasChanged(const std::string& filePath)
{
    const std::string key = normalizePath(filePath);
    for (const auto& event : poll()) {
        if (event.path == key) return true;
    }
    return false;
}

} // namespace nova
