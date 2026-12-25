#include <nova/String/Slug.hpp>

#include <cctype>

namespace nova {

std::string Slug::make(const std::string& text, char separator)
{
    std::string out;
    bool pendingSeparator = false;

    for (char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c)) {
            if (pendingSeparator && !out.empty()) out += separator;
            pendingSeparator = false;
            out += static_cast<char>(std::tolower(c));
        } else {
            pendingSeparator = true;
        }
    }
    return out;
}

Slug::Slug(const std::string& text, char separator) : value(make(text, separator)) {}

Slug& Slug::set(const std::string& text, char separator)
{
    value = make(text, separator);
    return *this;
}

std::string Slug::toString() const { return value; }

} // namespace nova
