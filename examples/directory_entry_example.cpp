// ============================================================
//  examples/directory_entry_example.cpp — nova::DirectoryEntry
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_directory_entry_example
//      ./build/example_directory_entry_example
// ============================================================

#include <nova/File/Directory.hpp>
#include <nova/File/DirectoryEntry.hpp>
#include <nova/File/FileSystem.hpp>

#include <iostream>

int main()
{
    const std::string root = "nova_entry_example";
    nova::FileSystem::removeAll(root);
    nova::FileSystem::createDirectories(root);
    nova::FileSystem::writeAll(root + "/main.cpp", "int main() { return 0; }\n");

    // ek entry ka path se
    nova::DirectoryEntry e(root + "/main.cpp");
    std::cout << "name       = " << e.name() << "\n";         // "main.cpp"
    std::cout << "stem       = " << e.stem() << "\n";         // "main"
    std::cout << "extension  = " << e.extension() << "\n";    // ".cpp"
    std::cout << "parentPath = " << e.parentPath() << "\n";
    std::cout << "exists     = " << (e.exists() ? "yes" : "no") << "\n";
    std::cout << "isRegular  = " << (e.isRegularFile() ? "yes" : "no") << "\n";
    std::cout << "isDirectory= " << (e.isDirectory() ? "yes" : "no") << "\n";
    std::cout << "size       = " << e.size() << "\n";

    // folder ke andar se entries
    nova::Directory d(root);
    for (const nova::DirectoryEntry& entry : d.entryObjects()) {
        std::cout << "entry: " << entry.name() << " (" << entry.extension() << ")\n";
    }

    // status bhi milta hai
    std::cout << "type = " << e.status().typeName() << "\n";

    nova::FileSystem::removeAll(root);
    return 0;
}
