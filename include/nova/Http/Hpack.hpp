#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace nova {
namespace Http {
namespace Hpack {

// ============================================================
//  nova::Http::Hpack — HPACK (RFC 7541) header compression
//
//  HTTP/2 me headers compress hote hain:
//    - 61-entry static table (RFC 7541 Appendix A)
//    - dynamic table (FIFO, size limit ke saath eviction)
//    - integer with N-bit prefix
//    - string literal: raw ya Huffman (RFC 7541 Appendix B)
//
//  Usage:
//      nova::Http::Hpack::Encoder enc;
//      std::string block = enc.encode({{":method", "GET"}, {":path", "/"}});
//
//      nova::Http::Hpack::Decoder dec;
//      std::vector<nova::Http::Hpack::HeaderField> fields;
//      dec.decode(block, fields);      // false = corrupt block
//
//  Encode side kabhi bhi Huffman use karta hai (raw hi bhejta hai — allowed
//  hai), decode side dono support karta hai.
// ============================================================

struct HeaderField {
    std::string name;
    std::string value;

    HeaderField() = default;
    HeaderField(std::string n, std::string v) : name(std::move(n)), value(std::move(v)) {}

    bool operator==(const HeaderField& other) const
    {
        return name == other.name && value == other.value;
    }
    bool operator!=(const HeaderField& other) const { return !(*this == other); }
};

// Corrupt / over-limit HPACK block
class Error : public std::runtime_error {
public:
    explicit Error(const std::string& what) : std::runtime_error(what) {}
};

// Literal header field ka indexing mode (RFC 7541 §6.2)
enum class Indexing {
    Incremental,      // 01xxxxxx — dynamic table me daalo
    WithoutIndexing,  // 0000xxxx — table me nahi
    NeverIndexed      // 0001xxxx — kabhi index nahi (proxy wale ke liye)
};

// ---- primitives (RFC 7541 §5) ----

// N-bit prefix integer. `firstByteHighBits` pehle byte ke upar wale bits hain
// (jaise 0x80 indexed field ke liye).
std::string encodeInteger(std::uint64_t value, int prefixBits, std::uint8_t firstByteHighBits = 0);

// `data[pos]` se integer padho, pos ko aage badhao. false = malformed/truncated.
bool decodeInteger(const std::string& data, std::size_t& pos, int prefixBits, std::uint64_t& out);

// ---- static Huffman (RFC 7541 Appendix B) ----
std::string huffmanEncode(const std::string& in);
bool huffmanDecode(const std::string& in, std::string& out);   // false = bad padding / EOS
std::size_t huffmanEncodedLength(const std::string& in);

// ---- string literal (RFC 7541 §5.2) ----
std::string encodeString(const std::string& value, bool huffman = false);
bool decodeString(const std::string& data, std::size_t& pos, std::string& out);

// ---- static table ----
std::size_t staticTableSize();                                    // 61
bool staticEntry(std::size_t index, HeaderField& out);            // 1..61
const std::vector<HeaderField>& staticTable();

// ---- encoder ----
class Encoder {
public:
    explicit Encoder(std::size_t maxTableSize = 4096);

    // dynamic table ka size limit (bytes); entries evict ho jati hain
    void setMaxTableSize(std::size_t bytes);
    std::size_t maxTableSize() const { return maxTableSize_; }
    std::size_t tableSize() const { return tableSize_; }        // RFC 7541 §4.1: name+value+32
    std::size_t entryCount() const { return table_.size(); }
    void clearTable();

    void setHuffman(bool on) { huffman_ = on; }                 // default off (raw)
    bool huffman() const { return huffman_; }

    // ek field encode karo. Indexed match mila to indexed field bhejta hai,
    // warna literal.
    std::string encodeField(const std::string& name, const std::string& value,
                            Indexing indexing = Indexing::Incremental);

    // poora header list. Default: incremental indexing (dynamic table use hoti hai).
    std::string encode(const std::vector<HeaderField>& fields,
                       Indexing indexing = Indexing::Incremental);

    // "dynamic table size update" (RFC 7541 §6.3) — block ke shuru me bhejna hota hai
    std::string encodeSizeUpdate(std::size_t newMax);

private:
    std::vector<HeaderField> table_;      // sabse naya entry index 0 (wire index 62)
    std::size_t maxTableSize_ = 4096;
    std::size_t tableSize_ = 0;
    bool huffman_ = false;

    void insert(const std::string& name, const std::string& value);
    void evictToFit(std::size_t limit);
};

// ---- decoder ----
class Decoder {
public:
    explicit Decoder(std::size_t maxTableSize = 4096);

    // apni dynamic table ka cap (peer ke SETTINGS_HEADER_TABLE_SIZE se aata hai)
    void setMaxTableSize(std::size_t bytes);
    std::size_t maxTableSize() const { return maxTableSize_; }
    std::size_t tableSize() const { return tableSize_; }
    std::size_t entryCount() const { return table_.size(); }
    void clearTable();

    // ek poora header block decode karo. false = error (tab out adhoora ho sakta hai).
    bool decode(const std::string& block, std::vector<HeaderField>& out);

private:
    std::vector<HeaderField> table_;
    std::size_t maxTableSize_ = 4096;
    std::size_t allowedMax_ = 4096;   // peer ko advertise kiya hua cap
    std::size_t tableSize_ = 0;

    void insert(const std::string& name, const std::string& value);
    void evictToFit(std::size_t limit);
    bool lookup(std::size_t index, HeaderField& out) const;
    bool readString(const std::string& block, std::size_t& pos, std::string& out) const;
};

} // namespace Hpack
} // namespace Http
} // namespace nova
