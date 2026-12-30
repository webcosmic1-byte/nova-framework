// ============================================================
//  internal: raw DEFLATE (RFC 1951) + CRC32
// ============================================================

#include "Deflate.hpp"

#include <nova/Format/FormatError.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace nova {
namespace format_detail {

namespace {

// ---- length / distance tables (RFC 1951 section 3.2.5) ----
const int kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11, 13, 15, 17, 19, 23, 27,
                          31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const int kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                           2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};

const int kDistBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,
                           33,  49,  65,  97,  129, 193,  257,  385,  513,  769,
                           1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
                            6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

// ============================================================
//  bit writer (LSB-first bytes)
// ============================================================
struct BitWriter {
    std::string out;
    std::uint32_t bitBuf = 0;
    int bitCount = 0;

    void writeBits(std::uint32_t value, int count)   // LSB-first (extra bits / headers)
    {
        bitBuf |= (value & ((1u << count) - 1u)) << bitCount;
        bitCount += count;
        while (bitCount >= 8) {
            out += static_cast<char>(bitBuf & 0xFFu);
            bitBuf >>= 8;
            bitCount -= 8;
        }
    }

    void writeCode(std::uint32_t code, int count)   // Huffman code: MSB-first
    {
        for (int i = count - 1; i >= 0; --i) writeBits((code >> i) & 1u, 1);
    }

    void flush()
    {
        if (bitCount > 0) {
            out += static_cast<char>(bitBuf & 0xFFu);
            bitBuf = 0;
            bitCount = 0;
        }
    }
};

// ============================================================
//  bit reader (LSB-first)
// ============================================================
struct BitReader {
    const std::string& data;
    std::size_t pos = 0;
    std::uint32_t bitBuf = 0;
    int bitCount = 0;

    explicit BitReader(const std::string& d) : data(d) {}

    int bit()
    {
        if (bitCount == 0) {
            if (pos >= data.size()) throw FormatError("Deflate: data adhura");
            bitBuf = static_cast<std::uint8_t>(data[pos++]);
            bitCount = 8;
        }
        const int b = static_cast<int>(bitBuf & 1u);
        bitBuf >>= 1;
        --bitCount;
        return b;
    }

    std::uint32_t bits(int count)
    {
        std::uint32_t value = 0;
        for (int i = 0; i < count; ++i) value |= static_cast<std::uint32_t>(bit()) << i;
        return value;
    }

    void alignByte()
    {
        bitBuf = 0;
        bitCount = 0;
    }

    std::uint8_t byte()
    {
        alignByte();
        if (pos >= data.size()) throw FormatError("Deflate: data adhura");
        return static_cast<std::uint8_t>(data[pos++]);
    }
};

// ============================================================
//  Huffman decode table (puff-style canonical decode)
// ============================================================
struct Huffman {
    int count[16] = {0};
    std::vector<int> symbols;

    static Huffman build(const std::vector<int>& lengths)
    {
        Huffman h;
        for (int len : lengths) {
            if (len < 0 || len > 15) throw FormatError("Deflate: galat code length");
            if (len > 0) ++h.count[len];
        }

        // symbol order: pehle chhoti length wale
        std::vector<int> offsets(16, 0);
        for (int len = 1; len < 16; ++len) offsets[len] = offsets[len - 1] + h.count[len - 1];
        h.symbols.assign(static_cast<std::size_t>(offsets[15] + h.count[15]), 0);

        for (std::size_t sym = 0; sym < lengths.size(); ++sym) {
            const int len = lengths[sym];
            if (len > 0) h.symbols[static_cast<std::size_t>(offsets[len]++)] = static_cast<int>(sym);
        }
        return h;
    }

    int decode(BitReader& reader) const
    {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= 15; ++len) {
            code |= reader.bit();
            const int c = count[len];
            if (code - c < first) return symbols[static_cast<std::size_t>(index + (code - first))];
            index += c;
            first += c;
            first <<= 1;
            code <<= 1;
        }
        throw FormatError("Deflate: galat Huffman code");
    }
};

void fixedTrees(Huffman& lit, Huffman& dist)
{
    std::vector<int> litLengths(288);
    for (int i = 0; i < 144; ++i) litLengths[static_cast<std::size_t>(i)] = 8;
    for (int i = 144; i < 256; ++i) litLengths[static_cast<std::size_t>(i)] = 9;
    for (int i = 256; i < 280; ++i) litLengths[static_cast<std::size_t>(i)] = 7;
    for (int i = 280; i < 288; ++i) litLengths[static_cast<std::size_t>(i)] = 8;
    lit = Huffman::build(litLengths);

    std::vector<int> distLengths(30, 5);
    dist = Huffman::build(distLengths);
}

// repeat code hlit+hdist se aage nikal sakta tha (RFC 1951 me ye galat hai)
void checkRepeat(const std::vector<int>& lengths, int repeat, int total)
{
    if (static_cast<int>(lengths.size()) + repeat > total) {
        throw FormatError("Deflate: code length repeat hlit+hdist se aage ja raha hai");
    }
}

void dynamicTrees(BitReader& r, Huffman& lit, Huffman& dist)
{
    const int hlit = static_cast<int>(r.bits(5)) + 257;
    const int hdist = static_cast<int>(r.bits(5)) + 1;
    const int hclen = static_cast<int>(r.bits(4)) + 4;

    static const int kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

    std::vector<int> codeLengths(19, 0);
    for (int i = 0; i < hclen; ++i) codeLengths[static_cast<std::size_t>(kOrder[i])] = static_cast<int>(r.bits(3));
    const Huffman codeLengthTree = Huffman::build(codeLengths);

    std::vector<int> lengths;
    lengths.reserve(static_cast<std::size_t>(hlit + hdist));

    while (static_cast<int>(lengths.size()) < hlit + hdist) {
        const int sym = codeLengthTree.decode(r);
        if (sym < 16) {
            lengths.push_back(sym);
        } else if (sym == 16) {
            if (lengths.empty()) throw FormatError("Deflate: repeat ke liye koi length nahi");
            const int repeat = 3 + static_cast<int>(r.bits(2));
            checkRepeat(lengths, repeat, hlit + hdist);
            const int previous = lengths.back();
            for (int i = 0; i < repeat; ++i) lengths.push_back(previous);
        } else if (sym == 17) {
            const int repeat = 3 + static_cast<int>(r.bits(3));
            checkRepeat(lengths, repeat, hlit + hdist);
            for (int i = 0; i < repeat; ++i) lengths.push_back(0);
        } else if (sym == 18) {
            const int repeat = 11 + static_cast<int>(r.bits(7));
            checkRepeat(lengths, repeat, hlit + hdist);
            for (int i = 0; i < repeat; ++i) lengths.push_back(0);
        } else {
            throw FormatError("Deflate: galat code length symbol");
        }
    }

    std::vector<int> litLengths(lengths.begin(), lengths.begin() + hlit);
    std::vector<int> distLengths(lengths.begin() + hlit, lengths.end());

    lit = Huffman::build(litLengths);
    dist = Huffman::build(distLengths);
}

void decodeBlock(BitReader& r, const Huffman& lit, const Huffman& dist, std::string& out, std::size_t maxOutput)
{
    for (;;) {
        if (out.size() > maxOutput) throw FormatError("Deflate: output size limit se zyada (bomb?)");
        const int sym = lit.decode(r);
        if (sym < 256) {
            out += static_cast<char>(sym);
            continue;
        }
        if (sym == 256) return;

        const int lengthIndex = sym - 257;
        if (lengthIndex < 0 || lengthIndex >= 29) throw FormatError("Deflate: galat length symbol");
        const int length = kLenBase[lengthIndex] + static_cast<int>(r.bits(kLenExtra[lengthIndex]));

        const int distSym = dist.decode(r);
        if (distSym < 0 || distSym >= 30) throw FormatError("Deflate: galat distance symbol");
        const int distance = kDistBase[distSym] + static_cast<int>(r.bits(kDistExtra[distSym]));

        if (distance <= 0 || static_cast<std::size_t>(distance) > out.size()) {
            throw FormatError("Deflate: distance window se bahar");
        }

        for (int i = 0; i < length; ++i) {
            out += out[out.size() - static_cast<std::size_t>(distance)];
        }
    }
}

// ============================================================
//  deflate: fixed Huffman + greedy LZ77 (hash chain)
// ============================================================
std::uint32_t hash3(const std::string& data, std::size_t pos)
{
    const std::uint32_t a = static_cast<std::uint8_t>(data[pos]);
    const std::uint32_t b = static_cast<std::uint8_t>(data[pos + 1]);
    const std::uint32_t c = static_cast<std::uint8_t>(data[pos + 2]);
    return ((a << 10) ^ (b << 5) ^ c) & 0x7FFFu;
}

void writeLiteral(BitWriter& w, int sym)
{
    if (sym < 144) {
        w.writeCode(static_cast<std::uint32_t>(0x30 + sym), 8);
    } else {
        w.writeCode(static_cast<std::uint32_t>(0x190 + (sym - 144)), 9);
    }
}

void writeSymbol(BitWriter& w, int sym)   // 256..287
{
    if (sym < 280) {
        w.writeCode(static_cast<std::uint32_t>(sym - 256), 7);
    } else {
        w.writeCode(static_cast<std::uint32_t>(0xC0 + (sym - 280)), 8);
    }
}

void writeMatch(BitWriter& w, int length, int distance)
{
    int idx = 0;
    while (idx < 28 && length >= kLenBase[idx + 1]) ++idx;
    writeSymbol(w, 257 + idx);
    if (kLenExtra[idx] > 0) w.writeBits(static_cast<std::uint32_t>(length - kLenBase[idx]), kLenExtra[idx]);

    int dIdx = 0;
    while (dIdx < 29 && distance >= kDistBase[dIdx + 1]) ++dIdx;
    w.writeCode(static_cast<std::uint32_t>(dIdx), 5);   // fixed distance code
    if (kDistExtra[dIdx] > 0) w.writeBits(static_cast<std::uint32_t>(distance - kDistBase[dIdx]), kDistExtra[dIdx]);
}

std::string deflateFixed(const std::string& data)
{
    BitWriter w;
    w.writeBits(1, 1);   // BFINAL
    w.writeBits(1, 2);   // BTYPE = 01 (fixed Huffman)

    std::vector<int> head(1 << 15, -1);
    std::vector<int> prev(data.size(), -1);

    std::size_t i = 0;
    while (i < data.size()) {
        int bestLen = 0;
        int bestDist = 0;

        if (i + 2 < data.size()) {
            const std::uint32_t h = hash3(data, i);
            int candidate = head[static_cast<std::size_t>(h)];
            for (int attempts = 0; candidate >= 0 && attempts < 32; ++attempts) {
                const std::size_t dist = i - static_cast<std::size_t>(candidate);
                if (dist == 0 || dist > 32768) break;

                std::size_t len = 0;
                while (len < 258 && i + len < data.size() && data[static_cast<std::size_t>(candidate) + len] == data[i + len]) {
                    ++len;
                }
                if (static_cast<int>(len) > bestLen) {
                    bestLen = static_cast<int>(len);
                    bestDist = static_cast<int>(dist);
                    if (bestLen >= 258) break;
                }
                candidate = prev[static_cast<std::size_t>(candidate)];
            }

            prev[i] = head[static_cast<std::size_t>(h)];
            head[static_cast<std::size_t>(h)] = static_cast<int>(i);
        }

        if (bestLen >= 3) {
            writeMatch(w, bestLen, bestDist);
            for (int k = 1; k < bestLen; ++k) {
                const std::size_t pos = i + static_cast<std::size_t>(k);
                if (pos + 2 < data.size()) {
                    const std::uint32_t h = hash3(data, pos);
                    prev[pos] = head[static_cast<std::size_t>(h)];
                    head[static_cast<std::size_t>(h)] = static_cast<int>(pos);
                }
            }
            i += static_cast<std::size_t>(bestLen);
        } else {
            writeLiteral(w, static_cast<std::uint8_t>(data[i]));
            ++i;
        }
    }

    writeSymbol(w, 256);   // end of block
    w.flush();
    return w.out;
}

} // namespace

std::string deflateRaw(const std::string& data) { return deflateFixed(data); }

std::string inflateRaw(const std::string& data, std::size_t maxOutput)
{
    BitReader r(data);
    std::string out;

    bool final = false;
    while (!final) {
        final = r.bits(1) != 0;
        const int type = static_cast<int>(r.bits(2));

        if (type == 0) {
            r.alignByte();
            const std::uint16_t lenLo = static_cast<std::uint16_t>(r.byte());
            const std::uint16_t lenHi = static_cast<std::uint16_t>(r.byte());
            const std::uint16_t len = static_cast<std::uint16_t>(lenLo | (lenHi << 8));
            const std::uint16_t nlenLo = static_cast<std::uint16_t>(r.byte());
            const std::uint16_t nlenHi = static_cast<std::uint16_t>(r.byte());
            const std::uint16_t nlen = static_cast<std::uint16_t>(nlenLo | (nlenHi << 8));
            if (static_cast<std::uint16_t>(len ^ 0xFFFF) != nlen) throw FormatError("Deflate: stored block galat");
            if (out.size() + static_cast<std::size_t>(len) > maxOutput) {
                throw FormatError("Deflate: output size limit se zyada (bomb?)");
            }
            for (int i = 0; i < len; ++i) out += static_cast<char>(r.byte());
        } else if (type == 1) {
            Huffman lit;
            Huffman dist;
            fixedTrees(lit, dist);
            decodeBlock(r, lit, dist, out, maxOutput);
        } else if (type == 2) {
            Huffman lit;
            Huffman dist;
            dynamicTrees(r, lit, dist);
            decodeBlock(r, lit, dist, out, maxOutput);
        } else {
            throw FormatError("Deflate: galat block type");
        }
    }
    return out;
}

std::uint32_t crc32(const void* data, std::size_t size)
{
    // magic static: C++11 se thread-safe init
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            t[i] = c;
        }
        return t;
    }();

    std::uint32_t crc = 0xFFFFFFFFu;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) crc = table[(crc ^ bytes[i]) & 0xFFu] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

} // namespace format_detail
} // namespace nova
