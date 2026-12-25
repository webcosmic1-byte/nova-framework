#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::Uuid — a 128-bit universally unique identifier
//
//  Usage:
//      nova::Uuid a = nova::Uuid::v4();                       // random
//      nova::Uuid b = nova::Uuid::v5(nova::Uuid::dns(), "www.example.com");
//      nova::Uuid c = nova::Uuid::v3(nova::Uuid::url(), "https://example.com");
//      a.toString();            // "68b78bbe-b023-4c01-b12e-e72379371589"
//      a.version();             // 4
//      nova::Uuid d("6ba7b810-9dad-11d1-80b4-00c04fd430c8");  // parse
//
//  Supported versions:
//      v3 — name based, MD5    (RFC 4122 section 4.3)
//      v4 — random             (RFC 4122 section 4.4)
//      v5 — name based, SHA-1  (RFC 4122 section 4.3)
//
//  Text forms accepted by the parser:
//      6ba7b810-9dad-11d1-80b4-00c04fd430c8      hyphenated (lower / UPPER)
//      6ba7b8109dad11d180b400c04fd430c8          compact (32 hex)
//      {6ba7b810-9dad-11d1-80b4-00c04fd430c8}    braced
//      urn:uuid:6ba7b810-9dad-11d1-80b4-00c04fd430c8
//
//  A bad text throws nova::UuidError (isValid / tryParse never throw).
// ============================================================

// The text is not a valid UUID (Uuid::fromString, Uuid ctor, operator>>).
class UuidError : public std::runtime_error {
public:
    explicit UuidError(const std::string& what) : std::runtime_error(what) {}
};

class Uuid {
private:
    std::array<std::uint8_t, 16> bytes_{};   // network order (big-endian)

    static Uuid fromVersionedBytes(std::array<std::uint8_t, 16> raw, int version);

public:
    // ---- construction ----
    Uuid();                                             // the nil UUID (all zero)
    explicit Uuid(const std::string& text);             // parse; throws UuidError
    explicit Uuid(const std::array<std::uint8_t, 16>& bytes);
    Uuid(const std::uint8_t* data, std::size_t length); // throws UuidError if length != 16

    // ---- factories ----
    static Uuid nil();                                  // 00000000-0000-0000-0000-000000000000
    static Uuid max();                                  // ffffffff-ffff-ffff-ffff-ffffffffffff
    static Uuid random();                               // same as v4()
    static Uuid v3(const Uuid& ns, const std::string& name);          // MD5
    static Uuid v3(const std::string& ns, const std::string& name);   // ns parsed first
    static Uuid v4();                                                 // random
    static Uuid v5(const Uuid& ns, const std::string& name);          // SHA-1
    static Uuid v5(const std::string& ns, const std::string& name);

    // ---- well-known namespaces (RFC 4122 appendix C) ----
    static Uuid dns();       // 6ba7b810-9dad-11d1-80b4-00c04fd430c8
    static Uuid url();       // 6ba7b811-9dad-11d1-80b4-00c04fd430c8
    static Uuid oid();       // 6ba7b812-9dad-11d1-80b4-00c04fd430c8
    static Uuid x500();      // 6ba7b814-9dad-11d1-80b4-00c04fd430c8

    // ---- parsing ----
    static Uuid fromString(const std::string& text);          // throws UuidError
    static bool tryParse(const std::string& text, Uuid& out); // false on bad text
    static bool isValid(const std::string& text);             // never throws

    // ---- bytes ----
    std::array<std::uint8_t, 16> toBytes() const;
    std::uint8_t byte(std::size_t index) const;   // throws UuidError if index >= 16
    std::uint64_t high() const;                   // first 8 bytes as a number
    std::uint64_t low() const;                    // last 8 bytes as a number

    // ---- fields ----
    int version() const;   // 1..5, or 0 when the bits do not name a version
    int variant() const;   // 0 NCS, 1 RFC 4122, 2 Microsoft, 3 future

    // ---- text ----
    std::string toString() const;         // "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx"
    std::string toUpperString() const;
    std::string toCompactString() const;  // 32 hex digits, no hyphens
    std::string toBracedString() const;   // "{...}"
    std::string toUrn() const;            // "urn:uuid:..."

    // ---- checks ----
    bool isNil() const;
    bool isMax() const;
    bool isV3() const;
    bool isV4() const;
    bool isV5() const;
    bool isRFC4122() const;               // variant() == 1

    // ---- comparison (byte order) ----
    bool operator==(const Uuid& other) const;
    bool operator!=(const Uuid& other) const;
    bool operator<(const Uuid& other) const;
    bool operator<=(const Uuid& other) const;
    bool operator>(const Uuid& other) const;
    bool operator>=(const Uuid& other) const;

    std::size_t hash() const noexcept;
};

std::ostream& operator<<(std::ostream& os, const Uuid& uuid);
std::istream& operator>>(std::istream& is, Uuid& uuid);   // sets failbit on bad text

} // namespace nova

namespace std {
template <>
struct hash<nova::Uuid> {
    std::size_t operator()(const nova::Uuid& uuid) const noexcept { return uuid.hash(); }
};
} // namespace std
