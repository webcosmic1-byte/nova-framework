// ============================================================
//  nova::Version — implementation (semver 2.0.0)
// ============================================================

#include <nova/Version.hpp>

#include <cctype>
#include <cstdlib>
#include <istream>
#include <limits>
#include <ostream>

namespace nova {

namespace {

bool isDigitChar(char c)
{
    return c >= '0' && c <= '9';
}

bool isIdentifierChar(char c)
{
    return isDigitChar(c)
        || (c >= 'a' && c <= 'z')
        || (c >= 'A' && c <= 'Z')
        || c == '-';
}

// A numeric identifier (sirf digits). Leading zero allowed only for "0"
// and only when the caller allows it (build metadata me allowed hai).
bool isNumericIdentifier(const std::string& text)
{
    if (text.empty()) return false;
    for (char c : text) {
        if (!isDigitChar(c)) return false;
    }
    return true;
}

// Do numeric identifiers ko value ke hisaab se compare karo (decimal string
// se — pehle long long me daalte the to 18 digit se aage sab 1e18 ban jate the).
int compareNumericIdentifiers(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    if (a == b) return 0;
    return a < b ? -1 : 1;
}

// dot se alag kiye identifiers: koi khali nahi, har char valid.
bool splitIdentifiers(const std::string& text, bool prerelease, std::vector<std::string>& out)
{
    out.clear();
    if (text.empty()) return false;

    std::size_t start = 0;
    while (true) {
        const std::size_t dot = text.find('.', start);
        const std::string part = (dot == std::string::npos)
                                     ? text.substr(start)
                                     : text.substr(start, dot - start);
        if (part.empty()) return false;
        for (char c : part) {
            if (!isIdentifierChar(c)) return false;
        }
        if (prerelease) {
            // numeric identifier me leading zero nahi (semver 2.0.0 rule 9)
            bool allDigits = true;
            for (char c : part) {
                if (!isDigitChar(c)) {
                    allDigits = false;
                    break;
                }
            }
            if (allDigits && part.size() > 1 && part[0] == '0') return false;
        }
        out.push_back(part);
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return true;
}

// "1.2.3" -> major/minor/patch. Leading zero, missing part, non-digit = false.
bool parseCoreText(const std::string& text, int& major, int& minor, int& patch)
{
    const std::size_t d1 = text.find('.');
    if (d1 == std::string::npos) return false;
    const std::size_t d2 = text.find('.', d1 + 1);
    if (d2 == std::string::npos) return false;
    if (text.find('.', d2 + 1) != std::string::npos) return false;

    const std::string parts[3] = {
        text.substr(0, d1),
        text.substr(d1 + 1, d2 - d1 - 1),
        text.substr(d2 + 1)
    };
    int values[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
        const std::string& part = parts[i];
        if (part.empty()) return false;
        for (char c : part) {
            if (!isDigitChar(c)) return false;
        }
        if (part.size() > 1 && part[0] == '0') return false;   // "01" allowed nahi
        // SemVer me koi bhi size ka number chalega; int me fit hona chahiye
        // (pehle 9 digit se aage reject hota tha -> "1000000000.0.0" invalid)
        long long value = 0;
        for (char c : part) {
            value = value * 10 + (c - '0');
            if (value > 2147483647LL) return false;
        }
        values[i] = static_cast<int>(value);
    }
    major = values[0];
    minor = values[1];
    patch = values[2];
    return true;
}

// poora version text parse karo: 1.2.3[-pre][+build]
bool parseFull(const std::string& text, int& major, int& minor, int& patch,
               std::vector<std::string>& prerelease, std::vector<std::string>& build)
{
    prerelease.clear();
    build.clear();

    std::string rest = text;
    const std::size_t plus = rest.find('+');
    if (plus != std::string::npos) {
        const std::string buildText = rest.substr(plus + 1);
        rest = rest.substr(0, plus);
        if (!splitIdentifiers(buildText, false, build)) return false;
    }
    const std::size_t dash = rest.find('-');
    if (dash != std::string::npos) {
        const std::string preText = rest.substr(dash + 1);
        rest = rest.substr(0, dash);
        if (!splitIdentifiers(preText, true, prerelease)) return false;
    }
    return parseCoreText(rest, major, minor, patch);
}

std::string joinIdentifiers(const std::vector<std::string>& ids)
{
    std::string out;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (i > 0) out += '.';
        out += ids[i];
    }
    return out;
}

// semver 2.0.0 section 11: prerelease identifiers ka comparison
int comparePrerelease(const std::vector<std::string>& a, const std::vector<std::string>& b)
{
    // koi prerelease nahi = zyada precedence
    if (a.empty() && b.empty()) return 0;
    if (a.empty()) return 1;
    if (b.empty()) return -1;

    const std::size_t count = a.size() < b.size() ? a.size() : b.size();
    for (std::size_t i = 0; i < count; ++i) {
        const bool aNum = isNumericIdentifier(a[i]);
        const bool bNum = isNumericIdentifier(b[i]);
        if (aNum && bNum) {
            const int cmp = compareNumericIdentifiers(a[i], b[i]);
            if (cmp != 0) return cmp;
        } else if (aNum != bNum) {
            // numeric identifier hamesha alphanumeric se chhota
            return aNum ? -1 : 1;
        } else {
            if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
        }
    }
    if (a.size() == b.size()) return 0;
    return a.size() < b.size() ? -1 : 1;
}

} // namespace

// ============================================================
//  construction
// ============================================================

Version::Version() = default;

Version::Version(int major, int minor, int patch) : major_(major), minor_(minor), patch_(patch)
{
    if (major < 0 || minor < 0 || patch < 0) {
        throw VersionError("Version: major/minor/patch negative nahi ho sakte");
    }
}

Version::Version(int major, int minor, int patch, const std::string& prerelease,
                 const std::string& build)
    : major_(major), minor_(minor), patch_(patch)
{
    if (major < 0 || minor < 0 || patch < 0) {
        throw VersionError("Version: major/minor/patch negative nahi ho sakte");
    }
    if (!prerelease.empty() && !splitIdentifiers(prerelease, true, prerelease_)) {
        throw VersionError("Version: invalid prerelease \"" + prerelease + "\"");
    }
    if (!build.empty() && !splitIdentifiers(build, false, build_)) {
        throw VersionError("Version: invalid build metadata \"" + build + "\"");
    }
}

Version::Version(const std::string& text)
{
    if (!parseFull(text, major_, minor_, patch_, prerelease_, build_)) {
        throw VersionError("Version: invalid version text \"" + text + "\"");
    }
}

Version Version::parse(const std::string& text)
{
    return Version(text);
}

Version Version::fromString(const std::string& text)
{
    return Version(text);
}

bool Version::tryParse(const std::string& text, Version& out)
{
    int major = 0;
    int minor = 0;
    int patch = 0;
    std::vector<std::string> pre;
    std::vector<std::string> build;
    if (!parseFull(text, major, minor, patch, pre, build)) return false;
    out = Version(major, minor, patch, joinIdentifiers(pre), joinIdentifiers(build));
    return true;
}

bool Version::isValid(const std::string& text)
{
    int major = 0;
    int minor = 0;
    int patch = 0;
    std::vector<std::string> pre;
    std::vector<std::string> build;
    return parseFull(text, major, minor, patch, pre, build);
}

Version Version::zero()
{
    return Version();
}

Version Version::library()
{
    return Version(NOVA_VERSION_MAJOR, NOVA_VERSION_MINOR, NOVA_VERSION_PATCH);
}

const char* Version::libraryString()
{
    return NOVA_VERSION_STRING;
}

// ============================================================
//  components
// ============================================================

int Version::major() const
{
    return major_;
}

int Version::minor() const
{
    return minor_;
}

int Version::patch() const
{
    return patch_;
}

const std::vector<std::string>& Version::prerelease() const
{
    return prerelease_;
}

const std::vector<std::string>& Version::build() const
{
    return build_;
}

// ============================================================
//  text
// ============================================================

std::string Version::toString() const
{
    std::string out = toCoreString();
    if (!prerelease_.empty()) out += "-" + joinIdentifiers(prerelease_);
    if (!build_.empty()) out += "+" + joinIdentifiers(build_);
    return out;
}

std::string Version::toCoreString() const
{
    return std::to_string(major_) + "." + std::to_string(minor_) + "." + std::to_string(patch_);
}

std::string Version::toStringWithoutBuild() const
{
    std::string out = toCoreString();
    if (!prerelease_.empty()) out += "-" + joinIdentifiers(prerelease_);
    return out;
}

std::string Version::prereleaseString() const
{
    return joinIdentifiers(prerelease_);
}

std::string Version::buildString() const
{
    return joinIdentifiers(build_);
}

// ============================================================
//  checks
// ============================================================

bool Version::isPrerelease() const
{
    return !prerelease_.empty();
}

bool Version::isStable() const
{
    return prerelease_.empty();
}

bool Version::hasBuild() const
{
    return !build_.empty();
}

bool Version::isZero() const
{
    return major_ == 0 && minor_ == 0 && patch_ == 0 && prerelease_.empty() && build_.empty();
}

bool Version::sameMajor(const Version& other) const
{
    return major_ == other.major_;
}

bool Version::sameMinor(const Version& other) const
{
    return major_ == other.major_ && minor_ == other.minor_;
}

// ============================================================
//  changes
// ============================================================

Version Version::bumpMajor() const
{
    if (major_ == std::numeric_limits<int>::max()) throw VersionError("Version: major overflow");
    return Version(major_ + 1, 0, 0);
}

Version Version::bumpMinor() const
{
    if (minor_ == std::numeric_limits<int>::max()) throw VersionError("Version: minor overflow");
    return Version(major_, minor_ + 1, 0);
}

Version Version::bumpPatch() const
{
    if (patch_ == std::numeric_limits<int>::max()) throw VersionError("Version: patch overflow");
    return Version(major_, minor_, patch_ + 1);
}

Version Version::withPrerelease(const std::string& text) const
{
    return Version(major_, minor_, patch_, text, buildString());
}

Version Version::withoutPrerelease() const
{
    return Version(major_, minor_, patch_, "", buildString());
}

Version Version::withBuild(const std::string& text) const
{
    return Version(major_, minor_, patch_, prereleaseString(), text);
}

Version Version::withoutBuild() const
{
    return Version(major_, minor_, patch_, prereleaseString());
}

// ============================================================
//  ranges
// ============================================================

bool Version::satisfiesCaret(const Version& base) const
{
    if (compare(base) < 0) return false;
    if (base.major_ > 0) return major_ == base.major_;
    if (base.minor_ > 0) return major_ == 0 && minor_ == base.minor_;
    return major_ == 0 && minor_ == 0 && patch_ == base.patch_;
}

bool Version::satisfiesTilde(const Version& base) const
{
    if (compare(base) < 0) return false;
    return major_ == base.major_ && minor_ == base.minor_;
}

// ============================================================
//  comparison
// ============================================================

int Version::compare(const Version& other) const
{
    if (major_ != other.major_) return major_ < other.major_ ? -1 : 1;
    if (minor_ != other.minor_) return minor_ < other.minor_ ? -1 : 1;
    if (patch_ != other.patch_) return patch_ < other.patch_ ? -1 : 1;
    return comparePrerelease(prerelease_, other.prerelease_);
}

bool Version::equalsExact(const Version& other) const
{
    return major_ == other.major_ && minor_ == other.minor_ && patch_ == other.patch_
        && prerelease_ == other.prerelease_ && build_ == other.build_;
}

bool Version::operator==(const Version& other) const
{
    return compare(other) == 0;
}

bool Version::operator!=(const Version& other) const
{
    return compare(other) != 0;
}

bool Version::operator<(const Version& other) const
{
    return compare(other) < 0;
}

bool Version::operator<=(const Version& other) const
{
    return compare(other) <= 0;
}

bool Version::operator>(const Version& other) const
{
    return compare(other) > 0;
}

bool Version::operator>=(const Version& other) const
{
    return compare(other) >= 0;
}

std::size_t Version::hash() const noexcept
{
    // FNV-1a over the text that decides precedence (build metadata chhod ke)
    const std::string text = toStringWithoutBuild();
    std::uint64_t h = 14695981039346656037ull;
    for (char c : text) {
        h ^= static_cast<unsigned char>(c);
        h *= 1099511628211ull;
    }
    return static_cast<std::size_t>(h);
}

// ============================================================
//  stream operators
// ============================================================

std::ostream& operator<<(std::ostream& os, const Version& version)
{
    return os << version.toString();
}

std::istream& operator>>(std::istream& is, Version& version)
{
    std::string text;
    if (!(is >> text)) return is;
    Version parsed;
    if (!Version::tryParse(text, parsed)) {
        is.setstate(std::ios::failbit);
        return is;
    }
    version = parsed;
    return is;
}

} // namespace nova
