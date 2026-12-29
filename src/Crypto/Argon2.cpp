// ============================================================
//  nova::Argon2 — implementation (RFC 9106)
//
//  Andar: Blake2b (one-shot), variable-length hash H', aur Argon2 ka
//  memory-filling core (fillBlock / fillSegment / indexAlpha).
//  Reference: P-H-C/phc-winner-argon2 (ref.c + core.c).
// ============================================================

#include <nova/Crypto/Argon2.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Crypto/Hmac.hpp>
#include <nova/Random.hpp>

#include <nova/Encoding/Base64.hpp>

#include <cstring>
#include <string>
#include <vector>

namespace nova {

namespace {

const std::size_t kBlockWords = 128;
const std::size_t kBlockBytes = 1024;
const std::uint32_t kSyncPoints = 4;
const std::uint32_t kVersion = 0x13;   // Argon2 v1.3 (0x13)
const std::size_t kAddressesInBlock = 128;

// ============================================================
//  Blake2b (one-shot, bina key ke)
// ============================================================

const std::uint64_t kBlake2bIV[8] = {0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL,
                                     0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
                                     0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL,
                                     0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL};

const std::uint8_t kSigma[10][16] = {
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
        {14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3},
        {11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4},
        {7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8},
        {9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13},
        {2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9},
        {12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11},
        {13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10},
        {6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5},
        {10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0}};

inline std::uint64_t rotr64(std::uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

inline std::uint64_t loadLE64(const std::uint8_t* p)
{
    std::uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}

inline void storeLE64(std::uint8_t* p, std::uint64_t v)
{
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<std::uint8_t>(v & 0xFFu);
        v >>= 8;
    }
}

inline void blakeG(std::uint64_t& a, std::uint64_t& b, std::uint64_t& c, std::uint64_t& d,
                   std::uint64_t x, std::uint64_t y)
{
    a = a + b + x;
    d = rotr64(d ^ a, 32);
    c = c + d;
    b = rotr64(b ^ c, 24);
    a = a + b + y;
    d = rotr64(d ^ a, 16);
    c = c + d;
    b = rotr64(b ^ c, 63);
}

void blake2bCompress(std::uint64_t h[8], const std::uint64_t t[2], const std::uint8_t* block,
                     bool last)
{
    std::uint64_t m[16];
    std::uint64_t v[16];

    for (int i = 0; i < 16; ++i) m[i] = loadLE64(block + i * 8);
    for (int i = 0; i < 8; ++i) {
        v[i] = h[i];
        v[i + 8] = kBlake2bIV[i];
    }
    v[12] ^= t[0];
    v[13] ^= t[1];
    if (last) v[14] = ~v[14];

    for (int r = 0; r < 12; ++r) {
        const std::uint8_t* s = kSigma[r % 10];
        blakeG(v[0], v[4], v[8], v[12], m[s[0]], m[s[1]]);
        blakeG(v[1], v[5], v[9], v[13], m[s[2]], m[s[3]]);
        blakeG(v[2], v[6], v[10], v[14], m[s[4]], m[s[5]]);
        blakeG(v[3], v[7], v[11], v[15], m[s[6]], m[s[7]]);
        blakeG(v[0], v[5], v[10], v[15], m[s[8]], m[s[9]]);
        blakeG(v[1], v[6], v[11], v[12], m[s[10]], m[s[11]]);
        blakeG(v[2], v[7], v[8], v[13], m[s[12]], m[s[13]]);
        blakeG(v[3], v[4], v[9], v[14], m[s[14]], m[s[15]]);
    }

    for (int i = 0; i < 8; ++i) h[i] ^= v[i] ^ v[i + 8];
}

// outLen 1..64, koi key nahi
void blake2b(std::uint8_t* out, std::size_t outLen, const std::uint8_t* in, std::size_t inLen)
{
    std::uint64_t h[8];
    for (int i = 0; i < 8; ++i) h[i] = kBlake2bIV[i];
    h[0] ^= 0x01010000ULL ^ static_cast<std::uint64_t>(outLen);

    std::uint64_t t[2] = {0, 0};
    std::uint8_t block[128];

    std::size_t offset = 0;
    while (inLen - offset > 128) {
        t[0] += 128;
        if (t[0] < 128) t[1]++;
        blake2bCompress(h, t, in + offset, false);
        offset += 128;
    }

    const std::size_t rest = inLen - offset;
    std::memset(block, 0, sizeof(block));
    if (rest > 0) std::memcpy(block, in + offset, rest);
    t[0] += rest;
    if (t[0] < rest) t[1]++;
    blake2bCompress(h, t, block, true);

    std::uint8_t full[64];
    for (int i = 0; i < 8; ++i) storeLE64(full + i * 8, h[i]);
    std::memcpy(out, full, outLen);
}

// ============================================================
//  H' — Argon2 ka variable-length hash (RFC 9106 section 3.3)
// ============================================================
std::vector<std::uint8_t> blake2bLong(const std::uint8_t* in, std::size_t inLen, std::size_t outLen)
{
    std::vector<std::uint8_t> out(outLen);

    // LE32(outLen) || in
    std::vector<std::uint8_t> buf(4 + inLen);
    buf[0] = static_cast<std::uint8_t>(outLen & 0xFFu);
    buf[1] = static_cast<std::uint8_t>((outLen >> 8) & 0xFFu);
    buf[2] = static_cast<std::uint8_t>((outLen >> 16) & 0xFFu);
    buf[3] = static_cast<std::uint8_t>((outLen >> 24) & 0xFFu);
    if (inLen > 0) std::memcpy(buf.data() + 4, in, inLen);

    if (outLen <= 64) {
        blake2b(out.data(), outLen, buf.data(), buf.size());
        return out;
    }

    // r = ceil(outLen / 32) - 2
    const std::size_t r = (outLen + 31) / 32 - 2;
    std::uint8_t v[64];
    blake2b(v, 64, buf.data(), buf.size());

    std::size_t pos = 0;
    for (std::size_t i = 0; i < r; ++i) {
        std::memcpy(out.data() + pos, v, 32);
        pos += 32;
        if (i + 1 < r) blake2b(v, 64, v, 64);
    }
    blake2b(out.data() + pos, outLen - pos, v, 64);
    return out;
}

// ============================================================
//  Argon2 block + compression function
// ============================================================

struct Block {
    std::uint64_t v[kBlockWords];
};

inline std::uint64_t blamka(std::uint64_t x, std::uint64_t y)
{
    // fBlaMka: x + y + 2 * low32(x) * low32(y)
    return x + y + 2 * (x & 0xFFFFFFFFULL) * (y & 0xFFFFFFFFULL);
}

inline void argonG(std::uint64_t& a, std::uint64_t& b, std::uint64_t& c, std::uint64_t& d)
{
    a = blamka(a, b);
    d = rotr64(d ^ a, 32);
    c = blamka(c, d);
    b = rotr64(b ^ c, 24);
    a = blamka(a, b);
    d = rotr64(d ^ a, 16);
    c = blamka(c, d);
    b = rotr64(b ^ c, 63);
}

inline void argonRound(std::uint64_t& v0, std::uint64_t& v1, std::uint64_t& v2, std::uint64_t& v3,
                       std::uint64_t& v4, std::uint64_t& v5, std::uint64_t& v6, std::uint64_t& v7,
                       std::uint64_t& v8, std::uint64_t& v9, std::uint64_t& v10, std::uint64_t& v11,
                       std::uint64_t& v12, std::uint64_t& v13, std::uint64_t& v14,
                       std::uint64_t& v15)
{
    argonG(v0, v4, v8, v12);
    argonG(v1, v5, v9, v13);
    argonG(v2, v6, v10, v14);
    argonG(v3, v7, v11, v15);
    argonG(v0, v5, v10, v15);
    argonG(v1, v6, v11, v12);
    argonG(v2, v7, v8, v13);
    argonG(v3, v4, v9, v14);
}

// next = (prev ^ ref) [+ next (withXor)] ^ P(prev ^ ref)
void fillBlock(const Block& prev, const Block& ref, Block& next, bool withXor)
{
    Block r;
    Block tmp;

    for (std::size_t i = 0; i < kBlockWords; ++i) r.v[i] = ref.v[i] ^ prev.v[i];
    tmp = r;
    if (withXor) {
        for (std::size_t i = 0; i < kBlockWords; ++i) tmp.v[i] ^= next.v[i];
    }

    // columns
    for (std::size_t i = 0; i < 8; ++i) {
        std::uint64_t* w = r.v + 16 * i;
        argonRound(w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7], w[8], w[9], w[10], w[11], w[12],
                   w[13], w[14], w[15]);
    }

    // rows
    for (std::size_t i = 0; i < 8; ++i) {
        argonRound(r.v[2 * i], r.v[2 * i + 1], r.v[2 * i + 16], r.v[2 * i + 17], r.v[2 * i + 32],
                   r.v[2 * i + 33], r.v[2 * i + 48], r.v[2 * i + 49], r.v[2 * i + 64],
                   r.v[2 * i + 65], r.v[2 * i + 80], r.v[2 * i + 81], r.v[2 * i + 96],
                   r.v[2 * i + 97], r.v[2 * i + 112], r.v[2 * i + 113]);
    }

    for (std::size_t i = 0; i < kBlockWords; ++i) next.v[i] = tmp.v[i] ^ r.v[i];
}

void nextAddresses(Block& addressBlock, Block& inputBlock)
{
    Block zero{};
    inputBlock.v[6]++;
    fillBlock(zero, inputBlock, addressBlock, false);
    fillBlock(zero, addressBlock, addressBlock, false);
}

std::uint32_t indexAlpha(std::uint32_t pass, std::uint32_t slice, std::uint32_t index,
                         std::uint32_t pseudoRand, bool sameLane, std::uint32_t segmentLength,
                         std::uint32_t laneLength)
{
    std::uint32_t referenceAreaSize = 0;

    if (pass == 0) {
        if (slice == 0) {
            referenceAreaSize = index - 1;
        } else if (sameLane) {
            referenceAreaSize = slice * segmentLength + index - 1;
        } else {
            referenceAreaSize = slice * segmentLength + ((index == 0) ? 0xFFFFFFFFu : 0u);
        }
    } else {
        if (sameLane) {
            referenceAreaSize = laneLength - segmentLength + index - 1;
        } else {
            referenceAreaSize = laneLength - segmentLength + ((index == 0) ? 0xFFFFFFFFu : 0u);
        }
    }

    std::uint64_t relativePosition = pseudoRand;
    relativePosition = (relativePosition * relativePosition) >> 32;
    relativePosition = referenceAreaSize - 1 - ((referenceAreaSize * relativePosition) >> 32);

    std::uint32_t startPosition = 0;
    if (pass != 0) {
        startPosition = (slice == kSyncPoints - 1) ? 0 : (slice + 1) * segmentLength;
    }

    return static_cast<std::uint32_t>((startPosition + relativePosition) % laneLength);
}

struct Instance {
    std::vector<Block> memory;
    std::uint32_t passes = 0;
    std::uint32_t lanes = 0;
    std::uint32_t segmentLength = 0;
    std::uint32_t laneLength = 0;
    std::uint32_t memoryBlocks = 0;
    std::uint32_t type = 0;   // 0 d, 1 i, 2 id
};

void fillSegment(Instance& inst, std::uint32_t pass, std::uint32_t lane, std::uint32_t slice)
{
    const bool dataIndependent =
        (inst.type == 1) || (inst.type == 2 && pass == 0 && slice < kSyncPoints / 2);

    Block addressBlock{};
    Block inputBlock{};

    if (dataIndependent) {
        inputBlock.v[0] = pass;
        inputBlock.v[1] = lane;
        inputBlock.v[2] = slice;
        inputBlock.v[3] = inst.memoryBlocks;
        inputBlock.v[4] = inst.passes;
        inputBlock.v[5] = inst.type;
    }

    std::uint32_t startingIndex = 0;
    if (pass == 0 && slice == 0) {
        startingIndex = 2;   // pehle 2 blocks pehle se bane hain
        if (dataIndependent) nextAddresses(addressBlock, inputBlock);
    }

    std::uint32_t currOffset = lane * inst.laneLength + slice * inst.segmentLength + startingIndex;
    std::uint32_t prevOffset = (currOffset % inst.laneLength == 0)
                                   ? (currOffset + inst.laneLength - 1)
                                   : (currOffset - 1);

    for (std::uint32_t i = startingIndex; i < inst.segmentLength; ++i, ++currOffset, ++prevOffset) {
        if (currOffset % inst.laneLength == 1) prevOffset = currOffset - 1;

        std::uint64_t pseudoRand = 0;
        if (dataIndependent) {
            if (i % kAddressesInBlock == 0) nextAddresses(addressBlock, inputBlock);
            pseudoRand = addressBlock.v[i % kAddressesInBlock];
        } else {
            pseudoRand = inst.memory[prevOffset].v[0];
        }

        std::uint32_t refLane = static_cast<std::uint32_t>((pseudoRand >> 32) % inst.lanes);
        if (pass == 0 && slice == 0) refLane = lane;

        const std::uint32_t refIndex = indexAlpha(pass, slice, i,
                                                  static_cast<std::uint32_t>(pseudoRand & 0xFFFFFFFFu),
                                                  refLane == lane, inst.segmentLength, inst.laneLength);

        const Block& refBlock = inst.memory[inst.laneLength * refLane + refIndex];
        Block& currBlock = inst.memory[currOffset];
        fillBlock(inst.memory[prevOffset], refBlock, currBlock, pass != 0);
    }
}

// ---- PHC string ke liye base64 (padding ke bina) ----

std::string b64Encode(const std::uint8_t* data, std::size_t len)
{
    std::string text = Base64::encode(data, len);
    while (!text.empty() && text.back() == '=') text.pop_back();
    return text;
}

bool b64Decode(const std::string& text, std::vector<std::uint8_t>& out)
{
    std::string padded = text;
    while (padded.size() % 4 != 0) padded += '=';
    std::string raw;
    if (!Base64::tryDecode(padded, raw)) return false;
    out.assign(raw.begin(), raw.end());
    return true;
}

void appendLE32(std::vector<std::uint8_t>& buf, std::uint32_t value)
{
    buf.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
}

const char* variantName(Argon2::Variant variant)
{
    switch (variant) {
    case Argon2::Variant::Argon2d: return "argon2d";
    case Argon2::Variant::Argon2i: return "argon2i";
    default: return "argon2id";
    }
}

bool variantFromName(const std::string& name, Argon2::Variant& out)
{
    if (name == "argon2d") { out = Argon2::Variant::Argon2d; return true; }
    if (name == "argon2i") { out = Argon2::Variant::Argon2i; return true; }
    if (name == "argon2id") { out = Argon2::Variant::Argon2id; return true; }
    return false;
}

bool parseUInt(const std::string& text, std::uint32_t& out)
{
    if (text.empty()) return false;
    std::uint64_t value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') return false;
        value = value * 10 + static_cast<std::uint64_t>(ch - '0');
        if (value > 0xFFFFFFFFULL) return false;
    }
    out = static_cast<std::uint32_t>(value);
    return true;
}

// "$argon2id$v=19$m=65536,t=3,p=1$<salt>$<hash>"
struct Encoded {
    Argon2::Variant variant = Argon2::Variant::Argon2id;
    std::uint32_t version = kVersion;
    Argon2::Params params;
    std::vector<std::uint8_t> salt;
    std::vector<std::uint8_t> hash;
};

bool parseEncoded(std::string_view text, Encoded& out)
{
    // '$' ke baad 5 hisse: variant, v=19, m=..,t=..,p=.., salt, hash
    std::vector<std::string> parts;
    std::size_t start = 0;

    if (text.empty() || text[0] != '$') return false;
    start = 1;
    while (start <= text.size()) {
        std::size_t pos = text.find('$', start);
        if (pos == std::string_view::npos) {
            parts.push_back(std::string(text.substr(start)));
            break;
        }
        parts.push_back(std::string(text.substr(start, pos - start)));
        start = pos + 1;
    }

    if (parts.size() != 5) return false;
    if (!variantFromName(parts[0], out.variant)) return false;

    if (parts[1].rfind("v=", 0) != 0) return false;
    if (!parseUInt(parts[1].substr(2), out.version)) return false;
    if (out.version != kVersion) return false;   // v=16 (0x10) verify() me pehle se reject hota tha -> dead branch

    // m=...,t=...,p=...
    std::size_t p1 = parts[2].find(',');
    std::size_t p2 = (p1 == std::string::npos) ? std::string::npos : parts[2].find(',', p1 + 1);
    if (p1 == std::string::npos || p2 == std::string::npos) return false;

    const std::string mPart = parts[2].substr(0, p1);
    const std::string tPart = parts[2].substr(p1 + 1, p2 - p1 - 1);
    const std::string pPart = parts[2].substr(p2 + 1);

    if (mPart.rfind("m=", 0) != 0 || tPart.rfind("t=", 0) != 0 || pPart.rfind("p=", 0) != 0) {
        return false;
    }
    if (!parseUInt(mPart.substr(2), out.params.memoryKiB)) return false;
    if (!parseUInt(tPart.substr(2), out.params.iterations)) return false;
    if (!parseUInt(pPart.substr(2), out.params.parallelism)) return false;

    // attacker-supplied hash string se memory/CPU DoS se bachao
    if (out.params.memoryKiB > 1048576u) return false;     // 1 GiB se zyada
    if (out.params.iterations > 64u) return false;
    if (out.params.parallelism == 0 || out.params.parallelism > 16u) return false;
    // hashLength abhi set nahi hua tha (niche hash decode ke baad hota hai) -> cap kabhi
    // lagti hi nahi thi. Isliye pehle base64 ki lambai par cap lagao (1024 byte = 1368 char),
    // tabhi bada tag bada allocation force nahi kar sakta.
    if (parts[3].size() > 1024u) return false;
    if (parts[4].size() > 1368u) return false;

    if (!b64Decode(parts[3], out.salt)) return false;
    if (!b64Decode(parts[4], out.hash)) return false;
    if (out.hash.empty()) return false;

    out.params.hashLength = static_cast<std::uint32_t>(out.hash.size());
    if (out.params.hashLength > 1024u) return false;   // decoded bytes par bhi cap
    return true;
}

} // namespace

// ============================================================
//  Argon2 — public API
// ============================================================

std::vector<std::uint8_t> Argon2::derive(std::string_view password, std::string_view salt,
                                         const Params& params, Variant variant,
                                         std::string_view secret, std::string_view associatedData)
{
    if (params.parallelism < 1) throw CryptoError("Argon2: parallelism must be >= 1");
    if (params.iterations < 1) throw CryptoError("Argon2: iterations must be >= 1");
    if (params.hashLength < 4) throw CryptoError("Argon2: hashLength must be >= 4");
    // 8 * parallelism uint32 me wrap ho jata tha (parallelism >= 2^29), aur baad me
    // 4 * parallelism bhi 0 ho sakta tha (divide by zero / mPrime 0 -> OOB write).
    // Isliye guard 64-bit me karo: iske baad 4 * parallelism kabhi overflow nahi karta.
    if (static_cast<std::uint64_t>(params.memoryKiB) < 8ULL * params.parallelism) {
        throw CryptoError("Argon2: memoryKiB must be >= 8 * parallelism");
    }
    if (salt.size() < 8) throw CryptoError("Argon2: salt must be at least 8 bytes");

    const std::uint32_t type = static_cast<std::uint32_t>(variant);

    // ---- H0 ----
    std::vector<std::uint8_t> h0Input;
    h0Input.reserve(64 + password.size() + salt.size() + secret.size() + associatedData.size());

    appendLE32(h0Input, params.parallelism);
    appendLE32(h0Input, params.hashLength);
    appendLE32(h0Input, params.memoryKiB);
    appendLE32(h0Input, params.iterations);
    appendLE32(h0Input, kVersion);
    appendLE32(h0Input, type);

    appendLE32(h0Input, static_cast<std::uint32_t>(password.size()));
    h0Input.insert(h0Input.end(), password.begin(), password.end());

    appendLE32(h0Input, static_cast<std::uint32_t>(salt.size()));
    h0Input.insert(h0Input.end(), salt.begin(), salt.end());

    appendLE32(h0Input, static_cast<std::uint32_t>(secret.size()));
    h0Input.insert(h0Input.end(), secret.begin(), secret.end());

    appendLE32(h0Input, static_cast<std::uint32_t>(associatedData.size()));
    h0Input.insert(h0Input.end(), associatedData.begin(), associatedData.end());

    std::uint8_t h0[64];
    blake2b(h0, 64, h0Input.data(), h0Input.size());

    // ---- memory ----
    Instance inst;
    inst.passes = params.iterations;
    inst.lanes = params.parallelism;
    inst.type = type;

    const std::uint32_t mPrime = 4 * params.parallelism * (params.memoryKiB / (4 * params.parallelism));
    inst.memoryBlocks = mPrime;
    inst.laneLength = mPrime / params.parallelism;
    inst.segmentLength = inst.laneLength / kSyncPoints;
    inst.memory.assign(mPrime, Block{});

    // pehle 2 blocks har lane ke: H'(H0 || LE32(0/1) || LE32(lane))
    for (std::uint32_t lane = 0; lane < params.parallelism; ++lane) {
        for (std::uint32_t j = 0; j < 2; ++j) {
            std::vector<std::uint8_t> input(h0, h0 + 64);
            appendLE32(input, j);
            appendLE32(input, lane);
            const auto blockBytes = blake2bLong(input.data(), input.size(), kBlockBytes);
            std::memcpy(inst.memory[lane * inst.laneLength + j].v, blockBytes.data(), kBlockBytes);
        }
    }

    // ---- passes ----
    for (std::uint32_t pass = 0; pass < inst.passes; ++pass) {
        for (std::uint32_t slice = 0; slice < kSyncPoints; ++slice) {
            for (std::uint32_t lane = 0; lane < inst.lanes; ++lane) {
                fillSegment(inst, pass, lane, slice);
            }
        }
    }

    // ---- final: har lane ka aakhri block XOR karo ----
    Block finalBlock = inst.memory[inst.laneLength - 1];
    for (std::uint32_t lane = 1; lane < inst.lanes; ++lane) {
        const Block& last = inst.memory[lane * inst.laneLength + inst.laneLength - 1];
        for (std::size_t i = 0; i < kBlockWords; ++i) finalBlock.v[i] ^= last.v[i];
    }

    return blake2bLong(reinterpret_cast<const std::uint8_t*>(finalBlock.v), kBlockBytes,
                       params.hashLength);
}

std::vector<std::uint8_t> Argon2::derive(std::string_view password, std::string_view salt)
{
    return derive(password, salt, Params{}, Variant::Argon2id);
}

std::string Argon2::hash(std::string_view password, const Params& params, Variant variant)
{
    const auto salt = Random::secureBytes(16);
    const auto tag = derive(password, std::string_view(reinterpret_cast<const char*>(salt.data()), salt.size()),
                            params, variant);

    std::string out = "$";
    out += variantName(variant);
    out += "$v=19$m=";
    out += std::to_string(params.memoryKiB);
    out += ",t=";
    out += std::to_string(params.iterations);
    out += ",p=";
    out += std::to_string(params.parallelism);
    out += '$';
    out += b64Encode(salt.data(), salt.size());
    out += '$';
    out += b64Encode(tag.data(), tag.size());
    return out;
}

std::string Argon2::hash(std::string_view password)
{
    return hash(password, Params{}, Variant::Argon2id);
}

bool Argon2::isHash(std::string_view text)
{
    return text.rfind("$argon2id$", 0) == 0 || text.rfind("$argon2i$", 0) == 0 ||
           text.rfind("$argon2d$", 0) == 0;
}

bool Argon2::verify(std::string_view password, std::string_view encoded)
{
    Encoded parsed;
    if (!parseEncoded(encoded, parsed)) return false;
    if (parsed.version != kVersion) return false;

    // galat / adhure params (jaise bahut chhota salt ya hash) par verify false de —
    // throw nahi karta
    try {
        const auto tag = derive(password,
                                std::string_view(reinterpret_cast<const char*>(parsed.salt.data()),
                                                 parsed.salt.size()),
                                parsed.params, parsed.variant);

        const std::string actual(tag.begin(), tag.end());
        const std::string expected(parsed.hash.begin(), parsed.hash.end());
        return Hmac::equals(actual, expected);
    } catch (const CryptoError&) {
        return false;
    } catch (const std::bad_alloc&) {
        return false;
    }
}

} // namespace nova
