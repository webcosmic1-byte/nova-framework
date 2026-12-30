// ============================================================
//  nova::Aes — implementation (FIPS 197 + FIPS 800-38A/D)
//
//  AES block cipher (128/192/256) + CBC, CTR, GCM modes.
//  S-box runtime par GF(2^8) se banta hai (table me typo ka risk nahi).
// ============================================================

#include <nova/Crypto/Aes.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Crypto/Hmac.hpp>

#include <cstring>
#include <vector>

namespace nova {

namespace {

// ---- GF(2^8) math (AES polynomial: x^8 + x^4 + x^3 + x + 1 -> 0x11B) ----

inline std::uint8_t xtime(std::uint8_t x)
{
    return static_cast<std::uint8_t>((x << 1) ^ ((x & 0x80u) ? 0x1Bu : 0x00u));
}

inline std::uint8_t gfMul(std::uint8_t a, std::uint8_t b)
{
    std::uint8_t result = 0;
    while (b != 0) {
        if (b & 1u) result ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return result;
}

std::uint8_t gfPow(std::uint8_t base, int exp)
{
    std::uint8_t result = 1;
    while (exp > 0) {
        if (exp & 1) result = gfMul(result, base);
        base = gfMul(base, base);
        exp >>= 1;
    }
    return result;
}

inline std::uint8_t rotl8(std::uint8_t x, int n)
{
    return static_cast<std::uint8_t>((x << n) | (x >> (8 - n)));
}

struct Tables {
    std::uint8_t sbox[256];
    std::uint8_t invSbox[256];

    Tables()
    {
        for (int i = 0; i < 256; ++i) {
            // multiplicative inverse (0 ka inverse 0) + affine transform
            const std::uint8_t inv = (i == 0) ? 0 : gfPow(static_cast<std::uint8_t>(i), 254);
            const std::uint8_t s = static_cast<std::uint8_t>(
                inv ^ rotl8(inv, 1) ^ rotl8(inv, 2) ^ rotl8(inv, 3) ^ rotl8(inv, 4) ^ 0x63u);
            sbox[i] = s;
            invSbox[s] = static_cast<std::uint8_t>(i);
        }
    }
};

const Tables& tables()
{
    static const Tables t;
    return t;
}

// ---- AES state helpers (column-major: state[r + 4*c]) ----

void subBytes(std::uint8_t state[16], const std::uint8_t sbox[256])
{
    for (int i = 0; i < 16; ++i) state[i] = sbox[state[i]];
}

void shiftRows(std::uint8_t state[16])
{
    // row 1: left 1, row 2: left 2, row 3: left 3
    std::uint8_t t = state[1];
    state[1] = state[5];
    state[5] = state[9];
    state[9] = state[13];
    state[13] = t;

    t = state[2];
    state[2] = state[10];
    state[10] = t;
    t = state[6];
    state[6] = state[14];
    state[14] = t;

    t = state[15];
    state[15] = state[11];
    state[11] = state[7];
    state[7] = state[3];
    state[3] = t;
}

void invShiftRows(std::uint8_t state[16])
{
    std::uint8_t t = state[13];
    state[13] = state[9];
    state[9] = state[5];
    state[5] = state[1];
    state[1] = t;

    t = state[2];
    state[2] = state[10];
    state[10] = t;
    t = state[6];
    state[6] = state[14];
    state[14] = t;

    t = state[3];
    state[3] = state[7];
    state[7] = state[11];
    state[11] = state[15];
    state[15] = t;
}

void mixColumns(std::uint8_t state[16])
{
    for (int c = 0; c < 4; ++c) {
        std::uint8_t* col = state + c * 4;
        const std::uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
        col[0] = static_cast<std::uint8_t>(gfMul(a0, 2) ^ gfMul(a1, 3) ^ a2 ^ a3);
        col[1] = static_cast<std::uint8_t>(a0 ^ gfMul(a1, 2) ^ gfMul(a2, 3) ^ a3);
        col[2] = static_cast<std::uint8_t>(a0 ^ a1 ^ gfMul(a2, 2) ^ gfMul(a3, 3));
        col[3] = static_cast<std::uint8_t>(gfMul(a0, 3) ^ a1 ^ a2 ^ gfMul(a3, 2));
    }
}

void invMixColumns(std::uint8_t state[16])
{
    for (int c = 0; c < 4; ++c) {
        std::uint8_t* col = state + c * 4;
        const std::uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
        col[0] = static_cast<std::uint8_t>(gfMul(a0, 14) ^ gfMul(a1, 11) ^ gfMul(a2, 13) ^ gfMul(a3, 9));
        col[1] = static_cast<std::uint8_t>(gfMul(a0, 9) ^ gfMul(a1, 14) ^ gfMul(a2, 11) ^ gfMul(a3, 13));
        col[2] = static_cast<std::uint8_t>(gfMul(a0, 13) ^ gfMul(a1, 9) ^ gfMul(a2, 14) ^ gfMul(a3, 11));
        col[3] = static_cast<std::uint8_t>(gfMul(a0, 11) ^ gfMul(a1, 13) ^ gfMul(a2, 9) ^ gfMul(a3, 14));
    }
}

inline std::uint32_t subWord(std::uint32_t w, const std::uint8_t sbox[256])
{
    return (static_cast<std::uint32_t>(sbox[(w >> 24) & 0xFFu]) << 24) |
           (static_cast<std::uint32_t>(sbox[(w >> 16) & 0xFFu]) << 16) |
           (static_cast<std::uint32_t>(sbox[(w >> 8) & 0xFFu]) << 8) |
           static_cast<std::uint32_t>(sbox[w & 0xFFu]);
}

inline std::uint32_t rotWord(std::uint32_t w) { return (w << 8) | (w >> 24); }

inline std::uint8_t rcon(std::uint8_t prev)
{
    return xtime(prev);   // 0x01, 0x02, 0x04, ...
}

} // namespace

// ============================================================
//  Aes (block cipher)
// ============================================================

Aes::Aes(std::string_view key)
{
    if (key.size() != 16 && key.size() != 24 && key.size() != 32) {
        throw CryptoError("Aes: key must be 16, 24 or 32 bytes");
    }

    const int nk = static_cast<int>(key.size() / 4);   // 4, 6, 8 words
    rounds_ = nk + 6;                                  // 10, 12, 14
    const int totalWords = 4 * (rounds_ + 1);
    const auto& sbox = tables().sbox;

    for (int i = 0; i < nk; ++i) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(key.data()) + i * 4;
        roundKeys_[i] = (static_cast<std::uint32_t>(p[0]) << 24) |
                        (static_cast<std::uint32_t>(p[1]) << 16) |
                        (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
    }

    std::uint8_t rc = 0x01;
    for (int i = nk; i < totalWords; ++i) {
        std::uint32_t temp = roundKeys_[i - 1];
        if (i % nk == 0) {
            temp = subWord(rotWord(temp), sbox) ^ (static_cast<std::uint32_t>(rc) << 24);
            rc = rcon(rc);
        } else if (nk > 6 && i % nk == 4) {
            temp = subWord(temp, sbox);
        }
        roundKeys_[i] = roundKeys_[i - nk] ^ temp;
    }
}

std::size_t Aes::keySize() const { return static_cast<std::size_t>((rounds_ - 6) * 4); }

int Aes::rounds() const { return rounds_; }

void Aes::encryptBlock(const std::uint8_t in[blockSize], std::uint8_t out[blockSize]) const
{
    const auto& sbox = tables().sbox;
    std::uint8_t state[16];
    std::memcpy(state, in, 16);

    auto addRoundKey = [this](std::uint8_t* st, int round) {
        for (int c = 0; c < 4; ++c) {
            const std::uint32_t w = roundKeys_[round * 4 + c];
            st[c * 4 + 0] ^= static_cast<std::uint8_t>(w >> 24);
            st[c * 4 + 1] ^= static_cast<std::uint8_t>(w >> 16);
            st[c * 4 + 2] ^= static_cast<std::uint8_t>(w >> 8);
            st[c * 4 + 3] ^= static_cast<std::uint8_t>(w);
        }
    };

    addRoundKey(state, 0);
    for (int round = 1; round < rounds_; ++round) {
        subBytes(state, sbox);
        shiftRows(state);
        mixColumns(state);
        addRoundKey(state, round);
    }
    subBytes(state, sbox);
    shiftRows(state);
    addRoundKey(state, rounds_);

    std::memcpy(out, state, 16);
}

void Aes::decryptBlock(const std::uint8_t in[blockSize], std::uint8_t out[blockSize]) const
{
    const auto& invSbox = tables().invSbox;
    std::uint8_t state[16];
    std::memcpy(state, in, 16);

    auto addRoundKey = [this](std::uint8_t* st, int round) {
        for (int c = 0; c < 4; ++c) {
            const std::uint32_t w = roundKeys_[round * 4 + c];
            st[c * 4 + 0] ^= static_cast<std::uint8_t>(w >> 24);
            st[c * 4 + 1] ^= static_cast<std::uint8_t>(w >> 16);
            st[c * 4 + 2] ^= static_cast<std::uint8_t>(w >> 8);
            st[c * 4 + 3] ^= static_cast<std::uint8_t>(w);
        }
    };

    addRoundKey(state, rounds_);
    for (int round = rounds_ - 1; round > 0; --round) {
        invShiftRows(state);
        subBytes(state, invSbox);
        addRoundKey(state, round);
        invMixColumns(state);
    }
    invShiftRows(state);
    subBytes(state, invSbox);
    addRoundKey(state, 0);

    std::memcpy(out, state, 16);
}

// ============================================================
//  AesCbc
// ============================================================

std::string AesCbc::encrypt(std::string_view plaintext, std::string_view key, std::string_view iv,
                            bool padding)
{
    if (iv.size() != 16) throw CryptoError("AesCbc: iv must be 16 bytes");

    const Aes aes(key);

    std::string data(plaintext);
    if (padding) {
        const std::size_t pad = 16 - (data.size() % 16);
        data.append(pad, static_cast<char>(pad));
    } else if (data.empty() || data.size() % 16 != 0) {
        // khaali plaintext -> khaali ciphertext, par decrypt("") throw karta hai — pair symmetric rakho
        throw CryptoError("AesCbc: plaintext must be a non-empty multiple of 16 bytes (padding=false)");
    }

    std::string out;
    out.resize(data.size());

    std::uint8_t chain[16];
    std::memcpy(chain, iv.data(), 16);

    for (std::size_t offset = 0; offset < data.size(); offset += 16) {
        std::uint8_t block[16];
        for (int i = 0; i < 16; ++i) {
            block[i] = static_cast<std::uint8_t>(data[offset + i]) ^ chain[i];
        }
        std::uint8_t encrypted[16];
        aes.encryptBlock(block, encrypted);
        std::memcpy(chain, encrypted, 16);
        std::memcpy(&out[offset], encrypted, 16);
    }
    return out;
}

std::string AesCbc::decrypt(std::string_view ciphertext, std::string_view key, std::string_view iv)
{
    if (iv.size() != 16) throw CryptoError("AesCbc: iv must be 16 bytes");
    if (ciphertext.empty() || ciphertext.size() % 16 != 0) {
        throw CryptoError("AesCbc: ciphertext must be a non-empty multiple of 16 bytes");
    }

    const Aes aes(key);

    std::string out;
    out.resize(ciphertext.size());

    std::uint8_t chain[16];
    std::memcpy(chain, iv.data(), 16);

    for (std::size_t offset = 0; offset < ciphertext.size(); offset += 16) {
        std::uint8_t decrypted[16];
        aes.decryptBlock(reinterpret_cast<const std::uint8_t*>(ciphertext.data() + offset), decrypted);

        for (int i = 0; i < 16; ++i) {
            out[offset + i] = static_cast<char>(decrypted[i] ^ chain[i]);
        }
        std::memcpy(chain, ciphertext.data() + offset, 16);
    }

    // PKCS#7 padding check.
    // Padding oracle se bachne ke liye: (a) ek hi error message har failure par,
    // (b) saare pad bytes check hote hain (early exit nahi -> timing se pata nahi
    // chalta ki kitne bytes sahi the), (c) pad ki validity aur pad-length ka
    // check bhi ek hi boolean me fold hota hai.
    const std::size_t pad = static_cast<std::uint8_t>(out.back());
    unsigned bad = (pad == 0 || pad > 16 || pad > out.size()) ? 1u : 0u;
    if (bad == 0) {
        for (std::size_t i = out.size() - pad; i < out.size(); ++i) {
            bad |= (static_cast<std::uint8_t>(out[i]) != pad) ? 1u : 0u;
        }
    }
    if (bad != 0) {
        throw CryptoError("AesCbc: decrypt failed (bad padding, key ya iv)");
    }
    out.resize(out.size() - pad);
    return out;
}

// ============================================================
//  AesCbc::seal / open — encrypt-then-MAC (HMAC-SHA256)
// ============================================================

std::string AesCbc::seal(std::string_view plaintext, std::string_view key, std::string_view iv)
{
    if (iv.size() != 16) throw CryptoError("AesCbc: iv must be 16 bytes");
    const std::string ciphertext = encrypt(plaintext, key, iv);

    // MAC = HMAC-SHA256(iv || ciphertext), key se derive ki hui mac key
    std::string macKey(key);
    macKey += "nova::AesCbc::mac";
    std::string macInput(iv);
    macInput += ciphertext;
    const std::vector<std::uint8_t> mac = Hmac::sha256(macKey, macInput);

    std::string out(iv);
    out += ciphertext;
    out.append(reinterpret_cast<const char*>(mac.data()), mac.size());
    return out;
}

std::string AesCbc::open(std::string_view sealed, std::string_view key)
{
    // sealed = 16-byte iv || ciphertext || 32-byte tag
    if (sealed.size() < 16 + 16 + 32) throw CryptoError("AesCbc: open failed (sealed data chhota hai)");
    const std::string_view iv = sealed.substr(0, 16);
    const std::string_view body = sealed.substr(16, sealed.size() - 16 - 32);
    const std::string_view tag = sealed.substr(sealed.size() - 32, 32);

    std::string macKey(key);
    macKey += "nova::AesCbc::mac";
    std::string macInput(iv);
    macInput += std::string(body);
    const std::vector<std::uint8_t> mac = Hmac::sha256(macKey, macInput);
    const std::string expected(reinterpret_cast<const char*>(mac.data()), mac.size());

    // tag pehle check (decrypt se pehle) — constant-time compare
    if (!Hmac::equals(expected, std::string(tag))) {
        throw CryptoError("AesCbc: open failed (MAC match nahi hua)");
    }
    return decrypt(body, key, iv);
}

// ============================================================
//  AesCtr
// ============================================================

namespace {

std::string ctrCrypt(std::string_view data, std::string_view key, std::string_view nonce)
{
    if (nonce.size() != 16) throw CryptoError("AesCtr: nonce must be 16 bytes (initial counter block)");

    const Aes aes(key);

    std::uint8_t counter[16];
    std::memcpy(counter, nonce.data(), 16);

    std::string out;
    out.resize(data.size());

    std::size_t offset = 0;
    while (offset < data.size()) {
        std::uint8_t keystream[16];
        aes.encryptBlock(counter, keystream);

        const std::size_t take = (data.size() - offset < 16) ? (data.size() - offset) : 16;
        for (std::size_t i = 0; i < take; ++i) {
            out[offset + i] = static_cast<char>(static_cast<std::uint8_t>(data[offset + i]) ^ keystream[i]);
        }

        // counter block ko big-endian 128-bit +1
        for (int i = 15; i >= 0; --i) {
            if (++counter[i] != 0) break;
        }
        offset += take;
    }
    return out;
}

} // namespace

std::string AesCtr::encrypt(std::string_view plaintext, std::string_view key, std::string_view nonce)
{
    return ctrCrypt(plaintext, key, nonce);
}

std::string AesCtr::decrypt(std::string_view ciphertext, std::string_view key, std::string_view nonce)
{
    return ctrCrypt(ciphertext, key, nonce);
}

// ============================================================
//  AesGcm (NIST SP 800-38D)
// ============================================================

namespace {

// GF(2^128) multiply — GCM ka GHASH (bit-reversed convention)
void ghashMultiply(const std::uint8_t x[16], const std::uint8_t h[16], std::uint8_t out[16])
{
    // z = 0, v = h
    std::uint8_t z[16] = {0};
    std::uint8_t v[16];
    std::memcpy(v, h, 16);

    for (int i = 0; i < 128; ++i) {
        const std::uint8_t byte = x[i / 8];
        const bool bit = ((byte >> (7 - (i % 8))) & 1u) != 0;
        if (bit) {
            for (int k = 0; k < 16; ++k) z[k] ^= v[k];
        }

        // v = v >> 1; agar LSB tha to v ^= R (0xE1 << 120)
        const bool lsb = (v[15] & 1u) != 0;
        for (int k = 15; k > 0; --k) {
            v[k] = static_cast<std::uint8_t>((v[k] >> 1) | (v[k - 1] << 7));
        }
        v[0] >>= 1;
        if (lsb) v[0] ^= 0xE1u;
    }

    std::memcpy(out, z, 16);
}

void ghashUpdate(std::uint8_t y[16], const std::uint8_t h[16], const std::uint8_t* data,
                 std::size_t len)
{
    std::size_t offset = 0;
    while (offset < len) {
        const std::size_t take = (len - offset < 16) ? (len - offset) : 16;
        for (std::size_t i = 0; i < take; ++i) y[i] ^= data[offset + i];
        std::uint8_t product[16];
        ghashMultiply(y, h, product);
        std::memcpy(y, product, 16);
        offset += take;
    }
}

void incrementCounter(std::uint8_t counter[16])
{
    // aakhri 4 byte big-endian counter (GCM ka standard inc32)
    for (int i = 15; i >= 12; --i) {
        if (++counter[i] != 0) break;
    }
}

} // namespace

AesGcm::Result AesGcm::encrypt(std::string_view plaintext, std::string_view key,
                               std::string_view nonce, std::string_view aad)
{
    if (nonce.empty()) throw CryptoError("AesGcm: nonce must not be empty");
    if (nonce.size() > 0xFFFFFFFFu) throw CryptoError("AesGcm: nonce too long");

    const Aes aes(key);

    // H = E(K, 0^128)
    std::uint8_t zero[16] = {0};
    std::uint8_t h[16];
    aes.encryptBlock(zero, h);

    // J0
    std::uint8_t j0[16] = {0};
    if (nonce.size() == 12) {
        std::memcpy(j0, nonce.data(), 12);
        j0[15] = 1;
    } else {
        // J0 = GHASH(H, {}, nonce) || len(nonce) in bits
        ghashUpdate(j0, h, reinterpret_cast<const std::uint8_t*>(nonce.data()), nonce.size());
        const std::uint64_t bitLength = static_cast<std::uint64_t>(nonce.size()) * 8;
        std::uint8_t lengthBlock[16] = {0};
        for (int i = 0; i < 8; ++i) {
            lengthBlock[8 + i] = static_cast<std::uint8_t>(bitLength >> (56 - i * 8));
        }
        ghashUpdate(j0, h, lengthBlock, 16);
    }

    // counter = inc32(J0)
    std::uint8_t counter[16];
    std::memcpy(counter, j0, 16);
    incrementCounter(counter);

    Result result;
    result.ciphertext.resize(plaintext.size());

    std::size_t offset = 0;
    while (offset < plaintext.size()) {
        std::uint8_t keystream[16];
        aes.encryptBlock(counter, keystream);
        const std::size_t take =
            (plaintext.size() - offset < 16) ? (plaintext.size() - offset) : 16;
        for (std::size_t i = 0; i < take; ++i) {
            result.ciphertext[offset + i] =
                static_cast<char>(static_cast<std::uint8_t>(plaintext[offset + i]) ^ keystream[i]);
        }
        incrementCounter(counter);
        offset += take;
    }

    // GHASH over AAD || ciphertext || lengths
    std::uint8_t ghash[16] = {0};
    if (!aad.empty()) {
        ghashUpdate(ghash, h, reinterpret_cast<const std::uint8_t*>(aad.data()), aad.size());
    }
    if (!result.ciphertext.empty()) {
        ghashUpdate(ghash, h, reinterpret_cast<const std::uint8_t*>(result.ciphertext.data()),
                    result.ciphertext.size());
    }

    std::uint8_t lengthBlock[16] = {0};
    const std::uint64_t aadBits = static_cast<std::uint64_t>(aad.size()) * 8;
    const std::uint64_t ctBits = static_cast<std::uint64_t>(result.ciphertext.size()) * 8;
    for (int i = 0; i < 8; ++i) {
        lengthBlock[i] = static_cast<std::uint8_t>(aadBits >> (56 - i * 8));
        lengthBlock[8 + i] = static_cast<std::uint8_t>(ctBits >> (56 - i * 8));
    }
    ghashUpdate(ghash, h, lengthBlock, 16);

    // tag = GHASH ^ E(K, J0)
    std::uint8_t tagMask[16];
    aes.encryptBlock(j0, tagMask);
    result.tag.resize(16);
    for (int i = 0; i < 16; ++i) {
        result.tag[i] = static_cast<char>(ghash[i] ^ tagMask[i]);
    }

    return result;
}

std::string AesGcm::decrypt(std::string_view ciphertext, std::string_view tag,
                            std::string_view key, std::string_view nonce, std::string_view aad)
{
    if (tag.size() != tagSize) throw CryptoError("AesGcm: tag must be 16 bytes");

    const Aes aes(key);

    std::uint8_t zero[16] = {0};
    std::uint8_t h[16];
    aes.encryptBlock(zero, h);

    std::uint8_t j0[16] = {0};
    if (nonce.size() == 12) {
        std::memcpy(j0, nonce.data(), 12);
        j0[15] = 1;
    } else {
        if (nonce.empty()) throw CryptoError("AesGcm: nonce must not be empty");
        ghashUpdate(j0, h, reinterpret_cast<const std::uint8_t*>(nonce.data()), nonce.size());
        const std::uint64_t bitLength = static_cast<std::uint64_t>(nonce.size()) * 8;
        std::uint8_t lengthBlock[16] = {0};
        for (int i = 0; i < 8; ++i) {
            lengthBlock[8 + i] = static_cast<std::uint8_t>(bitLength >> (56 - i * 8));
        }
        ghashUpdate(j0, h, lengthBlock, 16);
    }

    // pehle tag check — galat ho to plaintext nikaalte hi nahi
    std::uint8_t ghash[16] = {0};
    if (!aad.empty()) {
        ghashUpdate(ghash, h, reinterpret_cast<const std::uint8_t*>(aad.data()), aad.size());
    }
    if (!ciphertext.empty()) {
        ghashUpdate(ghash, h, reinterpret_cast<const std::uint8_t*>(ciphertext.data()),
                    ciphertext.size());
    }

    std::uint8_t lengthBlock[16] = {0};
    const std::uint64_t aadBits = static_cast<std::uint64_t>(aad.size()) * 8;
    const std::uint64_t ctBits = static_cast<std::uint64_t>(ciphertext.size()) * 8;
    for (int i = 0; i < 8; ++i) {
        lengthBlock[i] = static_cast<std::uint8_t>(aadBits >> (56 - i * 8));
        lengthBlock[8 + i] = static_cast<std::uint8_t>(ctBits >> (56 - i * 8));
    }
    ghashUpdate(ghash, h, lengthBlock, 16);

    std::uint8_t tagMask[16];
    aes.encryptBlock(j0, tagMask);

    std::string expectedTag(16, '\0');
    for (int i = 0; i < 16; ++i) expectedTag[i] = static_cast<char>(ghash[i] ^ tagMask[i]);

    if (!Hmac::equals(expectedTag, tag)) {
        throw CryptoError("AesGcm: authentication failed (tag mismatch)");
    }

    std::uint8_t counter[16];
    std::memcpy(counter, j0, 16);
    incrementCounter(counter);

    std::string plaintext;
    plaintext.resize(ciphertext.size());

    std::size_t offset = 0;
    while (offset < ciphertext.size()) {
        std::uint8_t keystream[16];
        aes.encryptBlock(counter, keystream);
        const std::size_t take = (ciphertext.size() - offset < 16) ? (ciphertext.size() - offset) : 16;
        for (std::size_t i = 0; i < take; ++i) {
            plaintext[offset + i] = static_cast<char>(
                static_cast<std::uint8_t>(ciphertext[offset + i]) ^ keystream[i]);
        }
        incrementCounter(counter);
        offset += take;
    }

    return plaintext;
}

std::string AesGcm::seal(std::string_view plaintext, std::string_view key, std::string_view nonce,
                         std::string_view aad)
{
    const Result r = encrypt(plaintext, key, nonce, aad);
    return r.ciphertext + r.tag;
}

std::string AesGcm::open(std::string_view sealed, std::string_view key, std::string_view nonce,
                         std::string_view aad)
{
    if (sealed.size() < tagSize) throw CryptoError("AesGcm::open: data too short (no tag)");
    const std::string_view ciphertext = sealed.substr(0, sealed.size() - tagSize);
    const std::string_view tag = sealed.substr(sealed.size() - tagSize);
    return decrypt(ciphertext, tag, key, nonce, aad);
}

} // namespace nova
