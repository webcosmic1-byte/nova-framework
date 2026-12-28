#pragma once

#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Argv — command line arguments ka parser
//
//  Usage:
//      // int main(int argc, char** argv)
//      nova::Argv args(argc, argv);
//
//      args.program();              // "myapp"
//      args.has("verbose");         // --verbose ya -v diya?
//      args.value("port", "8080");  // --port 9000 / --port=9000 / -p 9000
//      args.positional();           // jo bina flag ke hain
//      args.all();                  // saare tokens
//
//      // --flag, -f, --key=value, --key value, -k value, -- (baaki positional)
//      // flag aur option dono ek hi naam se milte hain: args.has("port")
//
//  Kuch bhi galat nahi hota — jo nahi diya wo false / default deta hai.
// ============================================================
class Argv {
public:
    Argv() = default;
    Argv(int argc, char** argv);
    explicit Argv(const std::vector<std::string>& arguments);

    const std::string& program() const { return program_; }
    const std::vector<std::string>& all() const { return tokens_; }
    const std::vector<std::string>& positional() const { return positional_; }

    bool has(const std::string& name) const;
    std::string value(const std::string& name, const std::string& fallback = "") const;
    int intValue(const std::string& name, int fallback = 0) const;

    // pehla positional jo kisi flag/option se pehle aaya (subcommand jaisa)
    std::string command() const;

    std::size_t size() const { return positional_.size(); }

private:
    void parse(const std::vector<std::string>& arguments);

    std::string program_;
    std::vector<std::string> tokens_;        // program ke bina
    std::vector<std::string> positional_;
    std::vector<std::pair<std::string, std::string>> options_;   // name -> value (value khaali ho sakti hai)
    std::vector<std::string> explicitEmpty_;                      // "--name=" se diye gaye (khaali value jaan-boojh kar)
};

} // namespace nova
