#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <stdexcept>
#include <string>
#include <vector>

namespace nova {
namespace Http3 {
namespace Qpack {

// ============================================================
//  nova::Http3::Qpack — QPACK (RFC 9204) header compression
//
//  HTTP/3 me headers QPACK se compress hote hain. HPACK (HTTP/2) se do bade
//  farq hain:
//    - field section ke shuru me "field section prefix" hota hai:
//      Required Insert Count (8-bit prefix) + Delta Base (7-bit prefix, S bit)
//    - dynamic table ka intazam alag streams se hota hai:
//        encoder stream (type 0x02): Set Dynamic Table Capacity, Insert With
//            Name Reference, Insert Without Name Reference, Duplicate
//        decoder stream (type 0x03): Section Acknowledgment, Stream
//            Cancellation, Insert Count Increment
//      isliye ek field section ko decode karne ke liye dynamic table ki
//      entries pehle hi encoder stream se aa chuki honi chahiye.
//
//  Is file me:
//    - 99-entry static table (RFC 9204 Appendix A, exact order)
//    - dynamic table (insert / evict / lookup, absolute index ke saath)
//    - field section prefix encode/decode
//    - field line representations (indexed, literal with name ref, literal
//      with literal name, post-base variants)
//    - Encoder / Decoder classes
//
//  Usage:
//      nova::Http3::Qpack::Encoder enc;
//      std::string block = enc.encode({{":method", "GET"}, {":path", "/"}});
//
//      nova::Http3::Qpack::Decoder dec;
//      std::vector<nova::Http3::Qpack::Field> fields;
//      dec.decode(block, fields);      // false = corrupt / blocked
//
//  Huffman: QPACK strings HPACK (RFC 7541 Appendix B) ka hi Huffman code
//  use karte hain, isliye nova::Http::Hpack ke huffmanEncode/huffmanDecode
//  reuse kiye gaye hain.
// ============================================================

struct Field {
    std::string name;
    std::string value;

    Field() = default;
    Field(std::string n, std::string v) : name(std::move(n)), value(std::move(v)) {}

    bool operator==(const Field& other) const
    {
        return name == other.name && value == other.value;
    }
    bool operator!=(const Field& other) const { return !(*this == other); }
};

// Corrupt / over-limit QPACK block.
class QpackError : public std::runtime_error {
public:
    explicit QpackError(const std::string& what) : std::runtime_error(what) {}
};

// ---- static table (RFC 9204 Appendix A) ----

constexpr std::size_t kStaticTableSize = 99;

const std::vector<Field>& staticTable();
std::size_t staticTableSize();
bool staticEntry(std::size_t index, Field& out);          // 0 .. 98

// Exact (name, value) ka index, warna -1.
int findStatic(const std::string& name, const std::string& value);
// Sirf name ka index (value khaali ho to bhi), warna -1.
int findStaticName(const std::string& name);

// ---- dynamic table ----

// FIFO table. Har entry ka "absolute index" hota hai: pehli insert = 0,
// phir 1, 2, ... Evict hone ke baad bhi absolute index badhta rehta hai,
// isliye wire par wahi bheja jata hai.
// Size = name.size() + value.size() + 32 (RFC 9204 §3.2.1).
class DynamicTable {
public:
    explicit DynamicTable(std::size_t capacity = 0);

    // Capacity badlo; zyada entries evict ho jati hain.
    void setCapacity(std::size_t bytes);
    std::size_t capacity() const { return capacity_; }

    // Kitni bytes bhari hain (name+value+32 ka jod).
    std::size_t size() const { return size_; }
    std::size_t count() const { return entries_.size(); }
    // Ab tak kitni insert hui (next absolute index).
    std::uint64_t insertCount() const { return insertCount_; }
    // Kitni entries evict ho gayi (sabse purani live absolute index).
    std::uint64_t droppedCount() const { return droppedCount_; }

    // Entry bade capacity se badi ho to insert nahi hota (false).
    bool insert(const std::string& name, const std::string& value);
    bool lookup(std::uint64_t absoluteIndex, Field& out) const;
    bool lookupName(std::uint64_t absoluteIndex, std::string& out) const;
    void clear();

    // Sabse purani entry ka absolute index (khaali table ke liye insertCount()).
    std::uint64_t firstIndex() const { return droppedCount_; }

    static std::size_t entrySize(const std::string& name, const std::string& value);

private:
    std::deque<Field> entries_;      // front = sabse purani
    std::size_t capacity_ = 0;
    std::size_t size_ = 0;
    std::uint64_t insertCount_ = 0;
    std::uint64_t droppedCount_ = 0;

    void evictToFit(std::size_t limit);
};

// ---- primitives ----

// Field section prefix (RFC 9204 §4.5.1).
struct FieldSectionPrefix {
    std::uint64_t requiredInsertCount = 0;
    std::uint64_t deltaBase = 0;
    bool sign = false;     // S bit: 0 -> Base = RIC + DeltaBase, 1 -> Base = RIC - DeltaBase - 1
};

// RIC + Base se prefix banata hai (MaxEntries = maxTableCapacity / 32).
std::string encodeFieldSectionPrefix(std::uint64_t requiredInsertCount,
                                     std::uint64_t base, std::size_t maxTableCapacity);

// Prefix padho. MaxEntries = maxTableCapacity / 32, totalInserts = decoder ka
// ab tak ka insert count (RIC isse bada hua to false = blocked/error).
bool decodeFieldSectionPrefix(const std::string& data, std::size_t& pos,
                              std::size_t maxTableCapacity, std::uint64_t totalInserts,
                              std::uint64_t& requiredInsertCount, std::uint64_t& base);

// Encoded Insert Count <-> Required Insert Count ke beech ka conversion.
std::uint64_t encodeInsertCount(std::uint64_t requiredInsertCount, std::size_t maxTableCapacity);
bool decodeInsertCount(std::uint64_t encodedInsertCount, std::size_t maxTableCapacity,
                       std::uint64_t totalInserts, std::uint64_t& requiredInsertCount);

// ---- encoder stream instructions (RFC 9204 §4.3) ----
namespace EncoderInstruction {
std::string setDynamicTableCapacity(std::size_t capacity);
std::string insertWithNameReference(bool staticName, std::uint64_t nameIndex,
                                    const std::string& value, bool huffman = false);
std::string insertWithoutNameReference(const std::string& name, const std::string& value,
                                       bool huffman = false);
std::string duplicate(std::uint64_t relativeIndex);
} // namespace EncoderInstruction

// ---- decoder stream instructions (RFC 9204 §4.4) ----
namespace DecoderInstruction {
std::string sectionAcknowledgement(std::uint64_t streamId);
std::string streamCancellation(std::uint64_t streamId);
std::string insertCountIncrement(std::uint64_t increment);
} // namespace DecoderInstruction

// ---- encoder ----

class Encoder {
public:
    Encoder();

    // Dynamic table ka size (bytes). Instruction encoder stream par jata hai
    // (encoderStream() se lo). 0 = sirf static table.
    void setMaxTableCapacity(std::size_t bytes);
    std::size_t maxTableCapacity() const { return table_.capacity(); }

    void setHuffman(bool on) { huffman_ = on; }
    bool huffman() const { return huffman_; }

    // Dynamic table me ek entry daalo; jo instruction bytes bane wo return
    // (aur encoderStream() me bhi queue ho jate hain).
    // Capacity chhoti ho to khaali string (insert nahi hua).
    std::string insert(const std::string& name, const std::string& value);
    // Sabse purani (relative index 0) entry ki copy.
    std::string duplicate(std::uint64_t relativeIndex);

    // Field section encode karo. Static match -> indexed; dynamic match ->
    // indexed (dynamic); warna literal.
    std::string encode(const std::vector<Field>& fields);
    std::string encodeField(const std::string& name, const std::string& value);

    // Pending encoder-stream bytes (Set Capacity / Insert / Duplicate).
    std::string encoderStream();
    bool hasEncoderStreamData() const { return !encoderStream_.empty(); }

    const DynamicTable& table() const { return table_; }
    // Aakhri encode() me kitni dynamic references bani (test/debug ke liye).
    std::uint64_t lastRequiredInsertCount() const { return lastRic_; }

private:
    DynamicTable table_;
    std::string encoderStream_;
    bool huffman_ = false;
    std::uint64_t lastRic_ = 0;
    std::uint64_t base_ = 0;
    std::vector<std::string> pendingDynamicRefs_;   // is block me dynamic index wale fields

    std::string encodeFieldLine(const std::string& name, const std::string& value);
};

// ---- decoder ----

class Decoder {
public:
    explicit Decoder(std::size_t maxTableCapacity = 0);

    // SETTINGS me aaya QPACK_MAX_TABLE_CAPACITY. Isse zyada capacity ka
    // instruction aaya to error.
    bool setMaxTableCapacity(std::size_t bytes);
    std::size_t maxTableCapacity() const { return maxTableCapacity_; }

    // Encoder stream se aayi bytes feed karo (Set Capacity / Insert / Duplicate).
    // false = corrupt ya capacity se zyada.
    bool feedEncoderStream(const std::string& data);
    // Kitni bytes consume hui (adhura instruction bacha ho to kaam aata hai).
    bool feedEncoderStream(const std::string& data, std::size_t& consumed);

    // Field section decode karo. false = corrupt / blocked (RIC > inserts).
    bool decode(const std::string& block, std::vector<Field>& out);

    // Decoder stream par bhejne wale instructions (Section Acknowledgment etc.)
    std::string takeDecoderStream();

    const DynamicTable& table() const { return table_; }
    std::size_t maxFieldSectionSize() const { return maxFieldSectionSize_; }
    void setMaxFieldSectionSize(std::size_t bytes) { maxFieldSectionSize_ = bytes; }

private:
    DynamicTable table_;
    std::size_t maxTableCapacity_ = 0;
    std::size_t maxFieldSectionSize_ = 0;   // 0 = koi limit nahi
    std::string decoderStream_;
    std::string pending_;                   // adhuri encoder-stream instruction

    bool decodeFieldLine(const std::string& data, std::size_t& pos, std::uint64_t base,
                         std::vector<Field>& out);
};

} // namespace Qpack
} // namespace Http3
} // namespace nova
