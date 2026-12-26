// ============================================================
//  examples/file_system_example.cpp — nova::FileSystem (static helpers)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_file_system_example
//      ./build/example_file_system_example
// ============================================================

#include <nova/File/FileSystem.hpp>

#include <iostream>
#include <string>

int main()
{
    const std::string dir = "nova_fs_example";
    const std::string file = nova::FileSystem::join(dir, "notes.txt");

    // ---- folder / file banana ----
    nova::FileSystem::removeAll(dir);
    nova::FileSystem::createDirectories(dir);
    nova::FileSystem::writeAll(file, "first line\nsecond line\n");

    std::cout << "exists(file) = " << (nova::FileSystem::exists(file) ? "yes" : "no") << "\n";
    std::cout << "size         = " << nova::FileSystem::size(file) << "\n";
    std::cout << "lineCount    = " << nova::FileSystem::lineCount(file) << "\n";
    std::cout << "firstLine    = " << nova::FileSystem::readFirstLine(file) << "\n";
    std::cout << "lastLine     = " << nova::FileSystem::readLastLine(file) << "\n";

    // ---- append / copy / rename ----
    nova::FileSystem::appendLine(file, "third line");
    const std::string copy = nova::FileSystem::join(dir, "copy.txt");
    nova::FileSystem::copyFile(file, copy, nova::CopyOption::OverwriteExisting);
    std::cout << "copy size = " << nova::FileSystem::size(copy) << "\n";

    const std::string moved = nova::FileSystem::join(dir, "moved.txt");
    nova::FileSystem::rename(copy, moved);
    std::cout << "moved exists = " << (nova::FileSystem::exists(moved) ? "yes" : "no") << "\n";

    // ---- listing ----
    std::cout << "list:";
    for (const std::string& p : nova::FileSystem::list(dir)) std::cout << " " << p;
    std::cout << "\n";

    // ---- path helpers ----
    std::cout << "join      = " << nova::FileSystem::join("src", "main.cpp") << "\n";
    std::cout << "fileName  = " << nova::FileSystem::fileName("src/main.cpp") << "\n";
    std::cout << "extension = " << nova::FileSystem::extension("src/main.cpp") << "\n";
    std::cout << "parent    = " << nova::FileSystem::parentPath("src/main.cpp") << "\n";
    std::cout << "tempPath  = " << nova::FileSystem::tempPath() << "\n";
    std::cout << "current   = " << nova::FileSystem::currentPath() << "\n";

    // ---- cleanup ----
    nova::FileSystem::removeAll(dir);
    std::cout << "cleaned up: " << (nova::FileSystem::exists(dir) ? "no" : "yes") << "\n";

    return 0;
}
