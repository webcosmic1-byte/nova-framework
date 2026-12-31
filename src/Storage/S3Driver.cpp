// ============================================================
//  nova::Storage::S3Driver — implementation
//  AWS Signature V4 (Hmac + Sha256) + nova::Http::Client
// ============================================================

#include <nova/Storage/S3Driver.hpp>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Crypto/Sha256.hpp>
#include <nova/Format/Xml.hpp>
#include <nova/Http/Client.hpp>
#include <nova/Storage/SignedUrl.hpp>
#include <nova/Storage/StorageError.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <vector>

namespace nova {
namespace Storage {

namespace {

std::string toLower(std::string text)
{
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::string rawToString(const std::vector<std::uint8_t>& raw)
{
    return std::string(raw.begin(), raw.end());
}

std::string hexOf(const std::vector<std::uint8_t>& raw)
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

// "20260101T000000Z" + "20260101"
void utcParts(std::int64_t epochSeconds, std::string& amz, std::string& date)
{
    const std::time_t t = static_cast<std::time_t>(epochSeconds);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%04d%02d%02dT%02d%02d%02dZ", tm.tm_year + 1900,
                  tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    amz = buffer;
    std::snprintf(buffer, sizeof buffer, "%04d%02d%02d", tm.tm_year + 1900, tm.tm_mon + 1,
                  tm.tm_mday);
    date = buffer;
}

// "https://host:9000/path" -> "host:9000"
std::string hostOf(const std::string& endpoint)
{
    std::string text = endpoint;
    const std::size_t scheme = text.find("://");
    if (scheme != std::string::npos) text.erase(0, scheme + 3);
    const std::size_t slash = text.find('/');
    if (slash != std::string::npos) text.erase(slash);
    return text;
}

std::string trimValue(const std::string& value)
{
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && (value[begin] == ' ' || value[begin] == '\t')) ++begin;
    while (end > begin && (value[end - 1] == ' ' || value[end - 1] == '\t')) --end;
    std::string out;
    bool space = false;
    for (std::size_t i = begin; i < end; ++i) {
        const char c = value[i];
        if (c == ' ' || c == '\t') {
            space = true;
            continue;
        }
        if (space && !out.empty()) out += ' ';
        space = false;
        out += c;
    }
    return out;
}

} // namespace

// ============================================================
//  SigV4 ke tukde
// ============================================================

std::string S3Driver::sha256Hex(const std::string& payload)
{
    return Sha256::hex(payload);
}

std::string S3Driver::amzDate(std::int64_t epochSeconds)
{
    std::string amz;
    std::string date;
    utcParts(epochSeconds, amz, date);
    return amz;
}

std::string S3Driver::dateStamp(std::int64_t epochSeconds)
{
    std::string amz;
    std::string date;
    utcParts(epochSeconds, amz, date);
    return date;
}

std::string S3Driver::uriEncode(const std::string& text, bool encodeSlash)
{
    // SigV4 wahi percent-encoding maangta hai jo SignedUrl::encodeComponent karta hai
    return SignedUrl::encodeComponent(text, encodeSlash);
}

std::string S3Driver::canonicalQueryString(const std::map<std::string, std::string>& params)
{
    std::string out;
    for (const auto& item : params) {                 // std::map already sorted
        if (!out.empty()) out += '&';
        out += uriEncode(item.first, true) + "=" + uriEncode(item.second, true);
    }
    return out;
}

std::string S3Driver::canonicalHeaders(const std::map<std::string, std::string>& headers,
                                       std::string& signedHeadersOut)
{
    std::string out;
    signedHeadersOut.clear();
    for (const auto& item : headers) {
        const std::string name = toLower(item.first);
        out += name + ":" + trimValue(item.second) + "\n";
        if (!signedHeadersOut.empty()) signedHeadersOut += ";";
        signedHeadersOut += name;
    }
    return out;
}

std::string S3Driver::canonicalRequest(const std::string& method, const std::string& uri,
                                       const std::string& query,
                                       const std::map<std::string, std::string>& headers,
                                       const std::string& payloadHash,
                                       std::string* signedHeadersOut)
{
    std::string signedHeaders;
    const std::string canonHeaders = canonicalHeaders(headers, signedHeaders);
    if (signedHeadersOut != nullptr) *signedHeadersOut = signedHeaders;
    return method + "\n" + uri + "\n" + query + "\n" + canonHeaders + "\n" + signedHeaders + "\n"
         + payloadHash;
}

std::string S3Driver::credentialScope(const std::string& date, const std::string& region,
                                      const std::string& service)
{
    return date + "/" + region + "/" + service + "/aws4_request";
}

std::string S3Driver::stringToSign(const std::string& amzDateText, const std::string& scope,
                                   const std::string& canonicalRequestText)
{
    return "AWS4-HMAC-SHA256\n" + amzDateText + "\n" + scope + "\n"
         + Sha256::hex(canonicalRequestText);
}

std::string S3Driver::signingKey(const std::string& secretKey, const std::string& date,
                                 const std::string& region, const std::string& service)
{
    std::vector<std::uint8_t> key = Hmac::sha256("AWS4" + secretKey, date);
    key = Hmac::sha256(rawToString(key), region);
    key = Hmac::sha256(rawToString(key), service);
    key = Hmac::sha256(rawToString(key), "aws4_request");
    return rawToString(key);
}

std::string S3Driver::sign(const std::string& secretKey, const std::string& date,
                           const std::string& region, const std::string& service,
                           const std::string& stringToSignText)
{
    const std::string key = signingKey(secretKey, date, region, service);
    return hexOf(Hmac::sha256(key, stringToSignText));
}

// ============================================================
//  S3Driver
// ============================================================

S3Driver::S3Driver(S3Config config) : config_(std::move(config))
{
    if (config_.endpoint.empty()) config_.endpoint = "https://s3.amazonaws.com";
    while (config_.endpoint.size() > 1 && config_.endpoint.back() == '/') config_.endpoint.pop_back();
    if (config_.region.empty()) config_.region = "us-east-1";
}

std::string S3Driver::host() const
{
    const std::string base = hostOf(config_.endpoint);
    if (config_.pathStyle || config_.bucket.empty()) return base;
    return config_.bucket + "." + base;
}

std::string S3Driver::canonicalUri(const std::string& key) const
{
    std::string clean = key;
    while (!clean.empty() && clean.front() == '/') clean.erase(0, 1);
    const std::string encodedKey = uriEncode(clean, false);
    if (config_.pathStyle) return "/" + uriEncode(config_.bucket, true) + "/" + encodedKey;
    return "/" + encodedKey;
}

// Request kahan jayegi: path-style me endpoint par, virtual-hosted me
// bucket.endpoint par (signature bhi usi host ke liye banta hai).
std::string S3Driver::baseUrl() const
{
    if (config_.pathStyle || config_.bucket.empty()) return config_.endpoint;
    const std::size_t scheme = config_.endpoint.find("://");
    const std::string prefix =
        (scheme == std::string::npos) ? std::string("https") : config_.endpoint.substr(0, scheme);
    return prefix + "://" + host();
}

std::string S3Driver::objectUrl(const std::string& key) const
{
    return baseUrl() + canonicalUri(key);
}

std::map<std::string, std::string> S3Driver::signHeaders(
    const std::string& method, const std::string& uri, const std::string& query,
    const std::map<std::string, std::string>& extraHeaders, const std::string& payloadHash,
    std::int64_t nowValue) const
{
    const std::int64_t at = (nowValue > 0) ? nowValue : SignedUrl::now();
    const std::string date = dateStamp(at);
    const std::string amz = amzDate(at);
    const std::string scope = credentialScope(date, config_.region, "s3");

    std::map<std::string, std::string> canonical;
    canonical["host"] = host();
    canonical["x-amz-content-sha256"] = payloadHash;
    canonical["x-amz-date"] = amz;
    if (!config_.sessionToken.empty()) canonical["x-amz-security-token"] = config_.sessionToken;
    for (const auto& item : extraHeaders) canonical[toLower(item.first)] = item.second;

    std::string signedHeaders;
    const std::string creq = canonicalRequest(method, uri, query, canonical, payloadHash,
                                              &signedHeaders);
    const std::string sts = stringToSign(amz, scope, creq);
    const std::string signatureText = sign(config_.secretKey, date, config_.region, "s3", sts);

    std::map<std::string, std::string> out;
    out["Host"] = canonical["host"];
    out["x-amz-date"] = amz;
    out["x-amz-content-sha256"] = payloadHash;
    if (!config_.sessionToken.empty()) out["x-amz-security-token"] = config_.sessionToken;
    for (const auto& item : extraHeaders) out[item.first] = item.second;
    out["Authorization"] = "AWS4-HMAC-SHA256 Credential=" + config_.accessKey + "/" + scope
                         + ", SignedHeaders=" + signedHeaders + ", Signature=" + signatureText;
    return out;
}

std::string S3Driver::presignedSignature(const std::string& key, std::int64_t expiresIn,
                                         std::int64_t nowValue, std::string* queryOut,
                                         std::string* canonicalRequestOut) const
{
    const std::int64_t at = (nowValue > 0) ? nowValue : SignedUrl::now();
    const std::string date = dateStamp(at);
    const std::string amz = amzDate(at);
    const std::string scope = credentialScope(date, config_.region, "s3");

    std::map<std::string, std::string> params;
    params["X-Amz-Algorithm"] = "AWS4-HMAC-SHA256";
    params["X-Amz-Credential"] = config_.accessKey + "/" + scope;
    params["X-Amz-Date"] = amz;
    params["X-Amz-Expires"] = std::to_string(expiresIn);
    params["X-Amz-SignedHeaders"] = "host";
    if (!config_.sessionToken.empty()) params["X-Amz-Security-Token"] = config_.sessionToken;

    const std::string query = canonicalQueryString(params);
    if (queryOut != nullptr) *queryOut = query;

    std::map<std::string, std::string> headers;
    headers["host"] = host();
    const std::string creq = canonicalRequest("GET", canonicalUri(key), query, headers,
                                              "UNSIGNED-PAYLOAD");
    if (canonicalRequestOut != nullptr) *canonicalRequestOut = creq;

    const std::string sts = stringToSign(amz, scope, creq);
    return sign(config_.secretKey, date, config_.region, "s3", sts);
}

std::string S3Driver::presignedUrl(const std::string& key, std::int64_t expiresIn,
                                   std::int64_t nowValue) const
{
    std::string query;
    const std::string signatureText = presignedSignature(key, expiresIn, nowValue, &query);
    return baseUrl() + canonicalUri(key) + "?" + query + "&X-Amz-Signature="
         + signatureText;
}

// ---- operations ----

bool S3Driver::putObject(const std::string& key, const std::string& data,
                         const std::string& contentType)
{
    const std::string uri = canonicalUri(key);
    const std::string payloadHash = sha256Hex(data);
    const std::map<std::string, std::string> headers =
        signHeaders("PUT", uri, "", {}, payloadHash, 0);

    Http::Client client(baseUrl());
    client.timeout(config_.timeoutSeconds).connectTimeout(config_.timeoutSeconds)
          .verifyTls(config_.verifyTls);
    for (const auto& item : headers) client.withHeader(item.first, item.second);

    const Http::ClientResponse res = client.request("PUT", uri, data, contentType);
    if (!res.ok()) {
        lastError_ = "putObject " + key + ": " + (res.hasError() ? res.error()
                                                                 : ("HTTP " + std::to_string(res.status())));
        return false;
    }
    lastError_.clear();
    return true;
}

std::optional<std::string> S3Driver::getObject(const std::string& key)
{
    const std::string uri = canonicalUri(key);
    const std::map<std::string, std::string> headers =
        signHeaders("GET", uri, "", {}, sha256Hex(""), 0);

    Http::Client client(baseUrl());
    client.timeout(config_.timeoutSeconds).connectTimeout(config_.timeoutSeconds)
          .verifyTls(config_.verifyTls);
    for (const auto& item : headers) client.withHeader(item.first, item.second);

    const Http::ClientResponse res = client.request("GET", uri, "", "");
    if (!res.ok()) {
        lastError_ = "getObject " + key + ": " + (res.hasError() ? res.error()
                                                                : ("HTTP " + std::to_string(res.status())));
        return std::nullopt;
    }
    lastError_.clear();
    return res.body();
}

bool S3Driver::deleteObject(const std::string& key)
{
    const std::string uri = canonicalUri(key);
    const std::map<std::string, std::string> headers =
        signHeaders("DELETE", uri, "", {}, sha256Hex(""), 0);

    Http::Client client(baseUrl());
    client.timeout(config_.timeoutSeconds).connectTimeout(config_.timeoutSeconds)
          .verifyTls(config_.verifyTls);
    for (const auto& item : headers) client.withHeader(item.first, item.second);

    const Http::ClientResponse res = client.request("DELETE", uri, "", "");
    if (!res.ok()) {
        lastError_ = "deleteObject " + key + ": " + (res.hasError() ? res.error()
                                                                    : ("HTTP " + std::to_string(res.status())));
        return false;
    }
    lastError_.clear();
    return true;
}

std::vector<S3Object> S3Driver::listObjects(const std::string& prefix, int maxKeys)
{
    std::vector<S3Object> out;
    std::map<std::string, std::string> params;
    params["list-type"] = "2";
    if (maxKeys > 0) params["max-keys"] = std::to_string(maxKeys);
    if (!prefix.empty()) params["prefix"] = prefix;
    const std::string query = canonicalQueryString(params);
    const std::string uri = canonicalUri("");

    const std::map<std::string, std::string> headers =
        signHeaders("GET", uri, query, {}, sha256Hex(""), 0);

    Http::Client client(baseUrl());
    client.timeout(config_.timeoutSeconds).connectTimeout(config_.timeoutSeconds)
          .verifyTls(config_.verifyTls);
    for (const auto& item : headers) client.withHeader(item.first, item.second);

    const Http::ClientResponse res = client.request("GET", uri + "?" + query, "", "");
    if (!res.ok()) {
        lastError_ = "listObjects: " + (res.hasError() ? res.error()
                                                       : ("HTTP " + std::to_string(res.status())));
        return out;
    }

    try {
        const XmlNode root = Xml::parse(res.body());
        for (const XmlNode& node : Xml::select(root, "/ListBucketResult/Contents")) {
            S3Object object;
            if (const XmlNode* key = node.firstChild("Key")) object.key = key->text;
            if (const XmlNode* size = node.firstChild("Size")) {
                try {
                    object.size = static_cast<std::uintmax_t>(std::stoull(size->text));
                } catch (...) {
                    object.size = 0;
                }
            }
            if (const XmlNode* modified = node.firstChild("LastModified")) {
                object.lastModified = modified->text;
            }
            if (const XmlNode* etag = node.firstChild("ETag")) object.etag = etag->text;
            out.push_back(object);
        }
    } catch (const std::exception& e) {
        lastError_ = std::string("listObjects XML: ") + e.what();
        return out;
    }
    lastError_.clear();
    return out;
}

} // namespace Storage
} // namespace nova
