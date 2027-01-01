// ============================================================
//  nova::Captcha — store-free captcha (implementation)
//
//  Token = hex(payload) + "." + HMAC-SHA256(secret, hex(payload))
//  payload = "v1:<id>:<issuedAt>:<expiresAt>:<answerHash16>"
// ============================================================

#include <nova/Captcha/Captcha.hpp>

#include <cctype>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Encoding/Hex.hpp>
#include <nova/Random.hpp>

namespace nova {

namespace {

std::int64_t currentEpoch()
{
    return static_cast<std::int64_t>(std::time(nullptr));
}

std::int64_t resolvedNow(std::int64_t nowEpoch)
{
    return nowEpoch > 0 ? nowEpoch : currentEpoch();
}

std::vector<std::string> splitBy(const std::string& text, char separator)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (;;) {
        const std::size_t pos = text.find(separator, start);
        if (pos == std::string::npos) {
            parts.push_back(text.substr(start));
            break;
        }
        parts.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

bool parseI64(const std::string& text, std::int64_t& out)
{
    if (text.empty() || text.size() > 19) {
        return false;
    }
    std::size_t i = 0;
    bool negative = false;
    if (text[0] == '-') {
        negative = true;
        i = 1;
        if (text.size() == 1) {
            return false;
        }
    }
    std::int64_t value = 0;
    for (; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch < '0' || ch > '9') {
            return false;
        }
        value = value * 10 + (ch - '0');
    }
    out = negative ? -value : value;
    return true;
}

std::string sign(const std::string& secret, const std::string& hexPayload)
{
    return Hmac::sha256Hex(secret, hexPayload);
}

// payload -> 5 hisse; galat -> false
struct Payload {
    std::string id;
    std::int64_t issuedAt = 0;
    std::int64_t expiresAt = 0;
    std::string hash;
};

bool parsePayload(const std::string& payload, Payload& out)
{
    const std::vector<std::string> parts = splitBy(payload, ':');
    if (parts.size() != 5 || parts[0] != "v1") {
        return false;
    }
    if (parts[1].empty() || parts[1].size() > 64) {
        return false;
    }
    if (!parseI64(parts[2], out.issuedAt) || !parseI64(parts[3], out.expiresAt)) {
        return false;
    }
    if (parts[4].size() != 16) {
        return false;
    }
    out.id = parts[1];
    out.hash = parts[4];
    return true;
}

// token -> payload. signature galat -> false
bool openToken(std::string_view token, const std::string& secret, Payload& out)
{
    const std::size_t dot = token.find('.');
    if (dot == std::string_view::npos) {
        return false;
    }
    const std::string hexPayload(token.substr(0, dot));
    const std::string signature(token.substr(dot + 1));
    if (hexPayload.empty() || signature.empty()) {
        return false;
    }
    const std::string expected = sign(secret, hexPayload);
    if (!Hmac::equals(signature, expected)) {
        return false;
    }
    std::string payload;
    if (!Hex::tryDecode(hexPayload, payload)) {
        return false;
    }
    return parsePayload(payload, out);
}

std::string buildToken(const std::string& secret, const std::string& id, std::int64_t issuedAt,
                       std::int64_t expiresAt, const std::string& answerHash16)
{
    const std::string payload = "v1:" + id + ":" + std::to_string(issuedAt) + ":" +
                                std::to_string(expiresAt) + ":" + answerHash16;
    const std::string hexPayload = Hex::encode(payload);
    return hexPayload + "." + sign(secret, hexPayload);
}

} // namespace

std::string Captcha::normalizeAnswer(std::string_view answer)
{
    std::string out;
    out.reserve(answer.size());
    for (const char raw : answer) {
        const unsigned char ch = static_cast<unsigned char>(raw);
        if (std::isspace(ch) != 0) {
            continue;
        }
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

std::string Captcha::answerHash(std::string_view answer)
{
    const std::string digest = Hmac::sha256Hex("", normalizeAnswer(answer));
    return digest.substr(0, 16);
}

Captcha::Challenge Captcha::generateArithmetic(const std::string& secret, std::int64_t ttlSeconds,
                                               std::int64_t nowEpoch, Random* rng, int maxOperand)
{
    Random& random = rng != nullptr ? *rng : Random::shared();
    const int limit = maxOperand < 2 ? 2 : maxOperand;

    const int a = static_cast<int>(random.nextInt(1, limit));
    const int b = static_cast<int>(random.nextInt(1, limit));
    const int op = static_cast<int>(random.nextInt(0, 2));

    std::string question;
    long long result = 0;
    if (op == 0) {
        question = "What is " + std::to_string(a) + " + " + std::to_string(b) + "?";
        result = static_cast<long long>(a) + b;
    } else if (op == 1) {
        const int high = a >= b ? a : b;
        const int low = a >= b ? b : a;
        question = "What is " + std::to_string(high) + " - " + std::to_string(low) + "?";
        result = high - low;
    } else {
        question = "What is " + std::to_string(a) + " x " + std::to_string(b) + "?";
        result = static_cast<long long>(a) * b;
    }

    Challenge challenge;
    challenge.id = random.hex(4);   // 8 hex char
    challenge.question = question;
    challenge.answer = std::to_string(result);
    challenge.issuedAt = resolvedNow(nowEpoch);
    challenge.expiresAt = challenge.issuedAt + (ttlSeconds > 0 ? ttlSeconds : 300);
    challenge.token = buildToken(secret, challenge.id, challenge.issuedAt, challenge.expiresAt,
                                 answerHash(challenge.answer));
    return challenge;
}

Captcha::Challenge Captcha::generateWord(const std::string& secret, int length,
                                         std::int64_t ttlSeconds, std::int64_t nowEpoch, Random* rng)
{
    // 0/O aur 1/l jaisa confusing character nahi
    static const std::string kAlphabet = "abcdefghijkmnpqrstuvwxyz23456789";
    Random& random = rng != nullptr ? *rng : Random::shared();

    int size = length;
    if (size < 3) {
        size = 3;
    }
    if (size > 24) {
        size = 24;
    }

    std::string word;
    word.reserve(static_cast<std::size_t>(size));
    for (int i = 0; i < size; ++i) {
        const std::size_t index = static_cast<std::size_t>(random.nextInt(0, static_cast<std::int64_t>(kAlphabet.size()) - 1));
        word.push_back(kAlphabet[index]);
    }

    Challenge challenge;
    challenge.id = random.hex(4);
    challenge.question = "Type the word shown in the image";
    challenge.answer = word;
    challenge.issuedAt = resolvedNow(nowEpoch);
    challenge.expiresAt = challenge.issuedAt + (ttlSeconds > 0 ? ttlSeconds : 300);
    challenge.token = buildToken(secret, challenge.id, challenge.issuedAt, challenge.expiresAt,
                                 answerHash(word));
    return challenge;
}

bool Captcha::verify(std::string_view answer, std::string_view token, const std::string& secret,
                     std::int64_t maxAgeSeconds, std::int64_t nowEpoch)
{
    Payload payload;
    if (!openToken(token, secret, payload)) {
        return false;
    }
    const std::int64_t now = resolvedNow(nowEpoch);
    if (now > payload.expiresAt) {
        return false;   // expire ho gaya
    }
    if (maxAgeSeconds > 0 && now - payload.issuedAt > maxAgeSeconds) {
        return false;   // bahut purana
    }
    return Hmac::equals(answerHash(answer), payload.hash);
}

std::string Captcha::decodePayload(std::string_view token, const std::string& secret)
{
    const std::size_t dot = token.find('.');
    if (dot == std::string_view::npos) {
        return "";
    }
    const std::string hexPayload(token.substr(0, dot));
    const std::string signature(token.substr(dot + 1));
    if (!Hmac::equals(signature, sign(secret, hexPayload))) {
        return "";
    }
    std::string payload;
    if (!Hex::tryDecode(hexPayload, payload)) {
        return "";
    }
    return payload;
}

std::int64_t Captcha::expiryOf(std::string_view token, const std::string& secret)
{
    Payload payload;
    if (!openToken(token, secret, payload)) {
        return 0;
    }
    return payload.expiresAt;
}

} // namespace nova
