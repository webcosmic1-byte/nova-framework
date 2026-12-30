// ============================================================
//  nova::Http::Hpack — HPACK (RFC 7541) implementation
// ============================================================

#include <nova/Http/Hpack.hpp>

#include <algorithm>
#include <cstring>

#include "HpackHuffmanTable.inc"

namespace nova {
namespace Http {
namespace Hpack {

namespace {

const std::size_t kEntryOverhead = 32;   // RFC 7541 §4.1

inline std::size_t entrySize(const std::string& name, const std::string& value)
{
    return name.size() + value.size() + kEntryOverhead;
}

// "name" ke saare matches pehle, phir "name: value" ka exact match.
// Returns 0 = koi nahi mila.
std::size_t findIn(const std::vector<HeaderField>& table, std::size_t base,
                   const std::string& name, const std::string& value, bool wantExact)
{
    for (std::size_t i = 0; i < table.size(); ++i) {
        if (table[i].name != name) continue;
        if (!wantExact) return base + i + 1;
        if (table[i].value == value) return base + i + 1;
    }
    return 0;
}

// Huffman decode trie: har node ke 2 children aur (ho sakta hai) ek symbol.
struct TrieNode {
    int child[2];
    int sym;
    TrieNode() : child{-1, -1}, sym(-1) {}
};

const std::vector<TrieNode>& huffmanTrie()
{
    static const std::vector<TrieNode> trie = []() {
        std::vector<TrieNode> nodes;
        nodes.emplace_back();
        for (int s = 0; s < 257; ++s) {
            const std::uint32_t code = kHuffmanCode[s];
            const int bits = static_cast<int>(kHuffmanBits[s]);
            int node = 0;
            for (int i = bits - 1; i >= 0; --i) {
                const int b = static_cast<int>((code >> i) & 1u);
                if (nodes[static_cast<std::size_t>(node)].child[b] < 0) {
                    nodes[static_cast<std::size_t>(node)].child[b] = static_cast<int>(nodes.size());
                    nodes.emplace_back();
                }
                node = nodes[static_cast<std::size_t>(node)].child[b];
            }
            nodes[static_cast<std::size_t>(node)].sym = s;
        }
        return nodes;
    }();
    return trie;
}

} // namespace

// ============================================================
//  integer (RFC 7541 §5.1)
// ============================================================

std::string encodeInteger(std::uint64_t value, int prefixBits, std::uint8_t firstByteHighBits)
{
    if (prefixBits < 1 || prefixBits > 8) prefixBits = 8;
    const std::uint64_t maxPrefix = (prefixBits == 8) ? 0xFFu : ((1u << prefixBits) - 1u);

    std::string out;
    if (value < maxPrefix) {
        out.push_back(static_cast<char>(firstByteHighBits | static_cast<std::uint8_t>(value)));
        return out;
    }
    out.push_back(static_cast<char>(firstByteHighBits | static_cast<std::uint8_t>(maxPrefix)));
    value -= maxPrefix;
    while (value >= 0x80u) {
        out.push_back(static_cast<char>((value & 0x7Fu) | 0x80u));
        value >>= 7;
    }
    out.push_back(static_cast<char>(value));
    return out;
}

bool decodeInteger(const std::string& data, std::size_t& pos, int prefixBits, std::uint64_t& out)
{
    if (prefixBits < 1 || prefixBits > 8) return false;
    if (pos >= data.size()) return false;
    const std::uint64_t maxPrefix = (prefixBits == 8) ? 0xFFu : ((1u << prefixBits) - 1u);
    const std::uint8_t first = static_cast<std::uint8_t>(data[pos++]) & static_cast<std::uint8_t>(maxPrefix);
    if (first < maxPrefix) {
        out = first;
        return true;
    }
    std::uint64_t value = first;
    int shift = 0;
    for (;;) {
        if (pos >= data.size()) return false;
        const std::uint8_t b = static_cast<std::uint8_t>(data[pos++]);
        if (shift > 56) return false;                     // overflow
        value += static_cast<std::uint64_t>(b & 0x7Fu) << shift;
        if ((b & 0x80u) == 0) break;
        shift += 7;
    }
    out = value;
    return true;
}

// ============================================================
//  Huffman (RFC 7541 Appendix B)
// ============================================================

std::size_t huffmanEncodedLength(const std::string& in)
{
    std::size_t bits = 0;
    for (unsigned char c : in) bits += kHuffmanBits[c];
    return (bits + 7) / 8;
}

std::string huffmanEncode(const std::string& in)
{
    std::string out;
    out.reserve(huffmanEncodedLength(in));
    std::uint64_t acc = 0;
    int accBits = 0;
    for (unsigned char c : in) {
        const int bits = kHuffmanBits[c];
        acc = (acc << bits) | kHuffmanCode[c];
        accBits += bits;
        while (accBits >= 8) {
            accBits -= 8;
            out.push_back(static_cast<char>((acc >> accBits) & 0xFFu));
        }
    }
    if (accBits > 0) {
        // EOS prefix se pad karo (saare 1 bits)
        const int pad = 8 - accBits;
        acc = (acc << pad) | ((1u << pad) - 1u);
        out.push_back(static_cast<char>(acc & 0xFFu));
    }
    return out;
}

bool huffmanDecode(const std::string& in, std::string& out)
{
    const std::vector<TrieNode>& trie = huffmanTrie();
    out.clear();
    int node = 0;
    int bitsSinceSym = 0;
    bool allOnes = true;
    for (unsigned char c : in) {
        for (int i = 7; i >= 0; --i) {
            const int b = (c >> i) & 1;
            const int next = trie[static_cast<std::size_t>(node)].child[b];
            if (next < 0) return false;
            node = next;
            ++bitsSinceSym;
            if (b == 0) allOnes = false;
            const int sym = trie[static_cast<std::size_t>(node)].sym;
            if (sym >= 0) {
                if (sym == 256) return false;             // EOS stream ke andar = error
                out.push_back(static_cast<char>(sym));
                node = 0;
                bitsSinceSym = 0;
                allOnes = true;
            }
        }
    }
    // bacha hua padding: 7 bits se kam aur saare 1 bits (EOS prefix)
    if (node != 0) {
        if (bitsSinceSym > 7 || !allOnes) return false;
    }
    return true;
}

// ============================================================
//  string literal (RFC 7541 §5.2)
// ============================================================

std::string encodeString(const std::string& value, bool huffman)
{
    if (huffman) {
        const std::string encoded = huffmanEncode(value);
        return encodeInteger(encoded.size(), 7, 0x80) + encoded;
    }
    return encodeInteger(value.size(), 7, 0x00) + value;
}

bool decodeString(const std::string& data, std::size_t& pos, std::string& out)
{
    if (pos >= data.size()) return false;
    const bool huffman = (static_cast<std::uint8_t>(data[pos]) & 0x80u) != 0;
    std::uint64_t length = 0;
    if (!decodeInteger(data, pos, 7, length)) return false;
    if (length > data.size() - pos) return false;
    const std::string raw = data.substr(pos, static_cast<std::size_t>(length));
    pos += static_cast<std::size_t>(length);
    if (!huffman) {
        out = raw;
        return true;
    }
    return huffmanDecode(raw, out);
}

// ============================================================
//  static table (RFC 7541 Appendix A)
// ============================================================

const std::vector<HeaderField>& staticTable()
{
    static const std::vector<HeaderField> table = {
        {":authority", ""},
        {":method", "GET"},
        {":method", "POST"},
        {":path", "/"},
        {":path", "/index.html"},
        {":scheme", "http"},
        {":scheme", "https"},
        {":status", "200"},
        {":status", "204"},
        {":status", "206"},
        {":status", "304"},
        {":status", "400"},
        {":status", "404"},
        {":status", "500"},
        {"accept-charset", ""},
        {"accept-encoding", "gzip, deflate"},
        {"accept-language", ""},
        {"accept-ranges", ""},
        {"accept", ""},
        {"access-control-allow-origin", ""},
        {"age", ""},
        {"allow", ""},
        {"authorization", ""},
        {"cache-control", ""},
        {"content-disposition", ""},
        {"content-encoding", ""},
        {"content-language", ""},
        {"content-length", ""},
        {"content-location", ""},
        {"content-range", ""},
        {"content-type", ""},
        {"cookie", ""},
        {"date", ""},
        {"etag", ""},
        {"expect", ""},
        {"expires", ""},
        {"from", ""},
        {"host", ""},
        {"if-match", ""},
        {"if-modified-since", ""},
        {"if-none-match", ""},
        {"if-range", ""},
        {"if-unmodified-since", ""},
        {"last-modified", ""},
        {"link", ""},
        {"location", ""},
        {"max-forwards", ""},
        {"proxy-authenticate", ""},
        {"proxy-authorization", ""},
        {"range", ""},
        {"referer", ""},
        {"refresh", ""},
        {"retry-after", ""},
        {"server", ""},
        {"set-cookie", ""},
        {"strict-transport-security", ""},
        {"transfer-encoding", ""},
        {"user-agent", ""},
        {"vary", ""},
        {"via", ""},
        {"www-authenticate", ""},
    };
    return table;
}

std::size_t staticTableSize() { return staticTable().size(); }

bool staticEntry(std::size_t index, HeaderField& out)
{
    if (index < 1 || index > staticTable().size()) return false;
    out = staticTable()[index - 1];
    return true;
}

// ============================================================
//  Encoder
// ============================================================

Encoder::Encoder(std::size_t maxTableSize) : maxTableSize_(maxTableSize) {}

void Encoder::evictToFit(std::size_t limit)
{
    while (tableSize_ > limit && !table_.empty()) {
        tableSize_ -= entrySize(table_.back().name, table_.back().value);
        table_.pop_back();
    }
}

void Encoder::insert(const std::string& name, const std::string& value)
{
    const std::size_t size = entrySize(name, value);
    if (size > maxTableSize_) {
        // entry khud limit se badi hai -> table khaali, entry nahi ghusegi (RFC 7541 §4.4)
        table_.clear();
        tableSize_ = 0;
        return;
    }
    table_.insert(table_.begin(), HeaderField(name, value));
    tableSize_ += size;
    evictToFit(maxTableSize_);
}

void Encoder::setMaxTableSize(std::size_t bytes)
{
    maxTableSize_ = bytes;
    evictToFit(maxTableSize_);
}

void Encoder::clearTable()
{
    table_.clear();
    tableSize_ = 0;
}

std::string Encoder::encodeSizeUpdate(std::size_t newMax)
{
    if (newMax > maxTableSize_) newMax = maxTableSize_;
    setMaxTableSize(newMax);
    return encodeInteger(newMax, 5, 0x20);
}

std::string Encoder::encodeField(const std::string& name, const std::string& value, Indexing indexing)
{
    // 1) poora match (static + dynamic) -> indexed field
    std::size_t index = findIn(staticTable(), 0, name, value, true);
    if (index == 0) index = findIn(table_, staticTableSize(), name, value, true);
    if (index != 0) return encodeInteger(index, 7, 0x80);

    // 2) sirf name ka match -> literal
    std::size_t nameIndex = findIn(staticTable(), 0, name, value, false);
    if (nameIndex == 0) nameIndex = findIn(table_, staticTableSize(), name, value, false);

    int prefixBits = 4;
    std::uint8_t high = 0x00;
    if (indexing == Indexing::Incremental) {
        prefixBits = 6;
        high = 0x40;
    } else if (indexing == Indexing::NeverIndexed) {
        high = 0x10;
    }

    std::string out = encodeInteger(nameIndex, prefixBits, high);
    if (nameIndex == 0) out += encodeString(name, huffman_);
    out += encodeString(value, huffman_);

    if (indexing == Indexing::Incremental) insert(name, value);
    return out;
}

std::string Encoder::encode(const std::vector<HeaderField>& fields, Indexing indexing)
{
    std::string out;
    for (const HeaderField& f : fields) out += encodeField(f.name, f.value, indexing);
    return out;
}

// ============================================================
//  Decoder
// ============================================================

Decoder::Decoder(std::size_t maxTableSize)
    : maxTableSize_(maxTableSize), allowedMax_(maxTableSize)
{
}

void Decoder::evictToFit(std::size_t limit)
{
    while (tableSize_ > limit && !table_.empty()) {
        tableSize_ -= entrySize(table_.back().name, table_.back().value);
        table_.pop_back();
    }
}

void Decoder::insert(const std::string& name, const std::string& value)
{
    const std::size_t size = entrySize(name, value);
    if (size > maxTableSize_) {
        table_.clear();
        tableSize_ = 0;
        return;
    }
    table_.insert(table_.begin(), HeaderField(name, value));
    tableSize_ += size;
    evictToFit(maxTableSize_);
}

void Decoder::setMaxTableSize(std::size_t bytes)
{
    allowedMax_ = bytes;
    maxTableSize_ = bytes;
    evictToFit(maxTableSize_);
}

void Decoder::clearTable()
{
    table_.clear();
    tableSize_ = 0;
}

bool Decoder::lookup(std::size_t index, HeaderField& out) const
{
    if (index == 0) return false;
    if (index <= staticTable().size()) return staticEntry(index, out);
    const std::size_t dyn = index - staticTable().size() - 1;
    if (dyn >= table_.size()) return false;
    out = table_[dyn];
    return true;
}

bool Decoder::readString(const std::string& block, std::size_t& pos, std::string& out) const
{
    return decodeString(block, pos, out);
}

bool Decoder::decode(const std::string& block, std::vector<HeaderField>& out)
{
    out.clear();
    std::size_t pos = 0;
    bool sawField = false;
    while (pos < block.size()) {
        const std::uint8_t first = static_cast<std::uint8_t>(block[pos]);
        if ((first & 0x80u) != 0) {
            // indexed header field
            std::uint64_t index = 0;
            if (!decodeInteger(block, pos, 7, index)) return false;
            HeaderField f;
            if (!lookup(static_cast<std::size_t>(index), f)) return false;
            out.push_back(std::move(f));
            sawField = true;
        } else if ((first & 0x40u) != 0) {
            // literal with incremental indexing
            std::uint64_t nameIndex = 0;
            if (!decodeInteger(block, pos, 6, nameIndex)) return false;
            HeaderField f;
            if (nameIndex == 0) {
                if (!readString(block, pos, f.name)) return false;
            } else {
                HeaderField named;
                if (!lookup(static_cast<std::size_t>(nameIndex), named)) return false;
                f.name = named.name;
            }
            if (!readString(block, pos, f.value)) return false;
            insert(f.name, f.value);
            out.push_back(std::move(f));
            sawField = true;
        } else if ((first & 0x20u) != 0) {
            // dynamic table size update — sirf block ke shuru me allowed
            if (sawField) return false;
            std::uint64_t newMax = 0;
            if (!decodeInteger(block, pos, 5, newMax)) return false;
            if (newMax > allowedMax_) return false;
            maxTableSize_ = static_cast<std::size_t>(newMax);
            evictToFit(maxTableSize_);
        } else {
            // literal without indexing (0000xxxx) ya never indexed (0001xxxx)
            std::uint64_t nameIndex = 0;
            if (!decodeInteger(block, pos, 4, nameIndex)) return false;
            HeaderField f;
            if (nameIndex == 0) {
                if (!readString(block, pos, f.name)) return false;
            } else {
                HeaderField named;
                if (!lookup(static_cast<std::size_t>(nameIndex), named)) return false;
                f.name = named.name;
            }
            if (!readString(block, pos, f.value)) return false;
            out.push_back(std::move(f));
            sawField = true;
        }
    }
    return true;
}

} // namespace Hpack
} // namespace Http
} // namespace nova
