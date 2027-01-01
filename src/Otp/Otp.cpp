// ============================================================
//  nova::Otp — implementation
//  code: CSPRNG digits | token: base64url(payload) + HMAC-SHA256 signature
// ============================================================

#include <nova/Otp/Otp.hpp>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Encoding/Base64.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Random.hpp>

#include <cstddef>
#include <vector>

namespace nova {

namespace {

// 250 = 25 * 10 -> byte ko digit me modne se pehle isse chhota hi lete hain
// (warna chhoti si bias aati).
constexpr unsigned kDigitLimit = 250;

// Json se safe read (token payload galat type ka ho to throw na ho)
std::string jsonStr(const Json& value)
{
    return value.isString() ? value.asString() : std::string();
}

long long jsonInt(const Json& value)
{
    if (value.isNumberInteger()) return value.toLong();
    if (value.isNumber()) return static_cast<long long>(value.toDouble());
    return 0;
}

} // namespace

Otp::Otp(const OtpConfig& config) : config_(config)
{
    if (config_.secret.empty()) {
        throw OtpError("Otp: secret khaali hai (OtpConfig::secret set karo)");
    }
    if (config_.digits < 4 || config_.digits > 10) {
        throw OtpError("Otp: digits 4 se 10 ke beech hona chahiye");
    }
    if (config_.ttlSeconds <= 0) {
        throw OtpError("Otp: ttlSeconds > 0 hona chahiye");
    }
    if (config_.maxAttempts <= 0) {
        throw OtpError("Otp: maxAttempts > 0 hona chahiye");
    }
    if (config_.resendCooldownSeconds < 0) {
        throw OtpError("Otp: resendCooldownSeconds negative nahi ho sakta");
    }
}

// ---- code ----

std::string Otp::generateCode() const
{
    const std::size_t want = static_cast<std::size_t>(config_.digits);
    std::string out;
    out.reserve(want);

    // thoda extra maang lete hain; rejection sampling se digits bhar jaate hain
    std::vector<std::uint8_t> bytes = Random::secureBytes(want * 4 + 16);
    for (std::size_t i = 0; i < bytes.size() && out.size() < want; ++i) {
        const unsigned value = static_cast<unsigned>(bytes[i]);
        if (value >= kDigitLimit) continue;
        out += static_cast<char>('0' + static_cast<int>(value % 10));
    }
    // bahut hi rare case: bytes khatam ho gaye -> ek-ek byte aur maango
    while (out.size() < want) {
        const std::vector<std::uint8_t> one = Random::secureBytes(1);
        if (one.empty()) break;
        const unsigned value = static_cast<unsigned>(one[0]);
        if (value >= kDigitLimit) continue;
        out += static_cast<char>('0' + static_cast<int>(value % 10));
    }
    return out;
}

std::string Otp::hashCode(const std::string& secret, const std::string& code)
{
    return Hmac::sha256Hex(secret, code);
}

std::string Otp::hashCode(const std::string& code) const
{
    return Otp::hashCode(config_.secret, code);
}

// ---- token ----

std::string Otp::sign(const std::string& payloadText) const
{
    return Hmac::sha256Hex(config_.secret, payloadText);
}

std::string Otp::issue(const std::string& code, std::int64_t now) const
{
    Json payload = Json::object();
    payload["c"] = hashCode(code);
    payload["i"] = static_cast<long long>(now);
    payload["e"] = static_cast<long long>(now + config_.ttlSeconds);
    payload["a"] = 0;

    const std::string payloadText = payload.dump();
    return Base64Url::encode(payloadText) + "." + sign(payloadText);
}

Otp::Issued Otp::issueNew(std::int64_t now) const
{
    Issued issued;
    issued.code = generateCode();
    issued.token = issue(issued.code, now);
    issued.expiresAt = now + config_.ttlSeconds;
    return issued;
}

bool Otp::parse(const std::string& token, OtpToken& out) const
{
    const std::size_t dot = token.find('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= token.size()) return false;

    const std::string payloadB64 = token.substr(0, dot);
    const std::string signature = token.substr(dot + 1);

    std::string payloadText;
    if (!Base64Url::tryDecode(payloadB64, payloadText)) return false;

    // signature constant-time compare (timing se secret leak na ho)
    const std::string expected = sign(payloadText);
    if (!Hmac::equals(expected, signature)) return false;

    Json payload;
    if (!Json::tryParse(payloadText, payload)) return false;
    if (!payload.isObject()) return false;

    out.codeHash = jsonStr(payload["c"]);
    out.issuedAt = static_cast<std::int64_t>(jsonInt(payload["i"]));
    out.expiresAt = static_cast<std::int64_t>(jsonInt(payload["e"]));
    out.attempts = static_cast<int>(jsonInt(payload["a"]));
    if (out.codeHash.empty()) return false;
    return true;
}

std::int64_t Otp::expiresAt(const std::string& token) const
{
    OtpToken parsed;
    if (!parse(token, parsed)) return -1;
    return parsed.expiresAt;
}

int Otp::attemptsLeft(const std::string& token) const
{
    OtpToken parsed;
    if (!parse(token, parsed)) return -1;
    const int left = config_.maxAttempts - parsed.attempts;
    return left < 0 ? 0 : left;
}

// ---- verify ----

OtpVerifyResult Otp::verify(const std::string& token, const std::string& code,
                            std::int64_t now) const
{
    OtpVerifyResult result;

    OtpToken parsed;
    if (!parse(token, parsed)) {
        result.reason = "invalid_token";
        return result;
    }
    if (parsed.expired(now)) {
        result.reason = "expired";
        result.attemptsLeft = 0;
        return result;
    }
    if (parsed.attempts >= config_.maxAttempts) {
        result.reason = "too_many_attempts";
        result.attemptsLeft = 0;
        return result;
    }

    const std::string given = hashCode(code);
    if (Hmac::equals(given, parsed.codeHash)) {
        result.ok = true;
        result.attemptsLeft = config_.maxAttempts - parsed.attempts;
        result.token = token;
        return result;
    }

    // galat code: attempts +1 karke naya token bana do (caller save karega)
    result.reason = "mismatch";
    const int used = parsed.attempts + 1;
    result.attemptsLeft = config_.maxAttempts - used < 0 ? 0 : config_.maxAttempts - used;

    Json payload = Json::object();
    payload["c"] = parsed.codeHash;
    payload["i"] = static_cast<long long>(parsed.issuedAt);
    payload["e"] = static_cast<long long>(parsed.expiresAt);
    payload["a"] = used;
    const std::string payloadText = payload.dump();
    result.token = Base64Url::encode(payloadText) + "." + sign(payloadText);
    return result;
}

// ---- resend throttle ----

bool Otp::canResend(const std::string& key, std::int64_t now) const
{
    return resendWait(key, now) == 0;
}

int Otp::resendWait(const std::string& key, std::int64_t now) const
{
    std::lock_guard<std::mutex> lock(throttleMutex_);
    const auto it = lastSent_.find(key);
    if (it == lastSent_.end()) return 0;
    const std::int64_t passed = now - it->second;
    if (passed >= config_.resendCooldownSeconds) return 0;
    if (passed < 0) return config_.resendCooldownSeconds;      // clock pichhe chala gaya
    return static_cast<int>(config_.resendCooldownSeconds - passed);
}

void Otp::markSent(const std::string& key, std::int64_t now)
{
    std::lock_guard<std::mutex> lock(throttleMutex_);
    lastSent_[key] = now;
}

void Otp::clearThrottle(const std::string& key)
{
    std::lock_guard<std::mutex> lock(throttleMutex_);
    lastSent_.erase(key);
}

void Otp::clearAllThrottles()
{
    std::lock_guard<std::mutex> lock(throttleMutex_);
    lastSent_.clear();
}

} // namespace nova
