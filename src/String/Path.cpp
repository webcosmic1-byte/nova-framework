#include <nova/String/Path.hpp>

namespace nova {
namespace {

// Copy of s with every '\' turned into '/'.
std::string forwardSlashes(const std::string& s)
{
    std::string out = s;
    for (char& c : out) {
        if (c == '\\') c = '/';
    }
    return out;
}

// Text after the last '/' (the whole path when there is no '/').
std::string namePart(const std::string& p)
{
    const std::size_t slash = p.rfind('/');
    return slash == std::string::npos ? p : p.substr(slash + 1);
}

// Position of the extension dot inside the file name; npos when there is none.
//   "main.cpp"   -> dot at 4
//   "Makefile"   -> npos
//   ".gitignore" -> npos  (leading dot is not an extension)
//   "a.b/c"      -> npos  (dot belongs to a folder, not the file)
std::size_t extensionDot(const std::string& p)
{
    const std::size_t slash = p.rfind('/');
    const std::size_t dot = p.rfind('.');
    if (dot == std::string::npos) return std::string::npos;
    if (slash != std::string::npos && dot < slash) return std::string::npos;
    if (dot == 0) return std::string::npos;
    if (slash != std::string::npos && dot == slash + 1) return std::string::npos;

    // "." and ".." are folder names, not extensions
    bool onlyDots = true;
    for (std::size_t i = (slash == std::string::npos ? 0 : slash + 1); i < p.size(); ++i) {
        if (p[i] != '.') {
            onlyDots = false;
            break;
        }
    }
    if (onlyDots) return std::string::npos;

    return dot;
}

} // namespace

// ---- constructor: '\' is fixed once, on the way in ----
Path::Path(const std::string& p) : value(forwardSlashes(p)) {}
Path::Path(const char* p) : value(p ? forwardSlashes(p) : std::string()) {}

Path& Path::set(const std::string& p)
{
    value = forwardSlashes(p);
    return *this;
}

Path& Path::reset()
{
    value.clear();
    return *this;
}

Path& Path::append(const std::string& part)
{
    const std::string clean = forwardSlashes(part);
    if (clean.empty()) return *this;
    if (value.empty()) {
        value = clean;
        return *this;
    }
    if (value.back() != '/') value += '/';
    value += (clean.front() == '/') ? clean.substr(1) : clean;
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

    // Prefix is "/" for a unix root, "C:/" for an absolute drive path and
    // "C:" for a drive-relative path (C:main.cpp). The prefix is kept as it is,
    // so "C:/" stays absolute after normalizing.
    std::string prefix;
    std::size_t i = 0;

    if (!value.empty() && value.front() == '/') {
        prefix = "/";
        i = 1;
    } else if (value.size() >= 2 && value[1] == ':') {
        if (value.size() >= 3 && value[2] == '/') {
            prefix = value.substr(0, 3);   // "C:/"
            i = 3;
        } else {
            prefix = value.substr(0, 2);   // "C:" (drive-relative)
            i = 2;
        }
    }

    const bool absolute = !prefix.empty() && prefix.back() == '/';
    std::vector<std::string> parts;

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

    std::string out = prefix;
    for (std::size_t k = 0; k < parts.size(); ++k) {
        if (k > 0) out += '/';
        out += parts[k];
    }
    if (out.empty() && !value.empty()) out = ".";
    value = out;
    return *this;
}

Path& Path::withExtension(const std::string& ext)
{
    stripExtension();
    if (!ext.empty()) {
        value += (ext.front() == '.') ? ext : '.' + ext;
    }
    return *this;
}

Path& Path::stripExtension()
{
    const std::size_t dot = extensionDot(value);
    if (dot != std::string::npos) value.resize(dot);
    return *this;
}

// ---- asking: these only read, the path stays the same ----

std::string Path::fileName() const
{
    return namePart(value);
}

std::string Path::stem() const
{
    std::string name = namePart(value);
    const std::size_t dot = extensionDot(value);
    if (dot != std::string::npos) {
        const std::size_t slash = value.rfind('/');
        const std::size_t nameStart = (slash == std::string::npos) ? 0 : slash + 1;
        name.resize(dot - nameStart);
    }
    return name;
}

std::string Path::extension() const
{
    const std::size_t dot = extensionDot(value);
    return dot == std::string::npos ? std::string() : value.substr(dot);
}

Path Path::parent() const
{
    std::string s = value;
    bool hadTrailingSlash = false;
    while (s.size() > 1 && s.back() == '/') {
        s.pop_back();
        hadTrailingSlash = true;
    }

    // "C:/" ka parent drive root hi hai — pehle trailing slash katne ke baad "C:"
    // ban jata tha aur rfind('/') fail hone par khaali Path() laut aata tha.
    if (hadTrailingSlash && s.size() == 2 && s[1] == ':') return Path(s + "/");

    const std::size_t p = s.rfind('/');
    if (p == std::string::npos) return Path();
    if (p == 0) return Path("/");

    std::string dir = s.substr(0, p);
    if (dir.size() == 2 && dir[1] == ':') return Path(dir + "/");   // "C:/a" -> "C:/"
    while (dir.size() > 1 && dir.back() == '/') dir.pop_back();     // "a//b" -> "a"
    return Path(dir);
}

bool Path::isAbsolute() const
{
    if (value.empty()) return false;
    if (value.front() == '/') return true;
    // "C:/main.cpp" is absolute, "C:main.cpp" is NOT (it is relative to
    // the current folder of drive C). The third character must be a slash.
    return value.size() >= 3 && value[1] == ':' && (value[2] == '/' || value[2] == '\\');
}

bool Path::isRelative() const { return !isAbsolute(); }

bool Path::hasExtension() const { return extensionDot(value) != std::string::npos; }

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
