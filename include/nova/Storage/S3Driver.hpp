#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nova {
namespace Storage {

// ============================================================
//  nova::Storage::S3Config — S3 (ya S3-compatible) ka config
//
//  pathStyle = true  -> https://endpoint/bucket/key   (MinIO, R2, LocalStack)
//  pathStyle = false -> https://bucket.endpoint/key   (AWS default)
// ============================================================
struct S3Config {
    std::string endpoint = "https://s3.amazonaws.com";
    std::string bucket;
    std::string region = "us-east-1";
    std::string accessKey;
    std::string secretKey;
    std::string sessionToken;          // temporary credentials ho to
    bool pathStyle = true;
    int timeoutSeconds = 30;
    bool verifyTls = true;
};

// ListBucketResult ka ek <Contents>
struct S3Object {
    std::string key;
    std::uintmax_t size = 0;
    std::string lastModified;
    std::string etag;
};

// ============================================================
//  nova::Storage::S3Driver — S3-compatible storage driver
//
//  AWS Signature V4 (nova::Crypto ke Hmac/Sha256 se) + nova::Http::Client.
//
//  Usage:
//      nova::Storage::S3Config cfg;
//      cfg.endpoint = "https://s3.ap-south-1.amazonaws.com";
//      cfg.bucket = "nova-files";
//      cfg.region = "ap-south-1";
//      cfg.accessKey = "AKIA...";
//      cfg.secretKey = "wJalr...";
//      nova::Storage::S3Driver s3(cfg);
//
//      s3.putObject("docs/a.txt", "hello", "text/plain");
//      auto body = s3.getObject("docs/a.txt");     // std::optional<std::string>
//      auto list = s3.listObjects("docs/");
//      std::string url = s3.presignedUrl("docs/a.txt", 3600);   // 1 ghante ka link
//
//  Signing deterministic hai: same time -> same signature, isliye
//  signHeaders() / canonicalRequest() alag se test kiye ja sakte hain.
// ============================================================
class S3Driver {
public:
    explicit S3Driver(S3Config config);

    const S3Config& config() const { return config_; }
    const std::string& lastError() const { return lastError_; }

    // ---- object operations ----
    bool putObject(const std::string& key, const std::string& data,
                   const std::string& contentType = "application/octet-stream");
    std::optional<std::string> getObject(const std::string& key);
    bool deleteObject(const std::string& key);
    std::vector<S3Object> listObjects(const std::string& prefix = "", int maxKeys = 1000);

    // ---- urls ----
    std::string presignedUrl(const std::string& key, std::int64_t expiresIn = 3600,
                             std::int64_t now = 0) const;
    std::string objectUrl(const std::string& key) const;
    std::string canonicalUri(const std::string& key) const;
    std::string host() const;

    // ---- SigV4 ke tukde (sab public + deterministic) ----
    static std::string sha256Hex(const std::string& payload);
    static std::string amzDate(std::int64_t epochSeconds);     // 20130524T000000Z
    static std::string dateStamp(std::int64_t epochSeconds);   // 20130524
    static std::string uriEncode(const std::string& text, bool encodeSlash = true);
    static std::string canonicalQueryString(const std::map<std::string, std::string>& params);
    static std::string canonicalHeaders(const std::map<std::string, std::string>& headers,
                                        std::string& signedHeadersOut);
    static std::string canonicalRequest(const std::string& method, const std::string& canonicalUri,
                                        const std::string& canonicalQuery,
                                        const std::map<std::string, std::string>& headers,
                                        const std::string& payloadHash,
                                        std::string* signedHeadersOut = nullptr);
    static std::string credentialScope(const std::string& date, const std::string& region,
                                       const std::string& service = "s3");
    static std::string stringToSign(const std::string& amzDateText, const std::string& scope,
                                    const std::string& canonicalRequestText);
    static std::string signingKey(const std::string& secretKey, const std::string& date,
                                  const std::string& region, const std::string& service = "s3");
    static std::string sign(const std::string& secretKey, const std::string& date,
                            const std::string& region, const std::string& service,
                            const std::string& stringToSignText);

    // Bhejne wale headers (Host, x-amz-date, x-amz-content-sha256, Authorization, ...).
    // extraHeaders canonical request me shaamil hote hain.
    std::map<std::string, std::string> signHeaders(
        const std::string& method, const std::string& canonicalUri,
        const std::string& canonicalQuery,
        const std::map<std::string, std::string>& extraHeaders,
        const std::string& payloadHash, std::int64_t now) const;

    // query-signed (presigned) URL ka signature — test ke liye alag bhi
    std::string presignedSignature(const std::string& key, std::int64_t expiresIn,
                                   std::int64_t now, std::string* queryOut = nullptr,
                                   std::string* canonicalRequestOut = nullptr) const;

private:
    // path-style / virtual-hosted dono ke liye sahi base URL
    std::string baseUrl() const;

    S3Config config_;
    mutable std::string lastError_;
};

} // namespace Storage
} // namespace nova
