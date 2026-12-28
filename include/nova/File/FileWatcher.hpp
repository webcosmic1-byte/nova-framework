#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::FileWatcher — file/folder me badlav pakadna (polling se)
//
//  Usage:
//      nova::FileWatcher watcher;
//      watcher.add("config.json");          // ek file
//      watcher.addDirectory("views");       // folder (recursive)
//
//      // loop me (ya har frame me) check karo:
//      for (const auto& event : watcher.poll()) {
//          // event.type: Created / Modified / Deleted
//          // event.path: kaunsi file
//      }
//
//      watcher.hasChanged("config.json");   // true/false
//
//  Andar poll hota hai (mtime + size compare) — koi OS API nahi,
//  isliye har platform par chalta hai. poll() ko apne loop me bulao
//  (ya pollFor(ms) se wait karo).
//
//  NOTE: mtime+size par based hai — Windows par system clock ka tick ~15.6ms
//  hai, isliye ek hi tick me hui same-size change (aur filesystem jiski mtime
//  resolution moti ho) pakdi nahi ja sakti.
// ============================================================
class FileWatcher {
public:
    enum class EventType { Created, Modified, Deleted };

    struct Event {
        EventType type = EventType::Modified;
        std::string path;
    };

    FileWatcher() = default;

    void add(const std::string& filePath);
    void addDirectory(const std::string& directory, bool recursive = true);
    void remove(const std::string& path);
    void clear();

    std::vector<Event> poll();
    std::vector<Event> pollFor(std::chrono::milliseconds interval);
    bool hasChanged(const std::string& filePath);

    std::size_t watchedCount() const { return watched_.size(); }

private:
    struct Entry {
        bool exists = false;
        std::int64_t mtime = 0;
        std::uint64_t size = 0;
    };

    std::unordered_map<std::string, Entry> watched_;
    std::vector<std::pair<std::string, bool>> directories_;   // (dir, recursive) — per-directory flag
    std::vector<Event> pending_;                               // hasChanged() ne jo events "khaye" hain

    Entry snapshot(const std::string& path) const;
    void scanDirectory(const std::string& directory, bool recursive);
};

} // namespace nova
