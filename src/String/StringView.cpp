#include <nova/String/StringView.hpp>

#include <cctype>

namespace nova {

const char* StringView::data() const { return view.data(); }
std::size_t StringView::size() const { return view.size(); }
std::size_t StringView::length() const { return view.size(); }
bool StringView::empty() const { return view.empty(); }

char StringView::at(std::size_t i) const { return view.at(i); }
char StringView::front() const { return view.empty() ? '\0' : view.front(); }
char StringView::back() const { return view.empty() ? '\0' : view.back(); }

StringView StringView::substr(std::size_t pos, std::size_t len) const
{
    // out-of-range: khaali view jo string_view ke andar hi point kare (data() null nahi)
    if (pos >= view.size()) return StringView(view.substr(view.size(), 0));
    return StringView(view.substr(pos, len));
}

StringView StringView::trim() const
{
    std::size_t b = 0;
    std::size_t e = view.size();
    while (b < e && std::isspace(static_cast<unsigned char>(view[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(view[e - 1]))) --e;
    return StringView(view.substr(b, e - b));
}

bool StringView::startsWith(std::string_view s) const
{
    return view.size() >= s.size() && view.compare(0, s.size(), s) == 0;
}

bool StringView::endsWith(std::string_view s) const
{
    return view.size() >= s.size() && view.compare(view.size() - s.size(), s.size(), s) == 0;
}

bool StringView::contains(std::string_view s) const
{
    return view.find(s) != std::string_view::npos;
}

int StringView::indexOf(std::string_view s) const
{
    const std::size_t p = view.find(s);
    return p == std::string_view::npos ? -1 : static_cast<int>(p);
}

int StringView::compare(std::string_view s) const { return view.compare(s); }
bool StringView::equals(std::string_view s) const { return view == s; }

bool StringView::equalsIgnoreCase(std::string_view s) const
{
    if (view.size() != s.size()) return false;
    for (std::size_t i = 0; i < view.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(view[i])) !=
            std::tolower(static_cast<unsigned char>(s[i]))) {
            return false;
        }
    }
    return true;
}

std::vector<StringView> StringView::split(char delim) const
{
    std::vector<StringView> out;
    if (view.empty()) return out;

    std::size_t start = 0;
    while (true) {
        const std::size_t p = view.find(delim, start);
        if (p == std::string_view::npos) {
            out.push_back(StringView(view.substr(start)));
            break;
        }
        out.push_back(StringView(view.substr(start, p - start)));
        start = p + 1;
    }
    return out;
}

std::string StringView::toString() const { return std::string(view); }

bool StringView::operator==(std::string_view s) const { return view == s; }
bool StringView::operator!=(std::string_view s) const { return view != s; }
bool StringView::operator<(std::string_view s) const { return view < s; }

} // namespace nova
