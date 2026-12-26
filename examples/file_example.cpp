// ============================================================
//  examples/file_example.cpp — nova::File (read / write / seek)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_file_example
//      ./build/example_file_example
// ============================================================

#include <nova/File/File.hpp>

#include <iostream>
#include <string>

int main()
{
    const std::string path = "nova_file_example.txt";

    // ---- likhna: Write | Truncate = nayi file / purani khali ----
    {
        nova::File f(path, nova::OpenMode::Write | nova::OpenMode::Truncate);
        if (!f.isOpen()) {
            std::cout << "open failed: " << path << "\n";
            return 1;
        }
        f.writeLine("line one");
        f.writeLine("line two");
        f.write("no newline here");
        f.close();
    }

    // ---- padhna ----
    {
        nova::File r(path);                 // default mode: Read
        std::cout << "size = " << r.size() << "\n";
        std::cout << "line = " << r.readLine() << "\n";     // "line one"
        std::cout << "line = " << r.readLine() << "\n";     // "line two"
        std::cout << "rest = " << r.readAll() << "\n";      // "no newline here"
    }

    // ---- saari lines ek saath ----
    {
        nova::File r(path);
        const std::vector<std::string> lines = r.lines();
        std::cout << "lines count = " << lines.size() << "\n";
        for (const std::string& l : lines) std::cout << "  | " << l << "\n";
    }

    // ---- seek / tell ----
    {
        nova::File r(path);
        r.seek(5, nova::SeekFrom::Begin);
        std::cout << "tell = " << r.tell() << " read = " << r.read(3) << "\n";
        r.rewind();
        std::cout << "first char = " << r.readChar() << "\n";
    }

    // ---- append ----
    {
        nova::File a(path, nova::OpenMode::Append);
        a.writeLine("");
        a.writeLine("added later");
        a.close();
    }

    // ---- bytes ----
    {
        nova::File r(path);
        const std::vector<std::uint8_t> bytes = r.readAllBytes();
        std::cout << "bytes = " << bytes.size() << "\n";
    }

    return 0;
}
