// ============================================================
//  examples/directory_iterator_example.cpp — nova::DirectoryIterator
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_directory_iterator_example
//      ./build/example_directory_iterator_example
// ============================================================

#include <nova/File/DirectoryIterator.hpp>
#include <nova/File/FileSystem.hpp>

#include <iostream>

int main()
{
    const std::string root = "nova_iter_example";
    nova::FileSystem::removeAll(root);
    nova::FileSystem::createDirectories(root + "/sub");
    nova::FileSystem::writeAll(root + "/one.txt", "1");
    nova::FileSystem::writeAll(root + "/sub/two.txt", "2");

    // cursor style: hasNext() / next()
    nova::DirectoryIterator it(root, false);        // false = sirf direct entries
    std::cout << "direct entries (" << it.size() << "):\n";
    while (it.hasNext()) {
        std::cout << "  " << it.next() << "\n";
    }
    std::cout << "remaining after loop = " << it.remaining() << "\n";

    // recursive = true: andar tak
    std::cout << "recursive:\n";
    for (const std::string& p : nova::DirectoryIterator(root, true)) {
        std::cout << "  " << p << "\n";
    }

    // position / reset
    nova::DirectoryIterator it2(root, false);
    it2.next();
    std::cout << "position = " << it2.position() << "\n";
    it2.reset();
    std::cout << "after reset position = " << it2.position() << "\n";

    nova::FileSystem::removeAll(root);
    return 0;
}
