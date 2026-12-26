#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Regex — std::regex ka aasan wrapper (match groups ke saath)
//
//  Usage:
//      nova::Regex re("(\\d{4})-(\\d{2})-(\\d{2})");
//      re.matches("2026-12-25");            // poora match -> true
//      re.contains("date: 2026-12-25!");    // kahin bhi -> true
//      auto m = re.find("date: 2026-12-25!");
//      m.group(1);                          // "2026"
//      re.findAll("1-2 and 3-4").size();    // 2
//      re.replace("2026-12-25", "$3/$2/$1");// "25/12/2026"
//
//  Galat pattern -> Regex::ok() false (throw nahi hota),
//  error() me message milta hai.
// ============================================================

struct RegexMatch {
    bool matched = false;
    std::size_t position = 0;          // text me kahan se shuru
    std::size_t length = 0;            // poore match ki lambai
    std::vector<std::string> groups;   // groups[0] = poora match, phir ( ) waale

    std::size_t size() const;          // groups ki ginti
    bool empty() const;                // match nahi hua
    std::string group(std::size_t index) const;        // "" jab group na ho
    std::string operator[](std::size_t index) const;
    bool hasGroup(std::size_t index) const;
    std::string text() const;          // groups[0]
};

class Regex {
private:
    std::string pattern_;
    std::string error_;
    bool ignoreCase_ = false;
    bool valid_ = false;
    std::vector<RegexMatch> findAllImpl(const std::string& text) const;

public:
    Regex();
    explicit Regex(const std::string& pattern, bool ignoreCase = false);

    static Regex compile(const std::string& pattern, bool ignoreCase = false);
    static bool isValid(const std::string& pattern, bool ignoreCase = false);
    static std::string escape(const std::string& text);      // metacharacters ke aage backslash

    const std::string& pattern() const;
    const std::string& error() const;
    bool ok() const;                                          // pattern valid hai
    bool isIgnoreCase() const;

    bool matches(const std::string& text) const;              // poora text match ho
    bool contains(const std::string& text) const;             // kahin bhi match ho
    bool search(const std::string& text) const;               // contains ka doosra naam

    RegexMatch find(const std::string& text) const;           // pehla match (groups ke saath)
    RegexMatch match(const std::string& text) const;          // poora match (groups ke saath)
    std::vector<RegexMatch> findAll(const std::string& text) const;
    std::vector<std::string> findAllText(const std::string& text) const;
    std::vector<std::string> groups(const std::string& text) const;
    std::string group(const std::string& text, std::size_t index) const;
    std::size_t count(const std::string& text) const;

    std::string replace(const std::string& text, const std::string& replacement) const;
    std::string replaceFirst(const std::string& text, const std::string& replacement) const;
    std::vector<std::string> split(const std::string& text) const;

    // one-shot helpers
    static bool test(const std::string& pattern, const std::string& text);
    static RegexMatch firstMatch(const std::string& pattern, const std::string& text);
};

} // namespace nova
