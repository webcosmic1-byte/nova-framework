#include <nova/String/Path.hpp>

namespace nova {

Path& Path::set(const std::string& p)
{
    value = p;
    return *this;
}

Path& Path::reset()
{
    value.clear();
    return *this;
}

Path& Path::append(const std::string& part)
{
    if (part.empty()) return *this;
    if (value.empty()) {
        value = part;
        return *this;
    }
    if (value.back() != '/') value += '/';
    value += (part.front() == '/') ? part.substr(1) : part;
    return *this;
}

Path& Path::normalizeSlashes()
{
    for (char& c : value) {
        if (c == '\\') c = '/';
    }
    return *this;
}

Path& Path::normalize()
{
    normalizeSlashes();

    const bool absolute = !value.empty() && value.front() == '/';
    std::vector<std::string> parts;

    std::size_t i = 0;
    while (i <= value.size()) {
        std::size_t j = value.find('/', i);
        if (j == std::string::npos) j = value.size();

        const std::string part = value.substr(i, j - i);
        if (part.empty() || part == ".") {
            // skip
        } else if (part == "..") {
            if (!parts.empty() && parts.back() != "..") parts.pop_back();
            else if (!absolute) parts.push_back("..");
        } else {
            parts.push_back(part);
        }

        if (j == value.size()) break;
        i = j + 1;
    }

    std::string out;
    if (absolute) out = "/";
    for (std::size_t k = 0; k < parts.size(); ++k) {
        if (k > 0) out += '/';
        out += parts[k];
    }
    if (out.empty() && !absolute && !value.empty()) out = ".";
    value = out;
    return *this;
}

Path& Path::parent()
{
    std::string s = value;
    while (s.size() > 1 && s.back() == '/') s.pop_back();

    const std::size_t p = s.rfind('/');
    if (p == std::string::npos) {
        value.clear();
    } else if (p == 0) {
        value = "/";
    } else {
        value = s.substr(0, p);
    }
    return *this;
}

Path& Path::fileName()
{
    const std::size_t p = value.rfind('/');
    if (p != std::string::npos) value = value.substr(p + 1);
    return *this;
}

Path& Path::stem()
{
    fileName();
    const std::size_t dot = value.rfind('.');
    if (dot != std::string::npos && dot != 0) value.resize(dot);
    return *this;
}

Path& Path::extension()
{
    const std::string name = [this] {
        const std::size_t p = value.rfind('/');
        return p == std::string::npos ? value : value.substr(p + 1);
    }();

    const std::size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0) value.clear();
    else value = name.substr(dot);
    return *this;
}

Path& Path::withExtension(const std::string& ext)
{
    stripExtension();
    if (!ext.empty()) {
        if (ext.front() == '.') value += ext;
        else value += '.' + ext;
    }
    return *this;
}

Path& Path::stripExtension()
{
    const std::size_t slash = value.rfind('/');
    const std::size_t dot = value.rfind('.');
    if (dot != std::string::npos && dot != 0 &&
        (slash == std::string::npos || slash < dot) &&
        !(dot == slash + 1)) {
        value.resize(dot);
    }
    return *this;
}

bool Path::isAbsolute() const
{
    if (value.empty()) return false;
    if (value.front() == '/' || value.front() == '\\') return true;
    return value.size() >= 2 && value[1] == ':';      // C:\ or C:/
}

bool Path::isRelative() const { return !isAbsolute(); }

bool Path::hasExtension() const
{
    const std::size_t slash = value.rfind('/');
    const std::size_t dot = value.rfind('.');
    if (dot == std::string::npos) return false;
    if (slash != std::string::npos && dot < slash) return false;
    if (dot == 0 || dot == slash + 1) return false;   // ".gitignore" has no extension
    return true;
}

std::vector<std::string> Path::components() const
{
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i <= value.size()) {
        std::size_t j = value.find('/', i);
        if (j == std::string::npos) j = value.size();
        const std::string part = value.substr(i, j - i);
        if (!part.empty() && part != ".") out.push_back(part);
        if (j == value.size()) break;
        i = j + 1;
    }
    return out;
}

std::size_t Path::size() const { return value.size(); }
bool Path::empty() const { return value.empty(); }
std::string Path::toString() const { return value; }

Path Path::join(const std::string& a, const std::string& b)
{
    Path p(a);
    p.append(b);
    return p;
}

} // namespace nova
