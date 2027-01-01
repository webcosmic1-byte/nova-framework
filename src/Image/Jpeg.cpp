// ============================================================
//  nova::Image — JPEG encoder (baseline, 8-bit, 4:4:4, no restart)
//
//  Sirf LIKHNE ke liye. JPEG padhna support nahi hai.
//
//  Huffman tables: Annex-K ki tables ki jagah ek simple khud ki table
//  use karte hain (DC: 4-bit codes, AC: 8-bit codes) — DHT segment me
//  wahi likhi jaati hai, isliye koi bhi decoder use kar leta hai.
//  Sabse aakhri code all-1s nahi hai (spec ki shart puri).
// ============================================================

#include <nova/Image/Image.hpp>

#include "ImageCodec.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace nova {
namespace image_detail {

namespace {

const double kPi = 3.14159265358979323846;

// ------------------------------------------------------------
//  bit writer (0xFF ke baad 0x00 stuffing)
// ------------------------------------------------------------
class BitWriter {
public:
    std::string out;
    std::uint32_t buffer = 0;
    int bitCount = 0;

    void put(int value, int bits)
    {
        for (int i = bits - 1; i >= 0; --i) {
            buffer = (buffer << 1) | static_cast<std::uint32_t>((value >> i) & 1);
            ++bitCount;
            if (bitCount == 8) {
                const std::uint8_t byte = static_cast<std::uint8_t>(buffer & 0xFF);
                out += static_cast<char>(byte);
                if (byte == 0xFF) out += static_cast<char>(0x00);   // byte stuffing
                buffer = 0;
                bitCount = 0;
            }
        }
    }

    // bache hue bits ko 1 se bhar kar flush karo
    void flush()
    {
        if (bitCount == 0) return;
        put((1 << (8 - bitCount)) - 1, 8 - bitCount);
    }
};

// ------------------------------------------------------------
//  quantisation tables (natural order, Annex K base values)
// ------------------------------------------------------------
const int kQuantLuma[64] = {
    16, 11, 10, 16, 24, 40, 51, 61,
    12, 12, 14, 19, 26, 58, 60, 55,
    14, 13, 16, 24, 40, 57, 69, 56,
    14, 17, 22, 29, 51, 87, 80, 62,
    18, 22, 37, 56, 68, 109, 103, 77,
    24, 35, 55, 64, 81, 104, 113, 92,
    49, 64, 78, 87, 103, 121, 120, 101,
    72, 92, 95, 98, 112, 100, 103, 99};

const int kQuantChroma[64] = {
    17, 18, 24, 47, 99, 99, 99, 99,
    18, 21, 26, 66, 99, 99, 99, 99,
    24, 26, 56, 99, 99, 99, 99, 99,
    47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99};

// zigzag order: zigzag[k] = natural index of k-th coefficient
const int kZigZag[64] = {
    0, 1, 8, 16, 9, 2, 3, 10,
    17, 24, 32, 25, 18, 11, 4, 5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63};

// ------------------------------------------------------------
//  Huffman: DC symbols 0..11 (4-bit codes), AC symbols 162 (8-bit codes)
// ------------------------------------------------------------
const int kDcBits[16] = {0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};   // length 4 par 12 codes
const int kAcBits[16] = {0, 0, 0, 0, 0, 0, 0, 162, 0, 0, 0, 0, 0, 0, 0, 0};  // length 8 par 162 codes

std::vector<int> acSymbols()
{
    std::vector<int> symbols;
    symbols.push_back(0x00);   // EOB
    symbols.push_back(0xF0);   // ZRL (16 zeros)
    for (int run = 0; run <= 15; ++run) {
        for (int size = 1; size <= 10; ++size) {
            const int symbol = (run << 4) | size;
            if (symbol == 0x00 || symbol == 0xF0) continue;
            symbols.push_back(symbol);
        }
    }
    return symbols;
}

int bitLength(int value)
{
    int v = value < 0 ? -value : value;
    int bits = 0;
    while (v > 0) {
        v >>= 1;
        ++bits;
    }
    return bits;
}

// 8x8 DCT (separable, float) — precomputed cosine table
void dct8x8(double block[64], const double cosTable[8][8])
{
    double tmp[64];
    for (int y = 0; y < 8; ++y) {
        for (int u = 0; u < 8; ++u) {
            double sum = 0.0;
            for (int x = 0; x < 8; ++x) sum += block[y * 8 + x] * cosTable[x][u];
            tmp[y * 8 + u] = sum;
        }
    }
    for (int u = 0; u < 8; ++u) {
        for (int v = 0; v < 8; ++v) {
            double sum = 0.0;
            for (int y = 0; y < 8; ++y) sum += tmp[y * 8 + u] * cosTable[y][v];
            block[v * 8 + u] = sum * 0.25 * (u == 0 ? 1.0 / std::sqrt(2.0) : 1.0) *
                               (v == 0 ? 1.0 / std::sqrt(2.0) : 1.0);
        }
    }
}

void putByte(std::string& out, int value) { out += static_cast<char>(value & 0xFF); }
void putWord(std::string& out, int value)
{
    putByte(out, (value >> 8) & 0xFF);
    putByte(out, value & 0xFF);
}

struct ComponentState {
    int dcPredictor = 0;
};

} // namespace

std::string encodeJpeg(const Image& img, int quality)
{
    if (img.empty()) throw ImageError("JPEG encode: image khali hai");
    if (quality < 1) quality = 1;
    if (quality > 100) quality = 100;

    // ---- quantisation tables (quality se scale) ----
    const int scale = quality < 50 ? (5000 / quality) : (200 - quality * 2);
    int qLuma[64];
    int qChroma[64];
    for (int i = 0; i < 64; ++i) {
        int v = (kQuantLuma[i] * scale + 50) / 100;
        if (v < 1) v = 1;
        if (v > 255) v = 255;
        qLuma[i] = v;
        v = (kQuantChroma[i] * scale + 50) / 100;
        if (v < 1) v = 1;
        if (v > 255) v = 255;
        qChroma[i] = v;
    }

    const std::vector<int> acSymbolsList = acSymbols();
    // symbol -> code (code = list me index, kyunki sab codes 8-bit hain)
    int acCode[256];
    for (int i = 0; i < 256; ++i) acCode[i] = -1;
    for (std::size_t i = 0; i < acSymbolsList.size(); ++i) acCode[acSymbolsList[i]] = static_cast<int>(i);

    // cosine table: cosTable[x][u] = cos((2x+1) * u * pi / 16)
    double cosTable[8][8];
    for (int x = 0; x < 8; ++x) {
        for (int u = 0; u < 8; ++u) {
            cosTable[x][u] = std::cos((2.0 * x + 1.0) * u * kPi / 16.0);
        }
    }

    std::string out;
    out += static_cast<char>(0xFF);
    out += static_cast<char>(0xD8);   // SOI

    // ---- APP0 (JFIF) ----
    putByte(out, 0xFF);
    putByte(out, 0xE0);
    putWord(out, 16);
    out += "JFIF";
    putByte(out, 0x00);
    putByte(out, 0x01);   // version 1.1
    putByte(out, 0x01);
    putByte(out, 0x00);   // units: none
    putWord(out, 1);      // x density
    putWord(out, 1);      // y density
    putByte(out, 0);      // thumbnail w
    putByte(out, 0);      // thumbnail h

    // ---- DQT (do tables) ----
    putByte(out, 0xFF);
    putByte(out, 0xDB);
    putWord(out, 2 + 65 * 2);
    putByte(out, 0x00);   // table 0 (luma), 8-bit precision
    for (int k = 0; k < 64; ++k) putByte(out, qLuma[kZigZag[k]]);
    putByte(out, 0x01);   // table 1 (chroma)
    for (int k = 0; k < 64; ++k) putByte(out, qChroma[kZigZag[k]]);

    // ---- SOF0 ----
    putByte(out, 0xFF);
    putByte(out, 0xC0);
    putWord(out, 8 + 3 * 3);
    putByte(out, 8);                       // precision
    putWord(out, img.height);
    putWord(out, img.width);
    putByte(out, 3);                       // components
    putByte(out, 1); putByte(out, 0x11); putByte(out, 0);   // Y:  no subsampling, qtable 0
    putByte(out, 2); putByte(out, 0x11); putByte(out, 1);   // Cb: qtable 1
    putByte(out, 3); putByte(out, 0x11); putByte(out, 1);   // Cr: qtable 1

    // ---- DHT: DC (table 0) ----
    putByte(out, 0xFF);
    putByte(out, 0xC4);
    putWord(out, 2 + 1 + 16 + 12);
    putByte(out, 0x00);   // class 0 (DC), id 0
    for (int i = 0; i < 16; ++i) putByte(out, kDcBits[i]);
    for (int i = 0; i < 12; ++i) putByte(out, i);

    // ---- DHT: AC (table 0) ----
    putByte(out, 0xFF);
    putByte(out, 0xC4);
    putWord(out, 2 + 1 + 16 + static_cast<int>(acSymbolsList.size()));
    putByte(out, 0x10);   // class 1 (AC), id 0
    for (int i = 0; i < 16; ++i) putByte(out, kAcBits[i]);
    for (std::size_t i = 0; i < acSymbolsList.size(); ++i) putByte(out, acSymbolsList[i]);

    // ---- SOS ----
    putByte(out, 0xFF);
    putByte(out, 0xDA);
    putWord(out, 6 + 2 * 3);
    putByte(out, 3);
    putByte(out, 1); putByte(out, 0x00);   // Y: DC table 0, AC table 0
    putByte(out, 2); putByte(out, 0x00);
    putByte(out, 3); putByte(out, 0x00);
    putByte(out, 0);    // Ss
    putByte(out, 63);   // Se
    putByte(out, 0);    // Ah / Al

    // ---- entropy coded data ----
    BitWriter writer;
    ComponentState state[3];

    const int blocksX = (img.width + 7) / 8;
    const int blocksY = (img.height + 7) / 8;

    double block[64];
    double samples[64];

    for (int by = 0; by < blocksY; ++by) {
        for (int bx = 0; bx < blocksX; ++bx) {
            // ek MCU = 3 blocks (Y, Cb, Cr), sab 4:4:4
            for (int component = 0; component < 3; ++component) {
                for (int y = 0; y < 8; ++y) {
                    const int py = by * 8 + y;
                    const int cy = py < img.height ? py : img.height - 1;
                    for (int x = 0; x < 8; ++x) {
                        const int px = bx * 8 + x;
                        const int cx = px < img.width ? px : img.width - 1;
                        const Image::Color c = img.getPixel(cx, cy);
                        double value = 0.0;
                        if (component == 0) {
                            value = 0.299 * c.r + 0.587 * c.g + 0.114 * c.b;
                        } else if (component == 1) {
                            value = -0.168736 * c.r - 0.331264 * c.g + 0.5 * c.b + 128.0;
                        } else {
                            value = 0.5 * c.r - 0.418688 * c.g - 0.081312 * c.b + 128.0;
                        }
                        if (value < 0.0) value = 0.0;
                        if (value > 255.0) value = 255.0;
                        samples[y * 8 + x] = value - 128.0;   // level shift
                    }
                }

                for (int i = 0; i < 64; ++i) block[i] = samples[i];
                dct8x8(block, cosTable);

                const int* quant = component == 0 ? qLuma : qChroma;
                int coefficients[64];
                for (int k = 0; k < 64; ++k) {
                    const int natural = kZigZag[k];
                    const double scaled = block[natural] / static_cast<double>(quant[natural]);
                    coefficients[k] = static_cast<int>(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
                }

                // DC ko ±1023 par clamp karte hain taaki diff 11 bit se bada na ho
                if (coefficients[0] > 1023) coefficients[0] = 1023;
                if (coefficients[0] < -1023) coefficients[0] = -1023;

                // ---- DC ----
                const int diff = coefficients[0] - state[component].dcPredictor;
                state[component].dcPredictor = coefficients[0];
                const int dcSize = bitLength(diff);
                if (dcSize > 11) throw ImageError("JPEG encode: DC difference bahut bada hai");
                writer.put(dcSize, 4);   // DC table: symbol i ka code i (4 bits)
                if (dcSize > 0) {
                    const int bits = diff < 0 ? diff + ((1 << dcSize) - 1) : diff;
                    writer.put(bits, dcSize);
                }

                // ---- AC ----
                int run = 0;
                for (int k = 1; k < 64; ++k) {
                    int value = coefficients[k];
                    if (value == 0) {
                        ++run;
                        continue;
                    }
                    while (run > 15) {
                        writer.put(acCode[0xF0], 8);   // ZRL (16 zeros)
                        run -= 16;
                    }
                    int size = bitLength(value);
                    if (size > 10) {
                        // itna bada coefficient quant ke baad bhi bacha -> clamp
                        if (value > 0) {
                            value = 1023;
                        } else {
                            value = -1023;
                        }
                        size = 10;
                    }
                    const int symbol = (run << 4) | size;
                    const int code = acCode[symbol];
                    if (code < 0) throw ImageError("JPEG encode: AC symbol table me nahi hai");
                    writer.put(code, 8);
                    const int bits = value < 0 ? value + ((1 << size) - 1) : value;
                    writer.put(bits, size);
                    run = 0;
                }
                if (run > 0) writer.put(acCode[0x00], 8);   // EOB
            }
        }
    }

    writer.flush();
    out += writer.out;

    putByte(out, 0xFF);
    putByte(out, 0xD9);   // EOI
    return out;
}

} // namespace image_detail
} // namespace nova
