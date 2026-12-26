// ============================================================
//  examples/json_file_example.cpp — nova::JsonFile (read / write JSON file)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_json_file_example
//      ./build/example_json_file_example
// ============================================================

#include <nova/Json/JsonFile.hpp>

#include <iostream>
#include <string>

int main()
{
    const std::string path = "nova_json_file_example.json";

    // ---- likhna ----
    const nova::Json cfg = nova::Json::object({
        {"name", "nova"},
        {"port", 8080},
        {"features", nova::Json::array({"http", "json"})}
    });
    nova::JsonFile::write(path, cfg, 2);              // 2 = indent
    std::cout << "wrote " << path << "\n";

    // ---- padhna ----
    const nova::Json loaded = nova::JsonFile::read(path);
    std::cout << "name = " << loaded["name"].asString() << "\n";
    std::cout << "port = " << loaded["port"].toInt() << "\n";
    std::cout << "json = " << loaded.dump() << "\n";

    // ---- bina throw kiye: tryRead / tryWrite ----
    nova::Json out;
    const bool ok = nova::JsonFile::tryRead(path, out);
    std::cout << "tryRead  = " << (ok ? "ok" : "fail") << "\n";
    std::cout << "tryWrite = " << (nova::JsonFile::tryWrite(path, out, 4) ? "ok" : "fail") << "\n";

    // ---- error: file nahi mili ----
    try {
        nova::JsonFile::read("does_not_exist.json");
    } catch (const nova::JsonError& e) {
        std::cout << "missing file error: " << e.what() << "\n";
    }

    return 0;
}
