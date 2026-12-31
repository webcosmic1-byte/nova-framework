// ============================================================
//  nova::Storage::SignedUrl — implementation
// ============================================================

#include <nova/Storage/SignedUrl.hpp>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Storage/StorageError.hpp>

#include <chrono>
#include <cstdlib>
#include <vector>

namespace nova {
namespace Storage {

namespace {

std::string hexLower(const std::vector<std::uint8_t>& raw)
{
    static const char* table = "0123456789abcdef";
    std::string out;
    out.reserve(raw.size() * 2);
    for (std::uint8_t b : raw) {
        out += table[(b >> 4) & 0x0F];
        out += table[b & 0x0F];
    }
    return out;
}

// signature ka payload: key + "\n" + expiresAt
std::string payloadOf(const std::string& key, std::int64_t expiresAt)
{
    return key + "\n" + std::to_string(expiresAt);
}

// canonical key: aage ke '/' hata do aur %XX decode kar do.
// build() aur verify() dono isi form par sign/check karte hain, warna
// build("https://cdn", "/docs/a.pdf") ka URL verify() me "bad signature" deta tha.
std::string canonicalKey(const std::string& key)
{
    std::string out = key;
    while (!out.empty() && out.front() == '/') out.erase(0, 1);
    return SignedUrl::decodeComponent(out);
}

} // namespace

std::string SignedUrl::encodeComponent(const std::string& text, bool encodeSlash)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) {
        const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
                             || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'
                             || c == '~';
        if (unreserved || (c == '/' && !encodeSlash)) {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[(c >> 4) & 0x0F];
            out += hex[c & 0x0F];
        }
    }
    return out;
}

std::string SignedUrl::decodeComponent(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size()) {
            const auto digit = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            const int hi = digit(text[i + 1]);
            const int lo = digit(text[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out += static_cast<char>((hi << 4) | lo);
                i += 2;
                continue;
            }
        }
        out += text[i];
    }
    return out;
}

std::int64_t SignedUrl::now()
{
    const auto point = std::chrono::system_clock::now();
    return static_cast<std::int64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(point.time_since_epoch()).count());
}

std::string SignedUrl::signature(const std::string& key, std::int64_t expiresAt,
                                 const std::string& secret)
{
    // constant-time compare ke liye raw bytes se hex
    return hexLower(Hmac::sha256(secret, payloadOf(key, expiresAt)));
}

std::string SignedUrl::queryString(const std::string& key, std::int64_t expiresAt,
                                   const std::string& secret)
{
    return std::string(expiresParam()) + "=" + std::to_string(expiresAt) + "&"
         + signatureParam() + "=" + signature(key, expiresAt, secret);
}

std::string SignedUrl::build(const std::string& baseUrl, const std::string& key,
                             std::int64_t expiresAt, const std::string& secret)
{
    std::string base = baseUrl;
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    // key ko wahi canonical form me lo jo verify() keyFromUrl() se nikalta hai
    const std::string canonical = canonicalKey(key);
    return base + "/" + encodeComponent(canonical, false) + "?"
         + queryString(canonical, expiresAt, secret);
}

std::map<std::string, std::string> SignedUrl::parseQuery(const std::string& query)
{
    std::map<std::string, std::string> out;
    std::size_t start = 0;
    while (start <= query.size()) {
        const std::size_t amp = query.find('&', start);
        const std::string part = query.substr(start, amp == std::string::npos ? std::string::npos
                                                                             : amp - start);
        if (!part.empty()) {
            const std::size_t eq = part.find('=');
            if (eq == std::string::npos) {
                out[decodeComponent(part)] = "";
            } else {
                out[decodeComponent(part.substr(0, eq))] = decodeComponent(part.substr(eq + 1));
            }
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    return out;
}

std::string SignedUrl::keyFromUrl(const std::string& url)
{
    std::string text = url;
    const std::size_t hash = text.find('#');
    if (hash != std::string::npos) text.erase(hash);
    const std::size_t qmark = text.find('?');
    if (qmark != std::string::npos) text.erase(qmark);
    const std::size_t scheme = text.find("://");
    std::string path = text;
    if (scheme != std::string::npos) {
        const std::size_t slash = text.find('/', scheme + 3);
        path = (slash == std::string::npos) ? std::string() : text.substr(slash);
    }
    // build() bhi yahi canonical form use karta hai (dekho canonicalKey)
    return canonicalKey(path);
}

bool SignedUrl::isExpired(std::int64_t expiresAt, std::int64_t nowValue)
{
    const std::int64_t at = (nowValue > 0) ? nowValue : now();
    return at >= expiresAt;
}

SignedUrl::Verification SignedUrl::verifyParams(const std::string& key, const std::string& expires,
                                                const std::string& signatureText,
                                                const std::string& secret, std::int64_t nowValue)
{
    Verification out;
    if (key.empty()) {
        out.reason = "missing key";
        return out;
    }
    if (expires.empty()) {
        out.reason = "missing expires";
        return out;
    }
    if (signatureText.empty()) {
        out.reason = "missing signature";
        return out;
    }

    // expires sirf digits ho (negative / kachra reject)
    for (char c : expires) {
        if (c < '0' || c > '9') {
            out.reason = "invalid expires";
            return out;
        }
    }
    std::int64_t expiresAt = 0;
    try {
        expiresAt = static_cast<std::int64_t>(std::stoll(expires));
    } catch (...) {
        out.reason = "invalid expires";
        return out;
    }

    if (isExpired(expiresAt, nowValue)) {
        out.reason = "expired";
        return out;
    }

    const std::string expected = signature(key, expiresAt, secret);
    // constant-time compare (timing se secret/signature leak na ho)
    if (!Hmac::equals(expected, signatureText)) {
        out.reason = "bad signature";
        return out;
    }

    out.ok = true;
    out.reason = "ok";
    return out;
}

SignedUrl::Verification SignedUrl::verify(const std::string& url, const std::string& secret,
                                          std::int64_t nowValue)
{
    Verification out;
    std::string text = url;
    const std::size_t hash = text.find('#');
    if (hash != std::string::npos) text.erase(hash);
    const std::size_t qmark = text.find('?');
    if (qmark == std::string::npos) {
        out.reason = "missing query";
        return out;
    }
    const std::map<std::string, std::string> query = parseQuery(text.substr(qmark + 1));
    const auto expiresIt = query.find(expiresParam());
    const auto signatureIt = query.find(signatureParam());
    if (expiresIt == query.end()) {
        out.reason = "missing expires";
        return out;
    }
    if (signatureIt == query.end()) {
        out.reason = "missing signature";
        return out;
    }
    return verifyParams(keyFromUrl(text), expiresIt->second, signatureIt->second, secret, nowValue);
}

} // namespace Storage
} // namespace nova
