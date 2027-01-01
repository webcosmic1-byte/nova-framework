#include <nova/Http3/Qpack.hpp>

#include <nova/Http/Hpack.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nova {
namespace Http3 {
namespace Qpack {

// ============================================================
//  Static table — RFC 9204 Appendix A (99 entries, isi order me)
// ============================================================

const std::vector<Field>& staticTable()
{
    static const std::vector<Field> table = {
        Field(":authority", ""),                                              // 0
        Field(":path", "/"),                                                  // 1
        Field("age", "0"),                                                    // 2
        Field("content-disposition", ""),                                     // 3
        Field("content-length", "0"),                                         // 4
        Field("cookie", ""),                                                  // 5
        Field("date", ""),                                                    // 6
        Field("etag", ""),                                                    // 7
        Field("if-modified-since", ""),                                       // 8
        Field("if-none-match", ""),                                           // 9
        Field("last-modified", ""),                                           // 10
        Field("link", ""),                                                    // 11
        Field("location", ""),                                                // 12
        Field("referer", ""),                                                 // 13
        Field("set-cookie", ""),                                              // 14
        Field(":method", "CONNECT"),                                          // 15
        Field(":method", "DELETE"),                                           // 16
        Field(":method", "GET"),                                              // 17
        Field(":method", "HEAD"),                                             // 18
        Field(":method", "OPTIONS"),                                          // 19
        Field(":method", "POST"),                                             // 20
        Field(":method", "PUT"),                                              // 21
        Field(":scheme", "http"),                                             // 22
        Field(":scheme", "https"),                                            // 23
        Field(":status", "103"),                                              // 24
        Field(":status", "200"),                                              // 25
        Field(":status", "304"),                                              // 26
        Field(":status", "404"),                                              // 27
        Field(":status", "503"),                                              // 28
        Field("accept", "*/*"),                                               // 29
        Field("accept", "application/dns-message"),                           // 30
        Field("accept-encoding", "gzip, deflate, br"),                        // 31
        Field("accept-ranges", "bytes"),                                      // 32
        Field("access-control-allow-headers", "cache-control"),               // 33
        Field("access-control-allow-headers", "content-type"),                // 34
        Field("access-control-allow-origin", "*"),                            // 35
        Field("cache-control", "max-age=0"),                                  // 36
        Field("cache-control", "max-age=2592000"),                            // 37
        Field("cache-control", "max-age=604800"),                             // 38
        Field("cache-control", "no-cache"),                                   // 39
        Field("cache-control", "no-store"),                                   // 40
        Field("cache-control", "public, max-age=31536000"),                   // 41
        Field("content-encoding", "br"),                                      // 42
        Field("content-encoding", "gzip"),                                    // 43
        Field("content-type", "application/dns-message"),                     // 44
        Field("content-type", "application/javascript"),                      // 45
        Field("content-type", "application/json"),                            // 46
        Field("content-type", "application/x-www-form-urlencoded"),           // 47
        Field("content-type", "image/gif"),                                   // 48
        Field("content-type", "image/jpeg"),                                  // 49
        Field("content-type", "image/png"),                                   // 50
        Field("content-type", "text/css"),                                    // 51
        Field("content-type", "text/html; charset=utf-8"),                    // 52
        Field("content-type", "text/plain"),                                  // 53
        Field("content-type", "text/plain;charset=utf-8"),                    // 54
        Field("range", "bytes=0-"),                                           // 55
        Field("strict-transport-security", "max-age=31536000"),               // 56
        Field("strict-transport-security", "max-age=31536000; includesubdomains"),  // 57
        Field("strict-transport-security",
              "max-age=31536000; includesubdomains; preload"),                // 58
        Field("vary", "accept-encoding"),                                     // 59
        Field("vary", "origin"),                                              // 60
        Field("x-content-type-options", "nosniff"),                           // 61
        Field("x-xss-protection", "1; mode=block"),                           // 62
        Field(":status", "100"),                                              // 63
        Field(":status", "204"),                                              // 64
        Field(":status", "206"),                                              // 65
        Field(":status", "302"),                                              // 66
        Field(":status", "400"),                                              // 67
        Field(":status", "403"),                                              // 68
        Field(":status", "421"),                                              // 69
        Field(":status", "425"),                                              // 70
        Field(":status", "500"),                                              // 71
        Field("accept-language", ""),                                         // 72
        Field("access-control-allow-credentials", "FALSE"),                   // 73
        Field("access-control-allow-credentials", "TRUE"),                    // 74
        Field("access-control-allow-headers", "*"),                           // 75
        Field("access-control-allow-methods", "get"),                         // 76
        Field("access-control-allow-methods", "get, post, options"),          // 77
        Field("access-control-allow-methods", "options"),                     // 78
        Field("access-control-expose-headers", "content-length"),             // 79
        Field("access-control-request-headers", "content-type"),              // 80
        Field("access-control-request-method", "get"),                        // 81
        Field("access-control-request-method", "post"),                       // 82
        Field("alt-svc", "clear"),                                            // 83
        Field("authorization", ""),                                           // 84
        Field("content-security-policy",
              "script-src 'none'; object-src 'none'; base-uri 'none'"),       // 85
        Field("early-data", "1"),                                             // 86
        Field("expect-ct", ""),                                               // 87
        Field("forwarded", ""),                                               // 88
        Field("if-range", ""),                                                // 89
        Field("origin", ""),                                                  // 90
        Field("purpose", "prefetch"),                                         // 91
        Field("server", ""),                                                  // 92
        Field("timing-allow-origin", "*"),                                    // 93
        Field("upgrade-insecure-requests", "1"),                              // 94
        Field("user-agent", ""),                                              // 95
        Field("x-forwarded-for", ""),                                         // 96
        Field("x-frame-options", "deny"),                                     // 97
        Field("x-frame-options", "sameorigin")                                // 98
    };
    return table;
}

std::size_t staticTableSize()
{
    return staticTable().size();
}

bool staticEntry(std::size_t index, Field& out)
{
    const std::vector<Field>& table = staticTable();
    if (index >= table.size()) {
        return false;
    }
    out = table[index];
    return true;
}

int findStatic(const std::string& name, const std::string& value)
{
    const std::vector<Field>& table = staticTable();
    for (std::size_t i = 0; i < table.size(); ++i) {
        if (table[i].name == name && table[i].value == value) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int findStaticName(const std::string& name)
{
    const std::vector<Field>& table = staticTable();
    for (std::size_t i = 0; i < table.size(); ++i) {
        if (table[i].name == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// ============================================================
//  Dynamic table
// ============================================================

std::size_t DynamicTable::entrySize(const std::string& name, const std::string& value)
{
    return name.size() + value.size() + 32;
}

DynamicTable::DynamicTable(std::size_t capacity) : capacity_(capacity) {}

void DynamicTable::setCapacity(std::size_t bytes)
{
    capacity_ = bytes;
    evictToFit(capacity_);
}

void DynamicTable::evictToFit(std::size_t limit)
{
    while (size_ > limit && !entries_.empty()) {
        size_ -= entrySize(entries_.front().name, entries_.front().value);
        entries_.pop_front();
        ++droppedCount_;
    }
}

bool DynamicTable::insert(const std::string& name, const std::string& value)
{
    const std::size_t needed = entrySize(name, value);
    if (needed > capacity_) {
        // RFC 9204 §3.2.2: entry badi ho to table khaali kar do aur
        // entry ko insert mat karo (stream par error nahi).
        evictToFit(0);
        return false;
    }
    evictToFit(capacity_ - needed);
    entries_.emplace_back(name, value);
    size_ += needed;
    ++insertCount_;
    return true;
}

bool DynamicTable::lookup(std::uint64_t absoluteIndex, Field& out) const
{
    if (absoluteIndex < droppedCount_) {
        return false;
    }
    const std::uint64_t offset = absoluteIndex - droppedCount_;
    if (offset >= entries_.size()) {
        return false;
    }
    out = entries_[static_cast<std::size_t>(offset)];
    return true;
}

bool DynamicTable::lookupName(std::uint64_t absoluteIndex, std::string& out) const
{
    Field field;
    if (!lookup(absoluteIndex, field)) {
        return false;
    }
    out = field.name;
    return true;
}

void DynamicTable::clear()
{
    droppedCount_ += entries_.size();
    entries_.clear();
    size_ = 0;
}

// ============================================================
//  Field section prefix (RFC 9204 §4.5.1)
// ============================================================

std::uint64_t encodeInsertCount(std::uint64_t requiredInsertCount, std::size_t maxTableCapacity)
{
    if (requiredInsertCount == 0) {
        return 0;
    }
    const std::uint64_t maxEntries = static_cast<std::uint64_t>(maxTableCapacity / 32);
    if (maxEntries == 0) {
        return 0;
    }
    const std::uint64_t fullRange = 2 * maxEntries;
    return (requiredInsertCount % fullRange) + 1;
}

bool decodeInsertCount(std::uint64_t encodedInsertCount, std::size_t maxTableCapacity,
                       std::uint64_t totalInserts, std::uint64_t& requiredInsertCount)
{
    if (encodedInsertCount == 0) {
        requiredInsertCount = 0;
        return true;
    }
    const std::uint64_t maxEntries = static_cast<std::uint64_t>(maxTableCapacity / 32);
    if (maxEntries == 0) {
        return false;
    }
    const std::uint64_t fullRange = 2 * maxEntries;
    if (encodedInsertCount > fullRange) {
        return false;
    }
    const std::uint64_t maxValue = totalInserts + maxEntries;
    const std::uint64_t maxWrapped = (maxValue / fullRange) * fullRange;
    std::uint64_t ric = maxWrapped + encodedInsertCount - 1;
    if (ric > maxValue) {
        if (ric <= fullRange) {
            return false;
        }
        ric -= fullRange;
    }
    if (ric == 0) {
        return false;
    }
    requiredInsertCount = ric;
    return true;
}

std::string encodeFieldSectionPrefix(std::uint64_t requiredInsertCount,
                                     std::uint64_t base, std::size_t maxTableCapacity)
{
    const std::uint64_t encoded = encodeInsertCount(requiredInsertCount, maxTableCapacity);

    bool sign = false;
    std::uint64_t delta = 0;
    if (base >= requiredInsertCount) {
        sign = false;
        delta = base - requiredInsertCount;
    } else {
        sign = true;
        delta = requiredInsertCount - base - 1;
    }

    std::string out = Http::Hpack::encodeInteger(encoded, 8, 0x00);
    out += Http::Hpack::encodeInteger(delta, 7, static_cast<std::uint8_t>(sign ? 0x80 : 0x00));
    return out;
}

bool decodeFieldSectionPrefix(const std::string& data, std::size_t& pos,
                              std::size_t maxTableCapacity, std::uint64_t totalInserts,
                              std::uint64_t& requiredInsertCount, std::uint64_t& base)
{
    std::size_t at = pos;
    std::uint64_t encoded = 0;
    if (!Http::Hpack::decodeInteger(data, at, 8, encoded)) {
        return false;
    }
    if (at >= data.size()) {
        return false;
    }
    const bool sign = (static_cast<unsigned char>(data[at]) & 0x80u) != 0;
    std::uint64_t delta = 0;
    if (!Http::Hpack::decodeInteger(data, at, 7, delta)) {
        return false;
    }

    std::uint64_t ric = 0;
    if (!decodeInsertCount(encoded, maxTableCapacity, totalInserts, ric)) {
        return false;
    }
    if (ric > totalInserts) {
        return false;      // blocked — ye decoder abhi handle nahi karta
    }

    std::uint64_t computedBase = 0;
    if (sign) {
        if (ric < delta + 1) {
            return false;
        }
        computedBase = ric - delta - 1;
    } else {
        computedBase = ric + delta;
    }

    requiredInsertCount = ric;
    base = computedBase;
    pos = at;
    return true;
}

// ============================================================
//  Encoder stream instructions (RFC 9204 §4.3)
// ============================================================

namespace EncoderInstruction {

std::string setDynamicTableCapacity(std::size_t capacity)
{
    // 001xxxxx
    return Http::Hpack::encodeInteger(capacity, 5, 0x20);
}

std::string insertWithNameReference(bool staticName, std::uint64_t nameIndex,
                                    const std::string& value, bool huffman)
{
    // 1 T xxxxx
    const std::uint8_t high = static_cast<std::uint8_t>(0x80 | (staticName ? 0x40 : 0x00));
    return Http::Hpack::encodeInteger(nameIndex, 6, high)
           + Http::Hpack::encodeString(value, huffman);
}

std::string insertWithoutNameReference(const std::string& name, const std::string& value,
                                       bool huffman)
{
    // 01 H xxxxx  (name length 5-bit prefix, H bit name par lagta hai)
    std::string out;
    if (huffman) {
        const std::string encoded = Http::Hpack::huffmanEncode(name);
        out += Http::Hpack::encodeInteger(encoded.size(), 5, static_cast<std::uint8_t>(0x60));
        out += encoded;
    } else {
        out += Http::Hpack::encodeInteger(name.size(), 5, 0x40);
        out += name;
    }
    out += Http::Hpack::encodeString(value, huffman);
    return out;
}

std::string duplicate(std::uint64_t relativeIndex)
{
    // 000xxxxx
    return Http::Hpack::encodeInteger(relativeIndex, 5, 0x00);
}

} // namespace EncoderInstruction

// ============================================================
//  Decoder stream instructions (RFC 9204 §4.4)
// ============================================================

namespace DecoderInstruction {

std::string sectionAcknowledgement(std::uint64_t streamId)
{
    // 1xxxxxxx
    return Http::Hpack::encodeInteger(streamId, 7, 0x80);
}

std::string streamCancellation(std::uint64_t streamId)
{
    // 01xxxxxx
    return Http::Hpack::encodeInteger(streamId, 6, 0x40);
}

std::string insertCountIncrement(std::uint64_t increment)
{
    // 00xxxxxx
    return Http::Hpack::encodeInteger(increment, 6, 0x00);
}

} // namespace DecoderInstruction

// ============================================================
//  Encoder
// ============================================================

Encoder::Encoder() = default;

void Encoder::setMaxTableCapacity(std::size_t bytes)
{
    table_.setCapacity(bytes);
    encoderStream_ += EncoderInstruction::setDynamicTableCapacity(bytes);
}

std::string Encoder::insert(const std::string& name, const std::string& value)
{
    if (!table_.insert(name, value)) {
        return "";
    }
    std::string instruction;
    const int staticName = findStaticName(name);
    if (staticName >= 0) {
        instruction = EncoderInstruction::insertWithNameReference(
            true, static_cast<std::uint64_t>(staticName), value, huffman_);
    } else {
        instruction = EncoderInstruction::insertWithoutNameReference(name, value, huffman_);
    }
    encoderStream_ += instruction;
    return instruction;
}

std::string Encoder::duplicate(std::uint64_t relativeIndex)
{
    Field field;
    if (!table_.lookup(relativeIndex, field)) {
        return "";
    }
    if (!table_.insert(field.name, field.value)) {
        return "";
    }
    std::string instruction = EncoderInstruction::duplicate(relativeIndex);
    encoderStream_ += instruction;
    return instruction;
}

std::string Encoder::encoderStream()
{
    std::string out;
    out.swap(encoderStream_);
    return out;
}

// Ek field line: static/dynamic indexed, ya literal.
std::string Encoder::encodeFieldLine(const std::string& name, const std::string& value)
{
    // 1) static table me exact match -> Indexed Field Line (T=1)
    const int exactStatic = findStatic(name, value);
    if (exactStatic >= 0) {
        return Http::Hpack::encodeInteger(static_cast<std::uint64_t>(exactStatic), 6, 0xC0);
    }

    // 2) dynamic table me exact match -> Indexed Field Line (T=0, relative index)
    const std::uint64_t count = table_.count();
    for (std::uint64_t i = 0; i < count; ++i) {
        // i = 0 sabse nayi entry
        const std::uint64_t absolute = table_.insertCount() - 1 - i;
        Field field;
        if (!table_.lookup(absolute, field)) {
            continue;
        }
        if (field.name == name && field.value == value) {
            const std::uint64_t relative = base_ - absolute - 1;
            if (absolute + 1 > lastRic_) {
                lastRic_ = absolute + 1;
            }
            return Http::Hpack::encodeInteger(relative, 6, 0x80);
        }
    }

    // 3) static table me sirf name -> Literal With Name Reference (T=1)
    const int staticName = findStaticName(name);
    if (staticName >= 0) {
        // 01 N T  ->  0x40 | (N=0) | (T=1 -> 0x10)
        return Http::Hpack::encodeInteger(static_cast<std::uint64_t>(staticName), 4, 0x50)
               + Http::Hpack::encodeString(value, huffman_);
    }

    // 4) dynamic table me name match -> Literal With Name Reference (T=0)
    for (std::uint64_t i = 0; i < count; ++i) {
        const std::uint64_t absolute = table_.insertCount() - 1 - i;
        Field field;
        if (!table_.lookup(absolute, field)) {
            continue;
        }
        if (field.name == name) {
            const std::uint64_t relative = base_ - absolute - 1;
            if (absolute + 1 > lastRic_) {
                lastRic_ = absolute + 1;
            }
            return Http::Hpack::encodeInteger(relative, 4, 0x40)
                   + Http::Hpack::encodeString(value, huffman_);
        }
    }

    // 5) literal name: 001 N H (name length 3-bit prefix)
    std::string out;
    if (huffman_) {
        const std::string encoded = Http::Hpack::huffmanEncode(name);
        out += Http::Hpack::encodeInteger(encoded.size(), 3, static_cast<std::uint8_t>(0x28));
        out += encoded;
    } else {
        out += Http::Hpack::encodeInteger(name.size(), 3, 0x20);
        out += name;
    }
    out += Http::Hpack::encodeString(value, huffman_);
    return out;
}

std::string Encoder::encodeField(const std::string& name, const std::string& value)
{
    const std::vector<Field> one = {Field(name, value)};
    return encode(one);
}

std::string Encoder::encode(const std::vector<Field>& fields)
{
    // Base = abhi tak ke saare inserts (field section ka base).
    base_ = table_.insertCount();
    lastRic_ = 0;

    std::string body;
    for (const Field& field : fields) {
        body += encodeFieldLine(field.name, field.value);
    }

    std::string out = encodeFieldSectionPrefix(lastRic_, base_, table_.capacity());
    out += body;
    return out;
}

// ============================================================
//  Decoder
// ============================================================

Decoder::Decoder(std::size_t maxTableCapacity) : maxTableCapacity_(maxTableCapacity) {}

bool Decoder::setMaxTableCapacity(std::size_t bytes)
{
    maxTableCapacity_ = bytes;
    if (table_.capacity() > bytes) {
        table_.setCapacity(bytes);
    }
    return true;
}

bool Decoder::feedEncoderStream(const std::string& data)
{
    std::size_t consumed = 0;
    return feedEncoderStream(data, consumed);
}

bool Decoder::feedEncoderStream(const std::string& data, std::size_t& consumed)
{
    pending_ += data;
    const std::string& buf = pending_;
    std::size_t pos = 0;

    while (pos < buf.size()) {
        const std::size_t start = pos;
        const unsigned char first = static_cast<unsigned char>(buf[pos]);

        if ((first & 0x80u) != 0) {
            // Insert With Name Reference: 1 T xxxxx
            const bool staticName = (first & 0x40u) != 0;
            std::uint64_t index = 0;
            if (!Http::Hpack::decodeInteger(buf, pos, 6, index)) {
                pos = start;
                break;
            }
            std::string value;
            if (!Http::Hpack::decodeString(buf, pos, value)) {
                pos = start;
                break;
            }
            if (staticName) {
                Field named;
                if (!staticEntry(static_cast<std::size_t>(index), named)) {
                    pending_.clear();
                    return false;
                }
                table_.insert(named.name, value);
            } else {
                std::string name;
                // T=0: index dynamic table me RELATIVE hai (RFC 9204 §4.3.2) —
                // relative 0 = sabse naya insert. table_.lookupName() ABSOLUTE
                // index leta hai, isliye pehle convert karo (Duplicate instruction
                // bhi yahi karta hai).
                const std::uint64_t insertCount = table_.insertCount();
                if (index >= insertCount) {
                    pending_.clear();
                    return false;
                }
                if (!table_.lookupName(insertCount - index - 1, name)) {
                    pending_.clear();
                    return false;
                }
                table_.insert(name, value);
            }
        } else if ((first & 0x40u) != 0) {
            // Insert Without Name Reference: 01 H xxxxx
            const bool huffman = (first & 0x20u) != 0;
            std::uint64_t nameLength = 0;
            if (!Http::Hpack::decodeInteger(buf, pos, 5, nameLength)) {
                pos = start;
                break;
            }
            if (buf.size() - pos < nameLength) {
                pos = start;
                break;
            }
            std::string name = buf.substr(pos, static_cast<std::size_t>(nameLength));
            pos += static_cast<std::size_t>(nameLength);
            if (huffman) {
                std::string decoded;
                if (!Http::Hpack::huffmanDecode(name, decoded)) {
                    pending_.clear();
                    return false;
                }
                name = decoded;
            }
            std::string value;
            if (!Http::Hpack::decodeString(buf, pos, value)) {
                pos = start;
                break;
            }
            table_.insert(name, value);
        } else if ((first & 0x20u) != 0) {
            // Set Dynamic Table Capacity: 001 xxxxx
            std::uint64_t capacity = 0;
            if (!Http::Hpack::decodeInteger(buf, pos, 5, capacity)) {
                pos = start;
                break;
            }
            if (capacity > maxTableCapacity_) {
                pending_.clear();
                return false;      // SETTINGS se zyada capacity — error
            }
            table_.setCapacity(static_cast<std::size_t>(capacity));
        } else {
            // Duplicate: 000 xxxxx
            std::uint64_t relative = 0;
            if (!Http::Hpack::decodeInteger(buf, pos, 5, relative)) {
                pos = start;
                break;
            }
            const std::uint64_t insertCount = table_.insertCount();
            if (relative >= insertCount) {
                pending_.clear();
                return false;
            }
            Field field;
            if (!table_.lookup(insertCount - relative - 1, field)) {
                pending_.clear();
                return false;
            }
            table_.insert(field.name, field.value);
        }
    }

    consumed = pos;
    pending_.erase(0, pos);
    return true;
}

bool Decoder::decodeFieldLine(const std::string& data, std::size_t& pos, std::uint64_t base,
                              std::vector<Field>& out)
{
    if (pos >= data.size()) {
        return false;
    }
    const unsigned char first = static_cast<unsigned char>(data[pos]);

    if ((first & 0x80u) != 0) {
        // Indexed Field Line: 1 T xxxxx
        const bool staticIndex = (first & 0x40u) != 0;
        std::uint64_t index = 0;
        if (!Http::Hpack::decodeInteger(data, pos, 6, index)) {
            return false;
        }
        if (staticIndex) {
            Field field;
            if (!staticEntry(static_cast<std::size_t>(index), field)) {
                return false;
            }
            out.push_back(field);
            return true;
        }
        if (index >= base) {
            return false;
        }
        Field field;
        if (!table_.lookup(base - index - 1, field)) {
            return false;
        }
        out.push_back(field);
        return true;
    }

    if ((first & 0x40u) != 0) {
        // Literal Field Line With Name Reference: 01 N T xxxx
        const bool staticName = (first & 0x10u) != 0;
        std::uint64_t index = 0;
        if (!Http::Hpack::decodeInteger(data, pos, 4, index)) {
            return false;
        }
        std::string value;
        if (!Http::Hpack::decodeString(data, pos, value)) {
            return false;
        }
        if (staticName) {
            Field named;
            if (!staticEntry(static_cast<std::size_t>(index), named)) {
                return false;
            }
            out.emplace_back(named.name, value);
            return true;
        }
        if (index >= base) {
            return false;
        }
        std::string name;
        if (!table_.lookupName(base - index - 1, name)) {
            return false;
        }
        out.emplace_back(name, value);
        return true;
    }

    if ((first & 0x20u) != 0) {
        // Literal Field Line With Literal Name: 001 N H (3-bit prefix length)
        const bool huffman = (first & 0x08u) != 0;
        std::uint64_t nameLength = 0;
        if (!Http::Hpack::decodeInteger(data, pos, 3, nameLength)) {
            return false;
        }
        if (data.size() - pos < nameLength) {
            return false;
        }
        std::string name = data.substr(pos, static_cast<std::size_t>(nameLength));
        pos += static_cast<std::size_t>(nameLength);
        if (huffman) {
            std::string decoded;
            if (!Http::Hpack::huffmanDecode(name, decoded)) {
                return false;
            }
            name = decoded;
        }
        std::string value;
        if (!Http::Hpack::decodeString(data, pos, value)) {
            return false;
        }
        out.emplace_back(name, value);
        return true;
    }

    if ((first & 0x10u) != 0) {
        // Indexed Field Line With Post-Base Index: 0001 xxxx
        std::uint64_t index = 0;
        if (!Http::Hpack::decodeInteger(data, pos, 4, index)) {
            return false;
        }
        Field field;
        if (!table_.lookup(base + index, field)) {
            return false;
        }
        out.push_back(field);
        return true;
    }

    // Literal Field Line With Post-Base Name Reference: 0000 N xxx
    std::uint64_t index = 0;
    if (!Http::Hpack::decodeInteger(data, pos, 3, index)) {
        return false;
    }
    std::string value;
    if (!Http::Hpack::decodeString(data, pos, value)) {
        return false;
    }
    std::string name;
    if (!table_.lookupName(base + index, name)) {
        return false;
    }
    out.emplace_back(name, value);
    return true;
}

bool Decoder::decode(const std::string& block, std::vector<Field>& out)
{
    out.clear();
    std::size_t pos = 0;
    std::uint64_t ric = 0;
    std::uint64_t base = 0;

    if (!decodeFieldSectionPrefix(block, pos, maxTableCapacity_, table_.insertCount(), ric, base)) {
        return false;
    }

    while (pos < block.size()) {
        if (!decodeFieldLine(block, pos, base, out)) {
            out.clear();
            return false;
        }
    }

    if (ric != 0) {
        // Section acknowledgment — decoder stream par bhejna hai
        decoderStream_ += DecoderInstruction::sectionAcknowledgement(0);
    }
    return true;
}

std::string Decoder::takeDecoderStream()
{
    std::string out;
    out.swap(decoderStream_);
    return out;
}

} // namespace Qpack
} // namespace Http3
} // namespace nova
