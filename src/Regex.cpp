// ============================================================
//  nova::Regex — implementation
// ============================================================

#include <nova/Regex.hpp>

#include <regex>

namespace nova {

namespace {

std::regex buildRegex(const std::string& pattern, bool ignoreCase, bool& ok, std::string& error)
{
    try {
        auto flags = std::regex_constants::ECMAScript;
        if (ignoreCase) flags |= std::regex_constants::icase;
        ok = true;
        return std::regex(pattern, flags);
    } catch (const std::regex_error& e) {
        ok = false;
        error = e.what();
        return std::regex();
    }
}

} // namespace

// ============================================================
//  RegexMatch
// ============================================================

std::size_t RegexMatch::size() const
{
    return groups.size();
}

bool RegexMatch::empty() const
{
    return !matched;
}

std::string RegexMatch::group(std::size_t index) const
{
    return index < groups.size() ? groups[index] : "";
}

std::string RegexMatch::operator[](std::size_t index) const
{
    return group(index);
}

bool RegexMatch::hasGroup(std::size_t index) const
{
    return index < groups.size();
}

std::string RegexMatch::text() const
{
    return group(0);
}

// ============================================================
//  Regex
// ============================================================

Regex::Regex() : valid_(false) {}

Regex::Regex(const std::string& pattern, bool ignoreCase) : pattern_(pattern), ignoreCase_(ignoreCase)
{
    bool ok = false;
    std::string error;
    buildRegex(pattern_, ignoreCase_, ok, error);
    valid_ = ok;
    error_ = error;
}

Regex Regex::compile(const std::string& pattern, bool ignoreCase)
{
    return Regex(pattern, ignoreCase);
}

bool Regex::isValid(const std::string& pattern, bool ignoreCase)
{
    bool ok = false;
    std::string error;
    buildRegex(pattern, ignoreCase, ok, error);
    return ok;
}

std::string Regex::escape(const std::string& text)
{
    static const std::string special = R"(\^$.|?*+()[]{})";
    std::string out;
    out.reserve(text.size() * 2);
    for (char c : text) {
        if (special.find(c) != std::string::npos) out += '\\';
        out += c;
    }
    return out;
}

const std::string& Regex::pattern() const
{
    return pattern_;
}

const std::string& Regex::error() const
{
    return error_;
}

bool Regex::ok() const
{
    return valid_;
}

bool Regex::isIgnoreCase() const
{
    return ignoreCase_;
}

bool Regex::matches(const std::string& text) const
{
    if (!valid_) return false;
    bool ok = false;
    std::string error;
    const std::regex re = buildRegex(pattern_, ignoreCase_, ok, error);
    if (!ok) return false;
    // libc++/libstdc++ match ke dauraan regex_error throw kar sakte hain (complexity limit)
    try {
        return std::regex_match(text, re);
    } catch (const std::regex_error&) {
        return false;
    }
}

bool Regex::contains(const std::string& text) const
{
    if (!valid_) return false;
    bool ok = false;
    std::string error;
    const std::regex re = buildRegex(pattern_, ignoreCase_, ok, error);
    if (!ok) return false;
    try {
        return std::regex_search(text, re);
    } catch (const std::regex_error&) {
        return false;
    }
}

bool Regex::search(const std::string& text) const
{
    return contains(text);
}

RegexMatch Regex::find(const std::string& text) const
{
    RegexMatch out;
    if (!valid_) return out;
    bool ok = false;
    std::string error;
    const std::regex re = buildRegex(pattern_, ignoreCase_, ok, error);
    if (!ok) return out;
    std::smatch result;
    try {
        if (!std::regex_search(text, result, re)) return out;
    } catch (const std::regex_error&) {
        return out;
    }
    out.matched = true;
    out.position = static_cast<std::size_t>(result.position(0));
    out.length = static_cast<std::size_t>(result.length(0));
    for (const auto& group : result) out.groups.emplace_back(group.str());
    return out;
}

RegexMatch Regex::match(const std::string& text) const
{
    RegexMatch out;
    if (!valid_) return out;
    bool ok = false;
    std::string error;
    const std::regex re = buildRegex(pattern_, ignoreCase_, ok, error);
    if (!ok) return out;
    std::smatch result;
    try {
        if (!std::regex_match(text, result, re)) return out;
    } catch (const std::regex_error&) {
        return out;
    }
    out.matched = true;
    out.position = 0;
    out.length = text.size();
    for (const auto& group : result) out.groups.emplace_back(group.str());
    return out;
}

std::vector<RegexMatch> Regex::findAllImpl(const std::string& text) const
{
    std::vector<RegexMatch> out;
    if (!valid_) return out;
    bool ok = false;
    std::string error;
    const std::regex re = buildRegex(pattern_, ignoreCase_, ok, error);
    if (!ok) return out;
    try {
        auto begin = std::sregex_iterator(text.begin(), text.end(), re);
        auto end = std::sregex_iterator();
        for (auto it = begin; it != end; ++it) {
            RegexMatch m;
            m.matched = true;
            m.position = static_cast<std::size_t>((*it).position(0));
            m.length = static_cast<std::size_t>((*it).length(0));
            for (const auto& group : *it) m.groups.emplace_back(group.str());
            out.push_back(std::move(m));
        }
    } catch (const std::regex_error&) {
        return out;
    }
    return out;
}

std::vector<RegexMatch> Regex::findAll(const std::string& text) const
{
    return findAllImpl(text);
}

std::vector<std::string> Regex::findAllText(const std::string& text) const
{
    std::vector<std::string> out;
    for (const auto& m : findAllImpl(text)) out.push_back(m.text());
    return out;
}

std::vector<std::string> Regex::groups(const std::string& text) const
{
    const RegexMatch m = find(text);
    return m.matched ? m.groups : std::vector<std::string>{};
}

std::string Regex::group(const std::string& text, std::size_t index) const
{
    return find(text).group(index);
}

std::size_t Regex::count(const std::string& text) const
{
    return findAllImpl(text).size();
}

std::string Regex::replace(const std::string& text, const std::string& replacement) const
{
    if (!valid_) return text;
    bool ok = false;
    std::string error;
    const std::regex re = buildRegex(pattern_, ignoreCase_, ok, error);
    if (!ok) return text;
    try {
        return std::regex_replace(text, re, replacement);
    } catch (const std::regex_error&) {
        return text;
    }
}

std::string Regex::replaceFirst(const std::string& text, const std::string& replacement) const
{
    if (!valid_) return text;
    bool ok = false;
    std::string error;
    const std::regex re = buildRegex(pattern_, ignoreCase_, ok, error);
    if (!ok) return text;
    try {
        return std::regex_replace(text, re, replacement, std::regex_constants::format_first_only);
    } catch (const std::regex_error&) {
        return text;
    }
}

std::vector<std::string> Regex::split(const std::string& text) const
{
    std::vector<std::string> out;
    if (!valid_) {
        out.push_back(text);
        return out;
    }
    bool ok = false;
    std::string error;
    const std::regex re = buildRegex(pattern_, ignoreCase_, ok, error);
    if (!ok) {
        out.push_back(text);
        return out;
    }
    // manual walk: trailing field bhi mile (pehle "a," -> {"a"} tha, ab {"a", ""})
    std::size_t pos = 0;
    try {
        std::sregex_iterator it(text.begin(), text.end(), re);
        const std::sregex_iterator end;
        for (; it != end; ++it) {
            const std::size_t at = static_cast<std::size_t>(it->position(0));
            out.emplace_back(text.substr(pos, at - pos));
            pos = at + static_cast<std::size_t>(it->length(0));
        }
    } catch (const std::regex_error&) {
        out.clear();
        out.push_back(text);
        return out;
    }
    out.emplace_back(text.substr(pos));
    return out;
}

// ---- one-shot ----

bool Regex::test(const std::string& pattern, const std::string& text)
{
    return Regex(pattern).contains(text);
}

RegexMatch Regex::firstMatch(const std::string& pattern, const std::string& text)
{
    return Regex(pattern).find(text);
}

} // namespace nova
