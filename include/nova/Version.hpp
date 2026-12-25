#pragma once

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <stdexcept>
#include <string>
#include <vector>

// ---- library version (CMakeLists.txt ke project VERSION se aata hai) ----
#ifndef NOVA_VERSION_MAJOR
#define NOVA_VERSION_MAJOR 0
#define NOVA_VERSION_MINOR 1
#define NOVA_VERSION_PATCH 0
#endif

#define NOVA_VERSION_STR_INNER(x) #x
#define NOVA_VERSION_STR(x) NOVA_VERSION_STR_INNER(x)
#define NOVA_VERSION_STRING \
    NOVA_VERSION_STR(NOVA_VERSION_MAJOR) "." NOVA_VERSION_STR(NOVA_VERSION_MINOR) "." NOVA_VERSION_STR(NOVA_VERSION_PATCH)

namespace nova {

// ============================================================
//  nova::Version — a semantic version (semver 2.0.0)
//
//  Usage:
//      nova::Version v("1.2.3-beta.1+build.5");
//      v.major();  v.minor();  v.patch();      // 1, 2, 3
//      v.prerelease();                          // {"beta", "1"}
//      v.build();                               // {"build", "5"}
//      v.toString();                            // "1.2.3-beta.1+build.5"
//      v.toCoreString();                        // "1.2.3"
//      v.bumpMinor();                           // 1.3.0
//      v.isStable();                            // false (prerelease hai)
//      nova::Version::parse("2.0.0") < v;       // comparison
//
//  Order follows semver 2.0.0 section 11:
//      major -> minor -> patch -> prerelease (build metadata ignore hota hai)
//      "1.0.0-alpha" < "1.0.0-alpha.1" < "1.0.0-beta" < "1.0.0"
//
//  Build metadata comparison me nahi aata, isliye "1.0.0+a" == "1.0.0+b"
//  (precedence same). Exact text match ke liye equalsExact() use karo.
//
//  Library version:
//      nova::Version::library()        -> Version(0, 1, 0)
//      nova::Version::libraryString()  -> "0.1.0"
//      NOVA_VERSION_STRING / NOVA_VERSION_MAJOR / _MINOR / _PATCH macros
// ============================================================

// The text is not a valid semantic version (Version::parse, ctor, operator>>).
class VersionError : public std::runtime_error {
public:
    explicit VersionError(const std::string& what) : std::runtime_error(what) {}
};

class Version {
private:
    int major_ = 0;
    int minor_ = 0;
    int patch_ = 0;
    std::vector<std::string> prerelease_;   // "1.2.3-alpha.1" -> {"alpha", "1"}
    std::vector<std::string> build_;        // "1.2.3+build.5" -> {"build", "5"}

    static bool parseCore(const std::string& text, int& major, int& minor, int& patch);
    static bool parseIdentifiers(const std::string& text, bool prerelease,
                                 std::vector<std::string>& out);
    static bool isValidNumeric(const std::string& text, bool allowLeadingZero);

public:
    // ---- construction ----
    Version();                                                  // 0.0.0
    Version(int major, int minor, int patch);                   // throws VersionError if any < 0
    Version(int major, int minor, int patch,
            const std::string& prerelease,
            const std::string& build = "");                     // throws VersionError on bad text
    explicit Version(const std::string& text);                  // parse; throws VersionError

    // ---- parsing ----
    static Version parse(const std::string& text);              // throws VersionError
    static Version fromString(const std::string& text);         // same as parse
    static bool tryParse(const std::string& text, Version& out); // false on bad text
    static bool isValid(const std::string& text);               // never throws
    static Version zero();                                      // 0.0.0

    // ---- library version ----
    static Version library();                                   // nova ka apna version (0.1.0)
    static const char* libraryString();                         // "0.1.0"

    // ---- components ----
    int major() const;
    int minor() const;
    int patch() const;
    const std::vector<std::string>& prerelease() const;         // {"beta", "1"}
    const std::vector<std::string>& build() const;              // {"build", "5"}

    // ---- text ----
    std::string toString() const;              // "1.2.3-beta.1+build.5"
    std::string toCoreString() const;          // "1.2.3"
    std::string toStringWithoutBuild() const;  // "1.2.3-beta.1"
    std::string prereleaseString() const;      // "beta.1" (khali agar nahi hai)
    std::string buildString() const;           // "build.5" (khali agar nahi hai)

    // ---- checks ----
    bool isPrerelease() const;     // prerelease identifiers hain
    bool isStable() const;         // koi prerelease nahi
    bool hasBuild() const;         // build metadata hai
    bool isZero() const;           // 0.0.0 (bina prerelease/build)
    bool sameMajor(const Version& other) const;
    bool sameMinor(const Version& other) const;

    // ---- changes (naya Version return karte hain; prerelease/build hat jaate hain) ----
    Version bumpMajor() const;     // 1.2.3 -> 2.0.0
    Version bumpMinor() const;     // 1.2.3 -> 1.3.0
    Version bumpPatch() const;     // 1.2.3 -> 1.2.4
    Version withPrerelease(const std::string& text) const;   // throws VersionError on bad text
    Version withoutPrerelease() const;
    Version withBuild(const std::string& text) const;        // throws VersionError on bad text
    Version withoutBuild() const;

    // ---- ranges (simple helpers) ----
    bool satisfiesCaret(const Version& base) const;   // ^base : >=base, same major (0.x me minor)
    bool satisfiesTilde(const Version& base) const;   // ~base : >=base, same major.minor

    // ---- comparison (semver precedence; build ignore) ----
    int compare(const Version& other) const;          // -1, 0, 1
    bool equalsExact(const Version& other) const;     // prerelease + build bhi same

    bool operator==(const Version& other) const;
    bool operator!=(const Version& other) const;
    bool operator<(const Version& other) const;
    bool operator<=(const Version& other) const;
    bool operator>(const Version& other) const;
    bool operator>=(const Version& other) const;

    std::size_t hash() const noexcept;
};

std::ostream& operator<<(std::ostream& os, const Version& version);
std::istream& operator>>(std::istream& is, Version& version);   // bad text -> failbit

} // namespace nova

namespace std {
template <>
struct hash<nova::Version> {
    std::size_t operator()(const nova::Version& version) const noexcept { return version.hash(); }
};
} // namespace std
