// ============================================================
//  nova::Bcrypt — implementation ($2b$ bcrypt)
//
//  bcrypt = Blowfish ka "expensive key schedule" + 64 rounds EksBlowfish.
//  Blowfish ke P-array / S-boxes pi ke hex digits se bante hain
//  (BlowfishConstants.hpp).
// ============================================================

#include <nova/Crypto/Bcrypt.hpp>
#include <nova/Crypto/CryptoError.hpp>
#include <nova/Random.hpp>

#include "BlowfishConstants.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace nova {

namespace {

const char kAlphabet[] = "./ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";

const std::size_t kSaltBytes = 16;
const int kRounds = 64;
const char kMagic[] = "OrpheanBeholderScryDoubt";   // 24 bytes

struct BlowfishState {
    std::uint32_t p[18];
    std::uint32_t s[4][256];
};

void initState(BlowfishState& st)
{
    for (int i = 0; i < 18; ++i) st.p[i] = crypto_detail::kBlowfishInit[i];
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 256; ++j) {
            st.s[i][j] = crypto_detail::kBlowfishInit[18 + i * 256 + j];
        }
    }
}

inline std::uint32_t F(const BlowfishState& st, std::uint32_t x)
{
    return ((st.s[0][x >> 24] + st.s[1][(x >> 16) & 0xFFu]) ^ st.s[2][(x >> 8) & 0xFFu]) +
           st.s[3][x & 0xFFu];
}

// Blowfish encipher — OpenBSD ka Blowfish_encipher:
//   Xl ^= P[0]; 16 rounds (Xr ^= F(Xl)^P[n] / Xl ^= F(Xr)^P[n]);
//   out: xl = Xr ^ P[17], xr = Xl
inline void encipher(const BlowfishState& st, std::uint32_t& xl, std::uint32_t& xr)
{
    std::uint32_t L = xl;
    std::uint32_t R = xr;

    L ^= st.p[0];
    for (int n = 1; n <= 16; ++n) {
        if (n % 2 == 1) {
            R ^= F(st, L) ^ st.p[n];
        } else {
            L ^= F(st, R) ^ st.p[n];
        }
    }

    xl = R ^ st.p[17];
    xr = L;
}

// Blowfish key schedule — key se P XOR, phir P aur S ko key se bharo
// (OpenBSD Blowfish_expand0state: key ke bytes hi "data" hain)
void expand0State(BlowfishState& st, const std::uint8_t* keyData, std::size_t keySize)
{
    std::size_t j = 0;
    for (int i = 0; i < 18; ++i) {
        std::uint32_t word = 0;
        for (int k = 0; k < 4; ++k) {
            word = (word << 8) | keyData[j];
            j = (j + 1) % keySize;
        }
        st.p[i] ^= word;
    }

    std::uint32_t L = 0;
    std::uint32_t R = 0;
    for (int i = 0; i < 18; i += 2) {
        encipher(st, L, R);
        st.p[i] = L;
        st.p[i + 1] = R;
    }
    for (int i = 0; i < 4; ++i) {
        for (int j2 = 0; j2 < 256; j2 += 2) {
            encipher(st, L, R);
            st.s[i][j2] = L;
            st.s[i][j2 + 1] = R;
        }
    }
}

// salt ke bytes se agla 32-bit word (big-endian, 16-byte salt par ghoomta hai)
std::uint32_t saltWord(const std::uint8_t* salt, std::size_t saltSize, std::size_t& j)
{
    std::uint32_t word = 0;
    for (int k = 0; k < 4; ++k) {
        word = (word << 8) | salt[j];
        j = (j + 1) % saltSize;
    }
    return word;
}

// Same, par salt ke words se XOR — bcrypt ka "EksBlowfish"
// (OpenBSD Blowfish_expandstate: datal/datar chain hote hain, salt word se XOR)
void expandState(BlowfishState& st, const std::uint8_t* salt, std::size_t saltSize,
                 const std::string& key)
{
    std::size_t j = 0;
    for (int i = 0; i < 18; ++i) {
        std::uint32_t word = 0;
        for (int k = 0; k < 4; ++k) {
            word = (word << 8) | static_cast<std::uint8_t>(key[j]);
            j = (j + 1) % key.size();
        }
        st.p[i] ^= word;
    }

    std::size_t j2 = 0;
    std::uint32_t L = 0;
    std::uint32_t R = 0;
    for (int i = 0; i < 18; i += 2) {
        L ^= saltWord(salt, saltSize, j2);
        R ^= saltWord(salt, saltSize, j2);
        encipher(st, L, R);
        st.p[i] = L;
        st.p[i + 1] = R;
    }

    for (int i = 0; i < 4; ++i) {
        for (int jj = 0; jj < 256; jj += 2) {
            L ^= saltWord(salt, saltSize, j2);
            R ^= saltWord(salt, saltSize, j2);
            encipher(st, L, R);
            st.s[i][jj] = L;
            st.s[i][jj + 1] = R;
        }
    }
}

// ---- bcrypt ka apna base64 (alphabet: ./A-Za-z0-9, koi padding nahi) ----

std::string encodeBase64(const std::uint8_t* data, std::size_t len)
{
    std::string out;
    out.reserve(len * 4 / 3 + 4);

    std::size_t i = 0;
    while (len >= 3) {
        std::uint32_t c1 = data[i];
        out += kAlphabet[(c1 & 0xFC) >> 2];
        c1 = (c1 & 0x03) << 4;
        std::uint32_t c2 = data[i + 1];
        c1 |= (c2 & 0xF0) >> 4;
        out += kAlphabet[c1];
        c1 = (c2 & 0x0F) << 2;
        c2 = data[i + 2];
        c1 |= (c2 & 0xC0) >> 6;
        out += kAlphabet[c1];
        out += kAlphabet[c2 & 0x3F];
        i += 3;
        len -= 3;
    }

    if (len == 1) {
        // aakhri 1 byte -> 2 chars (6 bits + bache hue 2 bits)
        const std::uint32_t c1 = data[i];
        out += kAlphabet[c1 >> 2];
        out += kAlphabet[(c1 & 0x03) << 4];
    } else if (len == 2) {
        // aakhri 2 byte -> 3 chars (6 + 6 + bache hue 4 bits)
        const std::uint32_t c1 = data[i];
        const std::uint32_t c2 = data[i + 1];
        out += kAlphabet[c1 >> 2];
        out += kAlphabet[((c1 & 0x03) << 4) | ((c2 & 0xF0) >> 4)];
        out += kAlphabet[(c2 & 0x0F) << 2];
    }
    return out;
}

int charToValue(char ch)
{
    if (ch == '.') return 0;
    if (ch == '/') return 1;
    if (ch >= 'A' && ch <= 'Z') return ch - 'A' + 2;
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 28;
    if (ch >= '0' && ch <= '9') return ch - '0' + 54;
    return -1;
}

bool decodeBase64(const std::string& text, std::vector<std::uint8_t>& out)
{
    out.clear();
    std::size_t i = 0;
    std::size_t len = text.size();

    while (len >= 4) {
        const int c1 = charToValue(text[i]);
        const int c2 = charToValue(text[i + 1]);
        const int c3 = charToValue(text[i + 2]);
        const int c4 = charToValue(text[i + 3]);
        if (c1 < 0 || c2 < 0 || c3 < 0 || c4 < 0) return false;

        out.push_back(static_cast<std::uint8_t>((c1 << 2) | ((c2 & 0x30) >> 4)));
        out.push_back(static_cast<std::uint8_t>(((c2 & 0x0F) << 4) | ((c3 & 0x3C) >> 2)));
        out.push_back(static_cast<std::uint8_t>(((c3 & 0x03) << 6) | c4));
        i += 4;
        len -= 4;
    }

    if (len == 1) return false;
    if (len == 2) {
        const int c1 = charToValue(text[i]);
        const int c2 = charToValue(text[i + 1]);
        if (c1 < 0 || c2 < 0) return false;
        out.push_back(static_cast<std::uint8_t>((c1 << 2) | ((c2 & 0x30) >> 4)));
    } else if (len == 3) {
        const int c1 = charToValue(text[i]);
        const int c2 = charToValue(text[i + 1]);
        const int c3 = charToValue(text[i + 2]);
        if (c1 < 0 || c2 < 0 || c3 < 0) return false;
        out.push_back(static_cast<std::uint8_t>((c1 << 2) | ((c2 & 0x30) >> 4)));
        out.push_back(static_cast<std::uint8_t>(((c2 & 0x0F) << 4) | ((c3 & 0x3C) >> 2)));
    }
    return true;
}

// Asli bcrypt raw output (23 bytes) — password + salt + cost
std::string bcryptRaw(const std::string& password, const std::uint8_t salt[kSaltBytes], int cost)
{
    // key = password (max 72 bytes) + '\0'  — bcrypt C-string jaisa leta hai
    std::string key = password.substr(0, 72);
    key.push_back('\0');

    BlowfishState state;
    initState(state);
    expandState(state, salt, kSaltBytes, key);

    // OpenBSD jaisa: har round me expand0state(key) phir expand0state(salt)
    const std::uint32_t rounds = 1u << cost;
    for (std::uint32_t k = 0; k < rounds; ++k) {
        expand0State(state, reinterpret_cast<const std::uint8_t*>(key.data()), key.size());
        expand0State(state, salt, kSaltBytes);
    }

    // "OrpheanBeholderScryDoubt" ko 6 big-endian words me padho
    std::uint32_t cdata[6];
    for (int i = 0; i < 6; ++i) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(kMagic) + i * 4;
        cdata[i] = (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
                   (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
    }

    // 64 baar encrypt
    for (int i = 0; i < kRounds; ++i) {
        for (int blk = 0; blk < 6; blk += 2) encipher(state, cdata[blk], cdata[blk + 1]);
    }

    std::uint8_t raw[24];
    for (int i = 0; i < 6; ++i) {
        raw[i * 4] = static_cast<std::uint8_t>(cdata[i] >> 24);
        raw[i * 4 + 1] = static_cast<std::uint8_t>(cdata[i] >> 16);
        raw[i * 4 + 2] = static_cast<std::uint8_t>(cdata[i] >> 8);
        raw[i * 4 + 3] = static_cast<std::uint8_t>(cdata[i]);
    }
    return std::string(reinterpret_cast<const char*>(raw), 23);
}

struct ParsedHash {
    int cost = -1;
    char version = 'b';   // 'b' / 'y' (same) ya legacy 'a'
    std::uint8_t salt[kSaltBytes] = {0};
    std::string hash;     // 31-char base64 part
};

bool parseHash(std::string_view text, ParsedHash& out)
{
    // "$2b$10$<22 salt chars><31 hash chars>"  -> total 60 chars
    if (text.size() != 60) return false;
    if (text[0] != '$' || text[1] != '2' || text[3] != '$' || text[6] != '$') return false;
    // $2b$ aur $2y$ (identical) supported. Legacy $2a$ bhi padha jata hai, par
    // usme purane implementations ka sign-extension bug high-bit (non-ASCII)
    // passwords par $2b$ se alag hash deta hai — verify() us case ko reject
    // karta hai (neeche), taaki galat "false" chupchaap na aaye.
    if (text[2] != 'b' && text[2] != 'y' && text[2] != 'a') return false;

    if (text[4] < '0' || text[4] > '9' || text[5] < '0' || text[5] > '9') return false;
    const int cost = (text[4] - '0') * 10 + (text[5] - '0');
    // parseHash ko poori 4..31 range manni chahiye (isHash/costOf 31 tak
    // pehchante hain), par *compute* karne ki bound alag hai — verify()
    // maxVerifyCost se upar wala hash kabhi nahi chalata.
    if (cost < Bcrypt::minCost || cost > Bcrypt::maxCost) return false;

    std::vector<std::uint8_t> saltBytes;
    if (!decodeBase64(std::string(text.substr(7, 22)), saltBytes)) return false;
    if (saltBytes.size() != kSaltBytes) return false;

    for (std::size_t i = 7; i < 60; ++i) {
        if (charToValue(text[i]) < 0) return false;
    }

    out.cost = cost;
    out.version = text[2];
    std::memcpy(out.salt, saltBytes.data(), kSaltBytes);
    out.hash = std::string(text.substr(29, 31));
    return true;
}

} // namespace

// ============================================================
//  public API
// ============================================================

bool Bcrypt::isHash(std::string_view text)
{
    ParsedHash parsed;
    return parseHash(text, parsed);
}

int Bcrypt::costOf(std::string_view hash)
{
    ParsedHash parsed;
    if (!parseHash(hash, parsed)) return -1;
    return parsed.cost;
}

std::string Bcrypt::hash(std::string_view password, int cost)
{
    if (cost < minCost || cost > maxCost) {
        throw CryptoError("Bcrypt::hash: cost must be between 4 and 31");
    }

    const auto saltBytes = Random::secureBytes(kSaltBytes);
    std::uint8_t salt[kSaltBytes];
    std::memcpy(salt, saltBytes.data(), kSaltBytes);

    const std::string raw = bcryptRaw(std::string(password), salt, cost);

    std::string out = "$2b$";
    out += static_cast<char>('0' + (cost / 10) % 10);
    out += static_cast<char>('0' + cost % 10);
    out += '$';
    out += encodeBase64(salt, kSaltBytes);                       // 22 chars
    out += encodeBase64(reinterpret_cast<const std::uint8_t*>(raw.data()), 23);   // 31 chars
    return out;
}

bool Bcrypt::verify(std::string_view password, std::string_view hashText)
{
    ParsedHash parsed;
    if (!parseHash(hashText, parsed)) return false;
    // DoS bound: attacker-controlled cost (storage / import / API se) par
    // 2^cost rounds chalane se pehle hi reject
    if (parsed.cost > maxVerifyCost) return false;
    // legacy $2a$: ASCII password par $2a$ == $2b$, par high-bit byte wale
    // password ka hash purane buggy sign-extension ke saath bana tha -> wo
    // $2b$ computation se match nahi karega. Aise case ko explicitly reject
    // karo (caller "unsupported / needs rehash" samajh sake).
    if (parsed.version == 'a') {
        for (char ch : password) {
            if (static_cast<unsigned char>(ch) >= 0x80) return false;
        }
    }

    const std::string raw = bcryptRaw(std::string(password), parsed.salt, parsed.cost);
    const std::string encoded =
        encodeBase64(reinterpret_cast<const std::uint8_t*>(raw.data()), 23);

    // constant-time compare
    if (encoded.size() != parsed.hash.size()) return false;
    unsigned char diff = 0;
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        diff |= static_cast<unsigned char>(encoded[i] ^ parsed.hash[i]);
    }
    return diff == 0;
}

} // namespace nova
