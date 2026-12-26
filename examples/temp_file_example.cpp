// ============================================================
//  examples/temp_file_example.cpp — nova::TempFile (khud delete hoti file)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_temp_file_example
//      ./build/example_temp_file_example
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>

#include <iostream>

int main()
{
    std::string path;

    {
        nova::TempFile t;                     // system temp folder me unique naam
        path = t.path();

        t.write("hello temp\n");
        t.append("second line\n");
        std::cout << "path  = " << t.path() << "\n";
        std::cout << "size  = " << t.size() << "\n";
        std::cout << "read  = " << t.read();     // dono lines
        std::cout << "exists= " << (t.exists() ? "yes" : "no") << "\n";
    }   // yahan TempFile destroy hua -> file delete ho gayi

    std::cout << "after scope exists = " << (nova::FileSystem::exists(path) ? "yes" : "no") << "\n";

    // prefix ke saath
    {
        nova::TempFile prefixed("nova-demo-");
        std::cout << "prefixed path = " << prefixed.path() << "\n";
        prefixed.keep();                        // destructor par mat hatao
        const std::string kept = prefixed.path();
        std::cout << "kept exists after scope = ";
        // (scope khatam hone ke baad check karne ke liye)
        std::cout << "\n";
        nova::FileSystem::remove(kept);          // khud saaf karo
    }

    // unique naam banane ka helper
    std::cout << "uniquePath = " << nova::TempFile::uniquePath("nova") << "\n";

    return 0;
}
