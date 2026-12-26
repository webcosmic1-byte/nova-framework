// ============================================================
//  examples/file_status_example.cpp — nova::FileStatus (metadata)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_file_status_example
//      ./build/example_file_status_example
// ============================================================

#include <nova/File/FileStatus.hpp>
#include <nova/File/FileSystem.hpp>

#include <iostream>

int main()
{
    const std::string root = "nova_status_example";
    const std::string file = root + "/data.txt";
    nova::FileSystem::removeAll(root);
    nova::FileSystem::createDirectories(root);
    nova::FileSystem::writeAll(file, "hello nova");

    // FileSystem::status(path) se
    const nova::FileStatus st = nova::FileSystem::status(file);
    std::cout << "exists       = " << (st.exists() ? "yes" : "no") << "\n";
    std::cout << "type         = " << st.typeName() << "\n";        // "regular"
    std::cout << "isRegularFile= " << (st.isRegularFile() ? "yes" : "no") << "\n";
    std::cout << "isDirectory  = " << (st.isDirectory() ? "yes" : "no") << "\n";
    std::cout << "size         = " << st.size() << "\n";
    std::cout << "permissions  = " << st.permissionsText() << "\n"; // "rw-r--r--"
    std::cout << "lastWrite    = " << st.lastWriteTimeText() << "\n";
    std::cout << "lastAccess   = " << st.lastAccessTimeText() << "\n";
    std::cout << "mtime(epoch) = " << st.lastWriteTime() << "\n";

    // folder bhi status deta hai
    const nova::FileStatus dirSt = nova::FileSystem::status(root);
    std::cout << "folder type  = " << dirSt.typeName() << " (isDirectory=" << (dirSt.isDirectory() ? "yes" : "no") << ")\n";

    // na mile to exists() false
    const nova::FileStatus missing = nova::FileSystem::status(root + "/nope.txt");
    std::cout << "missing exists = " << (missing.exists() ? "yes" : "no") << "\n";

    nova::FileSystem::removeAll(root);
    return 0;
}
