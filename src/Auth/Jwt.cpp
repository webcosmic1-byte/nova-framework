// ============================================================
//  nova::Jwt — implementation (HS256 = HMAC-SHA256 + Base64Url)
// ============================================================

#include <nova/Auth/Jwt.hpp>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Encoding/Base64.hpp>

#include <chrono>
#include <vector>

namespace nova {

namespace {

std::int64_t nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

std::vector<std::string> splitToken(const std::string& token)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (;;) {
        const std::size_t dot = token.find('.', start);
        if (dot == std::string::npos) {
            parts.push_back(token.substr(start));
            break;
        }
        parts.push_back(token.substr(start, dot - start));
        start = dot + 1;
    }
    if (parts.size() != 3) throw JwtError("nova::Jwt: token must have 3 parts");
    return parts;
}

// Khaali secret se sign/verify karna "JWT_SECRET set karna bhool gaye" wali
// classic failure hai — koi bhi token mint kar sakta hai. Isliye reject.
void checkSecret(const std::string& secret)
{
    if (secret.empty()) {
        throw JwtError("nova::Jwt: secret khaali hai (JWT_SECRET set kiya?)");
    }
}

std::string signatureOf(const std::string& input, const std::string& secret)
{
    const std::vector<std::uint8_t> mac = Hmac::sha256(secret, input);
    return Base64Url::encode(mac.data(), mac.size());
}

Json decodePart(const std::string& part, const char* what)
{
    std::string raw;
    if (!Base64Url::tryDecode(part, raw)) {
        throw JwtError(std::string("nova::Jwt: bad ") + what);
    }
    try {
        return Json::parse(raw);
    } catch (...) {
        throw JwtError(std::string("nova::Jwt: ") + what + " is not valid JSON");
    }
}

} // namespace

std::string Jwt::sign(const Json& payload, const std::string& secret)
{
    Json header = Json::object();
    header["alg"] = Json("HS256");
    header["typ"] = Json("JWT");
    return sign(payload, secret, header);
}

std::string Jwt::sign(const Json& payload, const std::string& secret, const Json& header)
{
    if (!payload.isObject()) throw JwtError("nova::Jwt: payload must be a JSON object");
    if (!header.isObject()) throw JwtError("nova::Jwt: header must be a JSON object");
    checkSecret(secret);

    const std::string h = Base64Url::encode(header.dump());
    const std::string p = Base64Url::encode(payload.dump());
    const std::string input = h + "." + p;
    return input + "." + signatureOf(input, secret);
}

std::string Jwt::create(const Json& claims, const std::string& secret, int expiresInSeconds,
                        int notBeforeSeconds)
{
    if (!claims.isObject()) throw JwtError("nova::Jwt: claims must be a JSON object");

    Json payload = claims;
    const std::int64_t now = nowSeconds();
    if (!payload.contains("iat")) payload["iat"] = Json(static_cast<long long>(now));
    if (expiresInSeconds > 0 && !payload.contains("exp")) {
        payload["exp"] = Json(static_cast<long long>(now + expiresInSeconds));
    }
    if (notBeforeSeconds > 0 && !payload.contains("nbf")) {
        payload["nbf"] = Json(static_cast<long long>(now + notBeforeSeconds));
    }
    return sign(payload, secret);
}

Json Jwt::verify(const std::string& token, const std::string& secret, int leewaySeconds)
{
    checkSecret(secret);
    const std::vector<std::string> parts = splitToken(token);

    const Json header = decodePart(parts[0], "header");
    if (!header.isObject()) throw JwtError("nova::Jwt: header must be a JSON object");
    if (!header.contains("alg") || !header["alg"].isString() || header["alg"].asString() != "HS256") {
        throw JwtError("nova::Jwt: only HS256 is supported");
    }

    const std::string expected = signatureOf(parts[0] + "." + parts[1], secret);
    if (!Hmac::equals(expected, parts[2])) throw JwtError("nova::Jwt: signature mismatch");

    Json payload = decodePart(parts[1], "payload");
    if (!payload.isObject()) throw JwtError("nova::Jwt: payload must be a JSON object");

    const std::int64_t now = nowSeconds();
    // exp/nbf maujood ho to number hona chahiye — pehle isNumber() false hone par check
    // chupchap skip ho jata tha, isliye "exp": "<kuch bhi>" wala token kabhi expire nahi hota tha.
    if (payload.contains("exp")) {
        if (!payload["exp"].isNumber()) throw JwtError("nova::Jwt: exp claim number hona chahiye");
        if (static_cast<double>(now) > payload["exp"].toDouble() + static_cast<double>(leewaySeconds)) {
            throw JwtError("nova::Jwt: token expired");
        }
    }
    if (payload.contains("nbf")) {
        if (!payload["nbf"].isNumber()) throw JwtError("nova::Jwt: nbf claim number hona chahiye");
        if (static_cast<double>(now) + static_cast<double>(leewaySeconds) < payload["nbf"].toDouble()) {
            throw JwtError("nova::Jwt: token not active yet");
        }
    }
    return payload;
}

bool Jwt::tryVerify(const std::string& token, const std::string& secret, Json& payload,
                    std::string* error, int leewaySeconds)
{
    try {
        payload = verify(token, secret, leewaySeconds);
        return true;
    } catch (const std::exception& e) {
        if (error != nullptr) *error = e.what();
        return false;
    }
}

Json Jwt::decode(const std::string& token)
{
    const std::vector<std::string> parts = splitToken(token);
    return decodePart(parts[1], "payload");
}

Json Jwt::decodeHeader(const std::string& token)
{
    const std::vector<std::string> parts = splitToken(token);
    return decodePart(parts[0], "header");
}

std::string Jwt::refresh(const std::string& token, const std::string& secret, int expiresInSeconds)
{
    Json payload = verify(token, secret);
    const std::int64_t now = nowSeconds();
    payload["iat"] = Json(static_cast<long long>(now));
    if (expiresInSeconds > 0) {
        payload["exp"] = Json(static_cast<long long>(now + expiresInSeconds));
    }
    return sign(payload, secret);
}

} // namespace nova
