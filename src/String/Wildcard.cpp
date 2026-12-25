#include <nova/String/Wildcard.hpp>

#include <cctype>

namespace nova {
namespace {

bool sameChar(char a, char b, bool ignoreCase)
{
    if (!ignoreCase) return a == b;
    return std::tolower(static_cast<unsigned char>(a)) ==
           std::tolower(static_cast<unsigned char>(b));
}

// Iterative glob match: '*' = any run of characters, '?' = one character.
bool globMatch(const std::string& p, const std::string& t, bool ignoreCase)
{
    std::size_t i = 0;                          // position in pattern
    std::size_t j = 0;                          // position in text
    std::size_t star = std::string::npos;       // last '*' seen
    std::size_t mark = 0;                       // text position at that '*'

    while (j < t.size()) {
        if (i < p.size() && (p[i] == '?' || sameChar(p[i], t[j], ignoreCase))) {
            ++i;
            ++j;
        } else if (i < p.size() && p[i] == '*') {
            star = i++;
            mark = j;
        } else if (star != std::string::npos) {
            i = star + 1;
            j = ++mark;
        } else {
            return false;
        }
    }
    while (i < p.size() && p[i] == '*') ++i;
    return i == p.size();
}

} // namespace

Wildcard& Wildcard::set(const std::string& p)
{
    pattern = p;
    return *this;
}

bool Wildcard::matches(const std::string& text) const
{
    return globMatch(pattern, text, false);
}

bool Wildcard::matchesIgnoreCase(const std::string& text) const
{
    return globMatch(pattern, text, true);
}

bool Wildcard::match(const std::string& pattern, const std::string& text)
{
    return globMatch(pattern, text, false);
}

bool Wildcard::matchIgnoreCase(const std::string& pattern, const std::string& text)
{
    return globMatch(pattern, text, true);
}

} // namespace nova
