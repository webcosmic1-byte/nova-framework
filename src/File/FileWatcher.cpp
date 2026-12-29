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
            // per-entry error alag ec me — pehle loop ka hi ec use hota tha, isliye ek
            // unstat-able entry poora scan (!ec condition) khatam kar deta tha
            std::error_code entryEc;
            if (it->is_regular_file(entryEc) && !entryEc) {
                const std::string key = normalizePath(it->path().string());
                watched_[key] = snapshot(key);
            }
        }
    } else {
        for (auto it = fs::directory_iterator(directory, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            std::error_code entryEc;
            if (it->is_regular_file(entryEc) && !entryEc) {
                const std::string key = normalizePath(it->path().string());
                watched_[key] = snapshot(key);
            }
        }
    }
}

void FileWatcher::addDirectory(const std::string& directory, bool recursive)
{
    directories_.emplace_back(directory, recursive);
    scanDirectory(directory, recursive);
}

void FileWatcher::remove(const std::string& path) { watched_.erase(normalizePath(path)); }

void FileWatcher::clear()
{
    watched_.clear();
    directories_.clear();
    pending_.clear();   // pehle bache hue events hasChanged() me phir bhi milte the
}

std::vector<FileWatcher::Event> FileWatcher::poll()
{
    // naye files jo directory me aaye
    for (const auto& entry : directories_) {
        const std::string& directory = entry.first;
        const bool recursive = entry.second;
        std::error_code ec;
        if (!fs::exists(directory, ec) || !fs::is_directory(directory, ec)) continue;

        if (recursive) {
            for (auto it = fs::recursive_directory_iterator(directory, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                std::error_code entryEc;
                if (!it->is_regular_file(entryEc) || entryEc) continue;
                const std::string path = normalizePath(it->path().string());
                if (watched_.find(path) == watched_.end()) watched_[path] = Entry{};   // pehle se "nahi tha"
            }
        } else {
            for (auto it = fs::directory_iterator(directory, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
                std::error_code entryEc;
                if (!it->is_regular_file(entryEc) || entryEc) continue;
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
    bool changed = false;

    // pehle pending events dekho (poll() ke baad bache hue)
    std::vector<Event> keep;
    for (const auto& event : pending_) {
        if (event.path == key) changed = true;
        else keep.push_back(event);
    }
    pending_.swap(keep);

    // naye events poll() se lo — baaki files ke events pending me rakh do (pehle discard ho jate the)
    for (const auto& event : poll()) {
        if (event.path == key) changed = true;
        else pending_.push_back(event);
    }
    return changed;
}

} // namespace nova
