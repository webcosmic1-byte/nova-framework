#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::Ini — INI file parser / writer
//
//  Usage:
//      nova::Ini ini = nova::Ini::parse(R"(
//          [server]
//          host = 127.0.0.1
//          port = 8080
//
//          [db]
//          name = nova
//      )");
//
//      ini.get("server", "port");          // "8080"
//      ini.get("server", "missing", "x");  // "x"
//      ini.has("db", "name");              // true
//      ini.sections();                     // {"server", "db"}
//      ini.keys("server");                 // {"host", "port"}
//      ini.set("server", "port", "9090");
//      ini.dump();                         // wapas INI text
//      ini.save("config.ini");
//
//  - comments: ';' ya '#' (line ke shuru me ya value ke baad)
//  - section se pehle wali keys "" (default) section me jaati hain
//  - value ko "..." ya '...' me quote kiya ho to quotes hata diye jaate hain
//  - galat line (jaise bina '=' ki) -> nova::FormatError
// ============================================================
class Ini {
public:
    using Entry = std::pair<std::string, std::string>;

    static Ini parse(std::string_view text);
    static Ini parseFile(const std::string& path);     // galat file -> FormatError

    bool has(std::string_view section, std::string_view key) const;
    std::string get(std::string_view section, std::string_view key,
                    const std::string& fallback = "") const;

    void set(std::string_view section, std::string_view key, const std::string& value);
    bool remove(std::string_view section, std::string_view key);

    bool hasSection(std::string_view section) const;
    std::vector<std::string> sections() const;
    std::vector<std::string> keys(std::string_view section) const;
    std::vector<Entry> entries(std::string_view section) const;

    std::string dump() const;
    bool save(const std::string& path) const;

private:
    struct Section {
        std::string name;
        std::vector<Entry> entries;
    };

    std::vector<Section> sections_;

    Section* find(std::string_view name);
    const Section* find(std::string_view name) const;
};

} // namespace nova
