// ============================================================
//  nova::FileWatcher self-check
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/File/FileWatcher.hpp>
#include <nova/Test.hpp>

#include <filesystem>
#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::FileWatcher")

    // generic_string(): har platform par forward slash (Windows par bhi) —
    // FileWatcher bhi paths isi shakal me deta hai
    const std::string dir = (std::filesystem::temp_directory_path() / "nova_filewatcher_test").generic_string();
    FileSystem::removeAll(dir);
    FileSystem::createDirectories(dir);

    // ---- ek file ----
    {
        const std::string file = dir + "/a.txt";
        FileSystem::writeAll(file, "one");

        FileWatcher watcher;
        watcher.add(file);
        NOVA_CHECK_EQ(watcher.watchedCount(), 1u);
        NOVA_CHECK_EQ(watcher.poll().size(), 0u);       // koi badlav nahi

        FileSystem::writeAll(file, "one two");           // size badal gaya
        const auto events = watcher.poll();
        NOVA_CHECK_EQ(events.size(), 1u);
        NOVA_CHECK_TRUE(events[0].type == FileWatcher::EventType::Modified);
        NOVA_CHECK_STR_EQ(events[0].path, file);

        NOVA_CHECK_EQ(watcher.poll().size(), 0u);        // dobara nahi
    }

    // ---- nayi file (directory watch) ----
    {
        const std::string subdir = dir + "/sub";
        FileSystem::createDirectories(subdir);

        FileWatcher watcher;
        watcher.addDirectory(subdir);
        NOVA_CHECK_EQ(watcher.poll().size(), 0u);

        FileSystem::writeAll(subdir + "/new.txt", "hello");
        const auto events = watcher.poll();
        NOVA_CHECK_EQ(events.size(), 1u);
        NOVA_CHECK_TRUE(events[0].type == FileWatcher::EventType::Created);
        NOVA_CHECK_STR_EQ(events[0].path, subdir + "/new.txt");
    }

    // ---- delete ----
    {
        const std::string file = dir + "/b.txt";
        FileSystem::writeAll(file, "x");

        FileWatcher watcher;
        watcher.add(file);
        FileSystem::remove(file);
        const auto events = watcher.poll();
        NOVA_CHECK_EQ(events.size(), 1u);
        NOVA_CHECK_TRUE(events[0].type == FileWatcher::EventType::Deleted);
    }

    // ---- hasChanged + clear ----
    {
        const std::string file = dir + "/c.txt";
        FileSystem::writeAll(file, "1");

        FileWatcher watcher;
        watcher.add(file);
        NOVA_CHECK_FALSE(watcher.hasChanged(file));

        FileSystem::writeAll(file, "2");
        NOVA_CHECK_TRUE(watcher.hasChanged(file));

        watcher.clear();
        NOVA_CHECK_EQ(watcher.watchedCount(), 0u);
    }

    FileSystem::removeAll(dir);

NOVA_TEST_END()
