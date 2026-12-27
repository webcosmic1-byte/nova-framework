// ============================================================
//  nova::FileWatcher — implementation (polling based)
// ============================================================

#include <nova/File/FileWatcher.hpp>

#include <filesystem>
#include <thread>

namespace nova {

namespace fs = std::filesystem;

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
    watched_[filePath] = snapshot(filePath);
}

void FileWatcher::scanDirectory(const std::string& directory, bool recursive)
{
    std::error_code ec;
    if (!fs::exists(directory, ec) || !fs::is_directory(directory, ec)) return;

    if (recursive) {
        for (auto it = fs::recursive_directory_iterator(directory, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec)) watched_[it->path().string()] = snapshot(it->path().string());
        }
    } else {
        for (auto it = fs::directory_iterator(directory, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec)) watched_[it->path().string()] = snapshot(it->path().string());
        }
    }
}

void FileWatcher::addDirectory(const std::string& directory, bool recursive)
{
    directories_.push_back(directory);
    recursive_ = recursive;
    scanDirectory(directory, recursive);
}

void FileWatcher::remove(const std::string& path) { watched_.erase(path); }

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
                const std::string path = it->path().string();
                if (watched_.find(path) == watched_.end()) watched_[path] = Entry{};   // pehle se "nahi tha"
            }
        } else {
            for (auto it = fs::directory_iterator(directory, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
                if (!it->is_regular_file(ec)) continue;
                const std::string path = it->path().string();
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
    for (const auto& event : poll()) {
        if (event.path == filePath) return true;
    }
    return false;
}

} // namespace nova
