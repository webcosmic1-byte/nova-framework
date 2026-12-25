#include <nova/Json/JsonPointer.hpp>

#include <nova/Json/JsonError.hpp>

namespace nova {
namespace {

std::string encodeToken(const std::string& token)
{
    std::string out;
    out.reserve(token.size());
    for (char c : token) {
        if (c == '~') out += "~0";
        else if (c == '/') out += "~1";
        else out += c;
    }
    return out;
}

std::string decodeToken(const std::string& token)
{
    std::string out;
    out.reserve(token.size());
    for (std::size_t i = 0; i < token.size(); ++i) {
        if (token[i] == '~') {
            if (i + 1 >= token.size())
                throw JsonPointerError("nova::JsonPointer: '~' must be followed by 0 or 1");
            const char next = token[i + 1];
            if (next == '0') out += '~';
            else if (next == '1') out += '/';
            else throw JsonPointerError("nova::JsonPointer: '~' must be followed by 0 or 1");
            ++i;
            continue;
        }
        out += token[i];
    }
    return out;
}

} // namespace

JsonPointer::JsonPointer(const std::string& pointer)
{
    if (pointer.empty()) {
        text.clear();
        return;
    }
    if (pointer.front() != '/')
        throw JsonPointerError("nova::JsonPointer: a pointer must be empty or start with '/'");

    for (std::size_t i = 0; i < pointer.size(); ++i) {
        if (pointer[i] == '~') {
            if (i + 1 >= pointer.size() || (pointer[i + 1] != '0' && pointer[i + 1] != '1'))
                throw JsonPointerError("nova::JsonPointer: '~' must be followed by 0 or 1");
            ++i;
        }
    }
    text = pointer;
}

std::vector<std::string> JsonPointer::tokens() const
{
    std::vector<std::string> out;
    if (text.empty()) return out;

    std::size_t i = 1;   // skip the leading '/'
    while (true) {
        std::size_t j = text.find('/', i);
        if (j == std::string::npos) j = text.size();
        out.push_back(decodeToken(text.substr(i, j - i)));
        if (j == text.size()) break;
        i = j + 1;
    }
    return out;
}

std::size_t JsonPointer::size() const
{
    return tokens().size();
}

JsonPointer JsonPointer::back() const
{
    if (text.empty())
        throw JsonPointerError("nova::JsonPointer: the root pointer has no parent");
    const std::size_t p = text.rfind('/');
    return JsonPointer(text.substr(0, p));     // p == 0 -> ""
}

JsonPointer JsonPointer::pushBack(const std::string& token) const
{
    return JsonPointer(text + "/" + encodeToken(token));
}

} // namespace nova
