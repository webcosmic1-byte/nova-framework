// ============================================================
//  examples/directory_example.cpp — nova::Directory (ek folder)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_directory_example
//      ./build/example_directory_example
// ============================================================

#include <nova/File/Directory.hpp>
#include <nova/File/FileSystem.hpp>

#include <iostream>

int main()
{
    const std::string root = "nova_dir_example";

    // pehle ek chhota folder tree banao
    nova::FileSystem::removeAll(root);
    nova::FileSystem::createDirectories(root + "/sub");
    nova::FileSystem::writeAll(root + "/a.txt", "aaa");
    nova::FileSystem::writeAll(root + "/b.txt", "bbb");
    nova::FileSystem::writeAll(root + "/sub/c.txt", "ccc");

    nova::Directory d(root);
    std::cout << "exists         = " << (d.exists() ? "yes" : "no") << "\n";
    std::cout << "count          = " << d.count() << "\n";             // 3 (2 files + 1 folder)
    std::cout << "fileCount      = " << d.fileCount() << "\n";         // 2
    std::cout << "directoryCount = " << d.directoryCount() << "\n";    // 1
    std::cout << "size           = " << d.size() << " bytes\n";

    std::cout << "files:";
    for (const std::string& p : d.files()) std::cout << " " << p;
    std::cout << "\n";

    std::cout << "subdirectories:";
    for (const std::string& p : d.subdirectories()) std::cout << " " << p;
    std::cout << "\n";

    std::cout << "recursive:";
    for (const std::string& p : d.recursiveEntries()) std::cout << " " << p;
    std::cout << "\n";

    // ek entry by name
    const nova::DirectoryEntry e = d.entry("a.txt");
    std::cout << "entry a.txt size = " << e.size() << "\n";

    // naya folder banao / hatao
    nova::Directory fresh(root + "/fresh");
    std::cout << "createAll = " << (fresh.createAll() ? "ok" : "fail") << "\n";
    std::cout << "remove    = " << (fresh.remove() ? "ok" : "fail") << "\n";

    // saaf karo
    nova::FileSystem::removeAll(root);
    return 0;
}
