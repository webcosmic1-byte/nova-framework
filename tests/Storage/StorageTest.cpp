// ============================================================
//  tests/Storage/StorageTest.cpp — Section C: File Storage
//  Disk driver, signed URLs, S3 SigV4, image info, upload helper
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Storage.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <vector>

using namespace nova;
using namespace nova::Storage;

namespace {

// ---- chhote PNG / JPEG / GIF / WebP byte arrays (haath se banaye) ----

std::string makePng(int width, int height)
{
    std::string out;
    const unsigned char magic[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    out.append(reinterpret_cast<const char*>(magic), 8);
    // chunk length (13) + "IHDR"
    out += std::string("\x00\x00\x00\x0dIHDR", 8);
    const auto big = [&out](int value) {
        out += static_cast<char>((value >> 24) & 0xFF);
        out += static_cast<char>((value >> 16) & 0xFF);
        out += static_cast<char>((value >> 8) & 0xFF);
        out += static_cast<char>(value & 0xFF);
    };
    big(width);
    big(height);
    out += std::string("\x08\x02\x00\x00\x00", 5);   // bit depth, colour type, ...
    out += std::string("\x00\x00\x00\x00", 4);       // fake CRC
    return out;
}

std::string makeJpeg(int width, int height)
{
    std::string out;
    out += std::string("\xFF\xD8", 2);               // SOI
    // APP0 segment (length 16)
    out += std::string("\xFF\xE0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00", 18);
    // SOF0: length 17, precision 8, height, width, components 3 ...
    out += std::string("\xFF\xC0\x00\x11\x08", 5);
    out += static_cast<char>((height >> 8) & 0xFF);
    out += static_cast<char>(height & 0xFF);
    out += static_cast<char>((width >> 8) & 0xFF);
    out += static_cast<char>(width & 0xFF);
    out += std::string("\x03\x01\x22\x00\x02\x11\x01\x03\x11\x01", 9);
    out += std::string("\xFF\xD9", 2);
    return out;
}

std::string makeGif(int width, int height)
{
    std::string out = "GIF89a";
    out += static_cast<char>(width & 0xFF);
    out += static_cast<char>((width >> 8) & 0xFF);
    out += static_cast<char>(height & 0xFF);
    out += static_cast<char>((height >> 8) & 0xFF);
    out += std::string("\x00\x00\x00", 3);
    return out;
}

std::string makeWebpVp8x(int width, int height)
{
    std::string out = "RIFF";
    out += std::string("\x00\x00\x00\x00", 4);
    out += "WEBP";
    out += "VP8X";
    out += std::string("\x0A\x00\x00\x00", 4);       // chunk size
    out += std::string("\x00\x00\x00\x00", 4);       // flags + reserved
    const int w = width - 1;
    const int h = height - 1;
    out += static_cast<char>(w & 0xFF);
    out += static_cast<char>((w >> 8) & 0xFF);
    out += static_cast<char>((w >> 16) & 0xFF);
    out += static_cast<char>(h & 0xFF);
    out += static_cast<char>((h >> 8) & 0xFF);
    out += static_cast<char>((h >> 16) & 0xFF);
    return out;
}

std::string tempRoot(const std::string& tag)
{
    return TempFile::uniquePath("nova-storage-" + tag);
}

} // namespace

NOVA_TEST_MAIN("nova::Storage")
std::setvbuf(stdout, nullptr, _IONBF, 0);

// Windows CI par ye test segfault karta tha. ctest pipe me stdout buffered hota
// hai, isliye crash par poora output kho jaata hai (kahan crash hua pata nahi
// chalta). Unbuffered kar do -> crash se pehle ka last check dikh jayega.
std::setvbuf(stdout, nullptr, _IONBF, 0);

// ============================================================
//  1. Disk driver
// ============================================================
{
    const std::string root = tempRoot("disk");

    Disk disk(root);
    NOVA_CHECK_TRUE(FileSystem::isDirectory(root));          // root khud ban gaya

    // ---- put / get / exists / size ----
    NOVA_CHECK_TRUE(disk.put("hello.txt", "namaste nova"));
    NOVA_CHECK_TRUE(disk.exists("hello.txt"));
    const std::optional<std::string> text = disk.get("hello.txt");
    NOVA_CHECK_TRUE(text.has_value());
    NOVA_CHECK_STR_EQ(*text, "namaste nova");
    NOVA_CHECK_EQ(disk.size("hello.txt"), static_cast<std::uintmax_t>(12));

    // missing key -> nullopt, exists false, size 0
    NOVA_CHECK_FALSE(disk.exists("nope.txt"));
    NOVA_CHECK_FALSE(disk.get("nope.txt").has_value());
    NOVA_CHECK_EQ(disk.size("nope.txt"), static_cast<std::uintmax_t>(0));

    // ---- nested key -> folder khud ban jaata hai ----
    NOVA_CHECK_TRUE(disk.put("uploads/2026/photo.txt", "deep"));
    NOVA_CHECK_TRUE(disk.exists("uploads/2026/photo.txt"));
    NOVA_CHECK_TRUE(FileSystem::isDirectory(disk.path("uploads/2026")));
    NOVA_CHECK_STR_EQ(disk.get("uploads/2026/photo.txt").value(), "deep");

    // ---- overwrite ----
    NOVA_CHECK_TRUE(disk.put("hello.txt", "badla hua"));
    NOVA_CHECK_STR_EQ(disk.get("hello.txt").value(), "badla hua");

    // ---- bytes ----
    const std::vector<std::uint8_t> raw = {0x00, 0x01, 0xFE, 0xFF};
    NOVA_CHECK_TRUE(disk.putBytes("bin/data.bin", raw.data(), raw.size()));
    const std::optional<std::vector<std::uint8_t>> back = disk.getBytes("bin/data.bin");
    NOVA_CHECK_TRUE(back.has_value());
    NOVA_CHECK_EQ(back->size(), static_cast<std::size_t>(4));
    NOVA_CHECK_EQ((*back)[2], static_cast<std::uint8_t>(0xFE));

    // ---- putFile ----
    TempFile source("nova-storage-src");
    source.write("file se aaya");
    NOVA_CHECK_TRUE(disk.putFile("copied/from-file.txt", source.path()));
    NOVA_CHECK_STR_EQ(disk.get("copied/from-file.txt").value(), "file se aaya");
    NOVA_CHECK_FALSE(disk.putFile("x.txt", "/kahin/nahi/maujood.txt"));

    // ---- list ----
    const std::vector<std::string> all = disk.list();
    NOVA_CHECK_EQ(all.size(), static_cast<std::size_t>(4));
    if (all.size() == 4) {
        NOVA_CHECK_STR_EQ(all[0], "bin/data.bin");           // sorted
        NOVA_CHECK_STR_EQ(all[3], "uploads/2026/photo.txt");
    }

    const std::vector<std::string> uploads = disk.list("uploads/");
    NOVA_CHECK_EQ(uploads.size(), static_cast<std::size_t>(1));
    if (uploads.size() == 1) NOVA_CHECK_STR_EQ(uploads[0], "uploads/2026/photo.txt");
    NOVA_CHECK_EQ(disk.count("uploads/"), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(disk.list("kuch-nahi/").size(), static_cast<std::size_t>(0));

    // ---- remove ----
    NOVA_CHECK_TRUE(disk.remove("copied/from-file.txt"));
    NOVA_CHECK_FALSE(disk.exists("copied/from-file.txt"));
    NOVA_CHECK_FALSE(disk.remove("copied/from-file.txt"));    // dobara -> false

    // ---- path / url ----
    NOVA_CHECK_STR_EQ(disk.path("hello.txt"), root + "/hello.txt");
    NOVA_CHECK_STR_EQ(disk.url("hello.txt", "https://cdn.example.com/"),
                      "https://cdn.example.com/hello.txt");
    NOVA_CHECK_STR_EQ(disk.url("uploads/2026/photo.txt", "https://cdn.example.com"),
                      "https://cdn.example.com/uploads/2026/photo.txt");
    NOVA_CHECK_STR_EQ(disk.url("hello.txt"), "/hello.txt");
    NOVA_CHECK_STR_EQ(disk.url("a b.txt", "https://cdn.example.com"),
                      "https://cdn.example.com/a%20b.txt");

    // ---- path traversal protection ----
    NOVA_CHECK_FALSE(Disk::isValidKey("../secret.txt"));
    NOVA_CHECK_FALSE(Disk::isValidKey("a/../../secret.txt"));
    NOVA_CHECK_FALSE(Disk::isValidKey("/etc/passwd"));
    NOVA_CHECK_FALSE(Disk::isValidKey(""));
    NOVA_CHECK_FALSE(Disk::isValidKey("a\\b.txt"));
    NOVA_CHECK_FALSE(Disk::isValidKey("C:/windows/win.ini"));
    NOVA_CHECK_TRUE(Disk::isValidKey("a/b/c.txt"));
    NOVA_CHECK_TRUE(Disk::isValidKey("uploads/"));

    NOVA_CHECK_FALSE(disk.put("../escape.txt", "nahi"));
    NOVA_CHECK_FALSE(disk.put("/abs.txt", "nahi"));
    NOVA_CHECK_FALSE(disk.put("a/../../escape.txt", "nahi"));
    NOVA_CHECK_FALSE(disk.exists("../escape.txt"));
    NOVA_CHECK_FALSE(disk.get("../escape.txt").has_value());
    NOVA_CHECK_FALSE(disk.remove("../escape.txt"));
    NOVA_CHECK_FALSE(FileSystem::exists(root + "/../escape.txt"));

    bool threw = false;
    try {
        disk.path("../escape.txt");
    } catch (const StorageError&) {
        threw = true;
    }
    NOVA_CHECK_TRUE(threw);

    // ---- cleanKey ----
    NOVA_CHECK_STR_EQ(Disk::cleanKey("a//b/./c.txt"), "a/b/./c.txt");
    NOVA_CHECK_STR_EQ(Disk::cleanKey("a/b/"), "a/b");

    // ---- galat root ----
    bool badRoot = false;
    try {
        Disk empty("");
    } catch (const StorageError&) {
        badRoot = true;
    }
    NOVA_CHECK_TRUE(badRoot);

    FileSystem::removeAll(root);
    NOVA_CHECK_FALSE(FileSystem::exists(root));
}

// ============================================================
//  2. Signed URLs
// ============================================================
{
    const std::string secret = "nova-top-secret";
    const std::int64_t expiresAt = 1893456000;              // 2030-01-01

    // ---- signature deterministic ----
    const std::string sig = SignedUrl::signature("docs/a.pdf", expiresAt, secret);
    NOVA_CHECK_EQ(sig.size(), static_cast<std::size_t>(64));
    NOVA_CHECK_STR_EQ(sig, SignedUrl::signature("docs/a.pdf", expiresAt, secret));
    NOVA_CHECK_STR_NE(sig, SignedUrl::signature("docs/b.pdf", expiresAt, secret));
    NOVA_CHECK_STR_NE(sig, SignedUrl::signature("docs/a.pdf", expiresAt + 1, secret));
    NOVA_CHECK_STR_NE(sig, SignedUrl::signature("docs/a.pdf", expiresAt, "dusra-secret"));

    // ---- query string ----
    const std::string query = SignedUrl::queryString("docs/a.pdf", expiresAt, secret);
    NOVA_CHECK_STR_EQ(query, "expires=" + std::to_string(expiresAt) + "&signature=" + sig);

    // ---- full url ----
    const std::string url = SignedUrl::build("https://cdn.example.com/", "docs/a.pdf", expiresAt,
                                             secret);
    NOVA_CHECK_STR_EQ(url, "https://cdn.example.com/docs/a.pdf?" + query);
    NOVA_CHECK_STR_EQ(SignedUrl::keyFromUrl(url), "docs/a.pdf");

    // ---- verify ok ----
    const std::int64_t now = 1893455999;                    // expiry se 1 sec pehle
    SignedUrl::Verification ok = SignedUrl::verify(url, secret, now);
    NOVA_CHECK_TRUE(ok.ok);
    NOVA_CHECK_STR_EQ(ok.reason, "ok");

    // ---- expired ----
    SignedUrl::Verification expired = SignedUrl::verify(url, secret, expiresAt);
    NOVA_CHECK_FALSE(expired.ok);
    NOVA_CHECK_STR_EQ(expired.reason, "expired");
    NOVA_CHECK_TRUE(SignedUrl::isExpired(expiresAt, expiresAt + 10));
    NOVA_CHECK_FALSE(SignedUrl::isExpired(expiresAt, expiresAt - 1));

    // ---- tampered key / expiry / signature / secret ----
    SignedUrl::Verification tamperedKey = SignedUrl::verify(
        "https://cdn.example.com/docs/evil.pdf?" + query, secret, now);
    NOVA_CHECK_FALSE(tamperedKey.ok);
    NOVA_CHECK_STR_EQ(tamperedKey.reason, "bad signature");

    SignedUrl::Verification tamperedExpiry = SignedUrl::verify(
        "https://cdn.example.com/docs/a.pdf?expires=" + std::to_string(expiresAt + 99999)
            + "&signature=" + sig, secret, now);
    NOVA_CHECK_FALSE(tamperedExpiry.ok);
    NOVA_CHECK_STR_EQ(tamperedExpiry.reason, "bad signature");

    SignedUrl::Verification wrongSecret = SignedUrl::verify(url, "galat-secret", now);
    NOVA_CHECK_FALSE(wrongSecret.ok);
    NOVA_CHECK_STR_EQ(wrongSecret.reason, "bad signature");

    SignedUrl::Verification noQuery = SignedUrl::verify("https://cdn.example.com/docs/a.pdf",
                                                        secret, now);
    NOVA_CHECK_FALSE(noQuery.ok);
    NOVA_CHECK_STR_EQ(noQuery.reason, "missing query");

    SignedUrl::Verification noSig = SignedUrl::verify(
        "https://cdn.example.com/docs/a.pdf?expires=" + std::to_string(expiresAt), secret, now);
    NOVA_CHECK_FALSE(noSig.ok);
    NOVA_CHECK_STR_EQ(noSig.reason, "missing signature");

    SignedUrl::Verification badExpires = SignedUrl::verifyParams("docs/a.pdf", "kal", sig, secret,
                                                                 now);
    NOVA_CHECK_FALSE(badExpires.ok);
    NOVA_CHECK_STR_EQ(badExpires.reason, "invalid expires");

    SignedUrl::Verification emptyKey = SignedUrl::verifyParams("", std::to_string(expiresAt), sig,
                                                               secret, now);
    NOVA_CHECK_FALSE(emptyKey.ok);
    NOVA_CHECK_STR_EQ(emptyKey.reason, "missing key");

    // ---- verifyParams seedha ----
    SignedUrl::Verification direct = SignedUrl::verifyParams("docs/a.pdf",
                                                             std::to_string(expiresAt), sig,
                                                             secret, now);
    NOVA_CHECK_TRUE(direct.ok);

    // ---- default now (system clock) — 2030 wala abhi valid hai ----
    NOVA_CHECK_TRUE(SignedUrl::verify(url, secret).ok);

    // ---- parseQuery ----
    const std::map<std::string, std::string> parsed = SignedUrl::parseQuery(
        "a=1&b=hello%20world&c=");
    NOVA_CHECK_EQ(parsed.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_STR_EQ(parsed.at("a"), "1");
    NOVA_CHECK_STR_EQ(parsed.at("b"), "hello world");
    NOVA_CHECK_STR_EQ(parsed.at("c"), "");

    // ---- encode / decode ----
    NOVA_CHECK_STR_EQ(SignedUrl::encodeComponent("a b/c~d_e-f.g"), "a%20b%2Fc~d_e-f.g");
    NOVA_CHECK_STR_EQ(SignedUrl::encodeComponent("a b/c", false), "a%20b/c");
    NOVA_CHECK_STR_EQ(SignedUrl::decodeComponent("a%20b%2Fc"), "a b/c");
    NOVA_CHECK_STR_EQ(SignedUrl::decodeComponent("plain"), "plain");

    // ---- encoded key wale url ka verify ----
    const std::string spaceUrl = SignedUrl::build("https://cdn.example.com", "my docs/a b.pdf",
                                                  expiresAt, secret);
    NOVA_CHECK_STR_EQ(spaceUrl,
                      "https://cdn.example.com/my%20docs/a%20b.pdf?expires="
                          + std::to_string(expiresAt) + "&signature="
                          + SignedUrl::signature("my docs/a b.pdf", expiresAt, secret));
    NOVA_CHECK_TRUE(SignedUrl::verify(spaceUrl, secret, now).ok);
}

// ============================================================
//  3. S3 SigV4 — AWS ke official test vectors
// ============================================================
{
    // AWS docs ka example: GET Object with Range, 24 May 2013 00:00:00 UTC
    const std::int64_t vectorTime = 1369353600;
    NOVA_CHECK_STR_EQ(S3Driver::amzDate(vectorTime), "20130524T000000Z");
    NOVA_CHECK_STR_EQ(S3Driver::dateStamp(vectorTime), "20130524");

    // empty payload ka sha256 (AWS docs me yahi hai)
    NOVA_CHECK_STR_EQ(S3Driver::sha256Hex(""),
                      "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    NOVA_CHECK_STR_EQ(S3Driver::sha256Hex("hello"),
                      "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824");

    S3Config cfg;
    cfg.endpoint = "https://s3.amazonaws.com";
    cfg.bucket = "examplebucket";
    cfg.region = "us-east-1";
    cfg.accessKey = "AKIAIOSFODNN7EXAMPLE";
    cfg.secretKey = "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY";
    cfg.pathStyle = false;
    S3Driver s3(cfg);

    // virtual-host style host
    NOVA_CHECK_STR_EQ(s3.host(), "examplebucket.s3.amazonaws.com");
    NOVA_CHECK_STR_EQ(s3.canonicalUri("test.txt"), "/test.txt");

    // ---- canonical request (AWS docs ka exact text) ----
    std::map<std::string, std::string> headers;
    headers["host"] = "examplebucket.s3.amazonaws.com";
    headers["range"] = "bytes=0-9";
    headers["x-amz-content-sha256"] = S3Driver::sha256Hex("");
    headers["x-amz-date"] = "20130524T000000Z";
    std::string signedHeaders;
    const std::string creq = S3Driver::canonicalRequest("GET", "/test.txt", "", headers,
                                                        S3Driver::sha256Hex(""), &signedHeaders);
    NOVA_CHECK_STR_EQ(signedHeaders, "host;range;x-amz-content-sha256;x-amz-date");
    NOVA_CHECK_TRUE(creq.rfind("GET\n/test.txt\n\nhost:examplebucket.s3.amazonaws.com\n", 0) == 0);
    NOVA_CHECK_TRUE(creq.find("\n\nhost;range;x-amz-content-sha256;x-amz-date\n") != std::string::npos);
    NOVA_CHECK_STR_EQ(S3Driver::sha256Hex(creq),
                      "7344ae5b7ee6c3e7e6b0fe0640412a37625d1fbfff95c48bbb2dc43964946972");

    // ---- string to sign + signature (AWS ka known signature) ----
    const std::string scope = S3Driver::credentialScope("20130524", "us-east-1");
    NOVA_CHECK_STR_EQ(scope, "20130524/us-east-1/s3/aws4_request");
    const std::string sts = S3Driver::stringToSign("20130524T000000Z", scope, creq);
    NOVA_CHECK_TRUE(sts.rfind("AWS4-HMAC-SHA256\n20130524T000000Z\n", 0) == 0);
    NOVA_CHECK_STR_EQ(S3Driver::sign(cfg.secretKey, "20130524", "us-east-1", "s3", sts),
                      "f0e8bdb87c964420e857bd35b5d6ed310bd44f0170aba48dd91039c6036bdb41");

    // signing key deterministic
    const std::string key = S3Driver::signingKey(cfg.secretKey, "20130524", "us-east-1", "s3");
    NOVA_CHECK_EQ(key.size(), static_cast<std::size_t>(32));
    NOVA_CHECK_STR_EQ(key, S3Driver::signingKey(cfg.secretKey, "20130524", "us-east-1", "s3"));

    // ---- signHeaders: fixed time -> fixed Authorization header ----
    std::map<std::string, std::string> extra;
    extra["range"] = "bytes=0-9";
    const std::map<std::string, std::string> signedHdrs =
        s3.signHeaders("GET", "/test.txt", "", extra, S3Driver::sha256Hex(""), vectorTime);
    NOVA_CHECK_STR_EQ(signedHdrs.at("Authorization"),
                      "AWS4-HMAC-SHA256 "
                      "Credential=AKIAIOSFODNN7EXAMPLE/20130524/us-east-1/s3/aws4_request, "
                      "SignedHeaders=host;range;x-amz-content-sha256;x-amz-date, "
                      "Signature=f0e8bdb87c964420e857bd35b5d6ed310bd44f0170aba48dd91039c6036bdb41");
    NOVA_CHECK_STR_EQ(signedHdrs.at("x-amz-date"), "20130524T000000Z");
    NOVA_CHECK_STR_EQ(signedHdrs.at("Host"), "examplebucket.s3.amazonaws.com");
    NOVA_CHECK_STR_EQ(signedHdrs.at("x-amz-content-sha256"), S3Driver::sha256Hex(""));
    NOVA_CHECK_EQ(signedHdrs.size(), static_cast<std::size_t>(5));   // + range

    // same input -> same header (deterministic)
    NOVA_CHECK_STR_EQ(s3.signHeaders("GET", "/test.txt", "", extra, S3Driver::sha256Hex(""),
                                     vectorTime).at("Authorization"),
                      signedHdrs.at("Authorization"));
    // dusra time -> dusra signature
    NOVA_CHECK_STR_NE(s3.signHeaders("GET", "/test.txt", "", extra, S3Driver::sha256Hex(""),
                                     vectorTime + 60).at("Authorization"),
                      signedHdrs.at("Authorization"));
    // dusra payload -> dusra signature
    NOVA_CHECK_STR_NE(s3.signHeaders("PUT", "/test.txt", "", extra, S3Driver::sha256Hex("data"),
                                     vectorTime).at("Authorization"),
                      signedHdrs.at("Authorization"));

    // ---- presigned URL (AWS docs ka known signature) ----
    std::string queryOut;
    std::string creqOut;
    const std::string presig = s3.presignedSignature("test.txt", 86400, vectorTime, &queryOut,
                                                     &creqOut);
    NOVA_CHECK_STR_EQ(presig, "aeeed9bbccd4d02ee5c0109b86d86835f995330da4c265957d157751f604d404");
    NOVA_CHECK_STR_EQ(queryOut,
                      "X-Amz-Algorithm=AWS4-HMAC-SHA256&"
                      "X-Amz-Credential=AKIAIOSFODNN7EXAMPLE%2F20130524%2Fus-east-1%2Fs3%2Faws4_request&"
                      "X-Amz-Date=20130524T000000Z&X-Amz-Expires=86400&X-Amz-SignedHeaders=host");
    NOVA_CHECK_TRUE(creqOut.rfind("GET\n/test.txt\nX-Amz-Algorithm=", 0) == 0);
    NOVA_CHECK_TRUE(creqOut.find("\nhost:examplebucket.s3.amazonaws.com\n\nhost\n"
                                 "UNSIGNED-PAYLOAD") != std::string::npos);

    const std::string presigned = s3.presignedUrl("test.txt", 86400, vectorTime);
    NOVA_CHECK_TRUE(presigned.rfind("https://examplebucket.s3.amazonaws.com/test.txt?", 0) == 0);
    NOVA_CHECK_TRUE(presigned.find("X-Amz-Signature=" + presig) != std::string::npos);
    NOVA_CHECK_TRUE(presigned.find("X-Amz-Expires=86400") != std::string::npos);

    // ---- path-style config ----
    S3Config pathCfg = cfg;
    pathCfg.pathStyle = true;
    pathCfg.endpoint = "http://127.0.0.1:9000/";
    pathCfg.bucket = "nova-files";
    S3Driver pathS3(pathCfg);
    NOVA_CHECK_STR_EQ(pathS3.host(), "127.0.0.1:9000");
    NOVA_CHECK_STR_EQ(pathS3.canonicalUri("docs/a b.txt"), "/nova-files/docs/a%20b.txt");
    NOVA_CHECK_STR_EQ(pathS3.objectUrl("docs/a.txt"), "http://127.0.0.1:9000/nova-files/docs/a.txt");
    NOVA_CHECK_STR_NE(pathS3.presignedUrl("docs/a.txt", 60, vectorTime),
                      s3.presignedUrl("test.txt", 60, vectorTime));
    NOVA_CHECK_TRUE(pathS3.presignedUrl("docs/a.txt", 60, vectorTime)
                        .find("http://127.0.0.1:9000/nova-files/docs/a.txt?X-Amz-Algorithm=")
                        == 0);

    // ---- uri encode + canonical query ----
    NOVA_CHECK_STR_EQ(S3Driver::uriEncode("a b/c"), "a%20b%2Fc");
    NOVA_CHECK_STR_EQ(S3Driver::uriEncode("a b/c", false), "a%20b/c");
    NOVA_CHECK_STR_EQ(S3Driver::uriEncode("~-_.a"), "~-_.a");
    std::map<std::string, std::string> query;
    query["prefix"] = "docs/";
    query["list-type"] = "2";
    NOVA_CHECK_STR_EQ(S3Driver::canonicalQueryString(query), "list-type=2&prefix=docs%2F");

    // ---- session token canonical me aata hai ----
    S3Config tokenCfg = cfg;
    tokenCfg.sessionToken = "TOKEN123";
    S3Driver tokenS3(tokenCfg);
    const std::map<std::string, std::string> tokenSigned =
        tokenS3.signHeaders("GET", "/test.txt", "", {}, S3Driver::sha256Hex(""), vectorTime);
    NOVA_CHECK_STR_EQ(tokenSigned.at("x-amz-security-token"), "TOKEN123");
    NOVA_CHECK_TRUE(tokenSigned.at("Authorization").find("x-amz-security-token")
                    != std::string::npos);
    NOVA_CHECK_STR_NE(tokenSigned.at("Authorization"), signedHdrs.at("Authorization"));
}

// ============================================================
//  4. S3 round trip — local fake HTTP endpoint (koi asli S3 nahi)
// ============================================================
{
    std::map<std::string, std::string> store;      // key -> body
    std::string lastAuthorization;
    std::string lastAmzDate;
    std::mutex stateMutex;

    Server server;
    server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(2);
    server.onRequest([&](const Http::Request& req, Http::Response& res) {
        std::lock_guard<std::mutex> lock(stateMutex);
        lastAuthorization = req.header("Authorization");
        lastAmzDate = req.header("x-amz-date");
        const std::string path = req.path();       // /nova-files/<key>
        const std::string marker = "/nova-files/";
        if (req.isGet() && path == marker) {
            // list bucket (list-type=2) — pehle yahi check, warna "/nova-files/" bhi
            // object path jaisa lagta hai
            std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                              "<ListBucketResult xmlns=\"http://s3.amazonaws.com/doc/2006-03-01/\">"
                              "<Name>nova-files</Name><KeyCount>" + std::to_string(store.size())
                              + "</KeyCount>";
            for (const auto& item : store) {
                xml += "<Contents><Key>" + item.first + "</Key><LastModified>"
                    + "2026-01-01T00:00:00.000Z</LastModified><ETag>\"abc\"</ETag><Size>"
                    + std::to_string(item.second.size()) + "</Size></Contents>";
            }
            xml += "</ListBucketResult>";
            res = Http::Response::text(xml);
            res.setContentType("application/xml");
            return;
        }
        if (path.rfind(marker, 0) == 0) {
            const std::string key = path.substr(marker.size());
            if (req.isPut()) {
                store[key] = req.body();
                res.setStatus(200);
                return;
            }
            if (req.isDelete()) {
                store.erase(key);
                res.setStatus(204);
                return;
            }
            if (req.isGet()) {
                const auto it = store.find(key);
                if (it == store.end()) {
                    res = Http::Response::notFound("NoSuchKey");
                    return;
                }
                res = Http::Response::text(it->second);
                return;
            }
            res.setStatus(405);
            return;
        }
        res.setStatus(404);
    });

    if (!server.startAsync()) {
        NOVA_CHECK_MSG(false, "fake S3 server start nahi hua");
    } else {
        S3Config cfg;
        cfg.endpoint = "http://127.0.0.1:" + std::to_string(server.boundPort());
        cfg.bucket = "nova-files";
        cfg.region = "ap-south-1";
        cfg.accessKey = "AKIAIOSFODNN7EXAMPLE";
        cfg.secretKey = "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY";
        cfg.pathStyle = true;
        cfg.timeoutSeconds = 5;
        S3Driver s3(cfg);

        // put
        NOVA_CHECK_TRUE(s3.putObject("docs/a.txt", "hello s3", "text/plain"));
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            NOVA_CHECK_TRUE(lastAuthorization.rfind(
                                "AWS4-HMAC-SHA256 Credential=AKIAIOSFODNN7EXAMPLE/", 0) == 0);
            NOVA_CHECK_TRUE(lastAuthorization.find("SignedHeaders=host;x-amz-content-sha256;"
                                                   "x-amz-date") != std::string::npos);
            NOVA_CHECK_TRUE(lastAuthorization.find("Signature=") != std::string::npos);
            NOVA_CHECK_EQ(lastAmzDate.size(), static_cast<std::size_t>(16));   // 20260101T000000Z
            NOVA_CHECK_STR_EQ(store.at("docs/a.txt"), "hello s3");
        }

        // get
        const std::optional<std::string> got = s3.getObject("docs/a.txt");
        NOVA_CHECK_TRUE(got.has_value());
        NOVA_CHECK_STR_EQ(*got, "hello s3");

        // missing object -> nullopt + error
        NOVA_CHECK_FALSE(s3.getObject("docs/nahi.txt").has_value());
        NOVA_CHECK_FALSE(s3.lastError().empty());

        // list
        NOVA_CHECK_TRUE(s3.putObject("docs/b.txt", "second", "text/plain"));
        const std::vector<S3Object> objects = s3.listObjects("docs/");
        NOVA_CHECK_EQ(objects.size(), static_cast<std::size_t>(2));
        if (objects.size() == 2) {
            NOVA_CHECK_STR_EQ(objects[0].key, "docs/a.txt");
            NOVA_CHECK_EQ(objects[0].size, static_cast<std::uintmax_t>(8));
            NOVA_CHECK_STR_EQ(objects[1].key, "docs/b.txt");
            NOVA_CHECK_STR_EQ(objects[0].etag, "\"abc\"");
        }

        // delete
        NOVA_CHECK_TRUE(s3.deleteObject("docs/a.txt"));
        NOVA_CHECK_FALSE(s3.getObject("docs/a.txt").has_value());
        NOVA_CHECK_EQ(s3.listObjects().size(), static_cast<std::size_t>(1));

        // dead endpoint -> graceful false (throw nahi)
        S3Config dead = cfg;
        dead.endpoint = "http://127.0.0.1:1";
        dead.timeoutSeconds = 2;
        S3Driver deadS3(dead);
        NOVA_CHECK_FALSE(deadS3.putObject("x.txt", "data"));
        NOVA_CHECK_FALSE(deadS3.getObject("x.txt").has_value());
        NOVA_CHECK_FALSE(deadS3.lastError().empty());

        server.stop();
        server.wait();
    }
}

// ============================================================
//  5. Image helpers
// ============================================================
{
    const std::string png = makePng(640, 480);
    const ImageInfo pngInfo = ImageInfo::detect(png);
    NOVA_CHECK_TRUE(pngInfo.valid());
    NOVA_CHECK_TRUE(pngInfo.format == ImageFormat::Png);
    NOVA_CHECK_EQ(pngInfo.width, 640);
    NOVA_CHECK_EQ(pngInfo.height, 480);
    NOVA_CHECK_STR_EQ(pngInfo.formatName(), "png");
    NOVA_CHECK_STR_EQ(pngInfo.extension(), "png");
    NOVA_CHECK_TRUE(pngInfo.hasDimensions());
    NOVA_CHECK_EQ(pngInfo.bytes, png.size());
    NOVA_CHECK_TRUE(ImageInfo::isImage(png));
    NOVA_CHECK_TRUE(ImageInfo::formatOf(png) == ImageFormat::Png);

    const std::string jpeg = makeJpeg(1280, 720);
    const ImageInfo jpegInfo = ImageInfo::detect(jpeg);
    NOVA_CHECK_TRUE(jpegInfo.valid());
    NOVA_CHECK_TRUE(jpegInfo.format == ImageFormat::Jpeg);
    NOVA_CHECK_EQ(jpegInfo.width, 1280);
    NOVA_CHECK_EQ(jpegInfo.height, 720);
    NOVA_CHECK_STR_EQ(jpegInfo.formatName(), "jpeg");
    NOVA_CHECK_STR_EQ(jpegInfo.extension(), "jpg");
    NOVA_CHECK_TRUE(ImageInfo::isImage(jpeg));

    const std::string gif = makeGif(32, 16);
    const ImageInfo gifInfo = ImageInfo::detect(gif);
    NOVA_CHECK_TRUE(gifInfo.valid());
    NOVA_CHECK_TRUE(gifInfo.format == ImageFormat::Gif);
    NOVA_CHECK_EQ(gifInfo.width, 32);
    NOVA_CHECK_EQ(gifInfo.height, 16);
    NOVA_CHECK_STR_EQ(gifInfo.formatName(), "gif");

    const std::string webp = makeWebpVp8x(200, 100);
    const ImageInfo webpInfo = ImageInfo::detect(webp);
    NOVA_CHECK_TRUE(webpInfo.valid());
    NOVA_CHECK_TRUE(webpInfo.format == ImageFormat::Webp);
    NOVA_CHECK_EQ(webpInfo.width, 200);
    NOVA_CHECK_EQ(webpInfo.height, 100);
    NOVA_CHECK_STR_EQ(webpInfo.formatName(), "webp");

    // non-images
    const ImageInfo text = ImageInfo::detect("ye image nahi hai, sirf text hai");
    NOVA_CHECK_FALSE(text.valid());
    NOVA_CHECK_FALSE(text.hasDimensions());
    NOVA_CHECK_STR_EQ(text.formatName(), "unknown");
    NOVA_CHECK_STR_EQ(text.extension(), "");
    NOVA_CHECK_FALSE(ImageInfo::isImage("hello"));
    NOVA_CHECK_FALSE(ImageInfo::isImage(""));
    NOVA_CHECK_FALSE(ImageInfo::detect("short").valid());

    // PNG magic hai par dimensions ke liye bytes kam -> format pata, size 0
    const ImageInfo cut = ImageInfo::detect(png.substr(0, 12));
    NOVA_CHECK_TRUE(cut.valid());
    NOVA_CHECK_TRUE(cut.format == ImageFormat::Png);
    NOVA_CHECK_EQ(cut.width, 0);
    NOVA_CHECK_FALSE(cut.hasDimensions());

    // nullptr / zero size
    NOVA_CHECK_FALSE(ImageInfo::detect(static_cast<const std::uint8_t*>(nullptr), 0).valid());

    // raw pointer overload
    const ImageInfo fromPtr = ImageInfo::detect(reinterpret_cast<const std::uint8_t*>(jpeg.data()),
                                                jpeg.size());
    NOVA_CHECK_EQ(fromPtr.width, 1280);
}

// ============================================================
//  6. Upload helper
// ============================================================
{
    // ---- sanitise ----
    NOVA_CHECK_STR_EQ(sanitiseFilename("../../etc/passwd"), "passwd");
    NOVA_CHECK_STR_EQ(sanitiseFilename("C:\\Users\\a\\photo.png"), "photo.png");
    NOVA_CHECK_STR_EQ(sanitiseFilename("my photo (1).PNG"), "my-photo-1-.PNG");
    NOVA_CHECK_STR_EQ(sanitiseFilename(".."), "file");
    NOVA_CHECK_STR_EQ(sanitiseFilename(""), "file");
    NOVA_CHECK_STR_EQ(sanitiseFilename(".hidden"), "hidden");
    NOVA_CHECK_STR_EQ(sanitiseFilename("naam..."), "naam");
    NOVA_CHECK_FALSE(sanitiseFilename("../../x.txt").find('/') != std::string::npos);
    NOVA_CHECK_TRUE(sanitiseFilename(std::string(500, 'a')).size() <= 100);

    // ---- unique ----
    const std::string a = uniqueFilename("photo.png");
    const std::string b = uniqueFilename("photo.png");
    NOVA_CHECK_STR_NE(a, b);
    NOVA_CHECK_TRUE(a.rfind("photo-", 0) == 0);
    NOVA_CHECK_TRUE(a.size() > 4 && a.substr(a.size() - 4) == ".png");
    NOVA_CHECK_TRUE(uniqueFilename("../../etc/passwd").rfind("passwd-", 0) == 0);

    // ---- storeUpload ----
    const std::string root = tempRoot("upload");
    Disk disk(root);

    const std::string png = makePng(16, 16);
    const StoredUpload stored = storeUpload(disk, "../../secret dir/My Photo.png", png, "uploads");
    NOVA_CHECK_TRUE(stored.key.rfind("uploads/My-Photo-", 0) == 0);
    NOVA_CHECK_EQ(stored.size, static_cast<std::uintmax_t>(png.size()));
    NOVA_CHECK_TRUE(stored.image.valid());
    NOVA_CHECK_EQ(stored.image.width, 16);
    NOVA_CHECK_TRUE(disk.exists(stored.key));
    NOVA_CHECK_STR_EQ(disk.get(stored.key).value(), png);
    NOVA_CHECK_FALSE(stored.key.find("..") != std::string::npos);

    // doosra upload same naam se -> alag key
    const StoredUpload second = storeUpload(disk, "My Photo.png", png, "uploads");
    NOVA_CHECK_STR_NE(second.key, stored.key);
    NOVA_CHECK_EQ(disk.count("uploads/"), static_cast<std::size_t>(2));

    // prefix khali -> root me
    const StoredUpload rootUpload = storeUpload(disk, "plain.txt", "text data", "");
    NOVA_CHECK_TRUE(rootUpload.key.rfind("plain-", 0) == 0);
    NOVA_CHECK_FALSE(rootUpload.image.valid());
    NOVA_CHECK_TRUE(disk.exists(rootUpload.key));

    // image ka extension missing -> detect se lag jaata hai
    const StoredUpload noExt = storeUpload(disk, "blob", png, "uploads");
    NOVA_CHECK_TRUE(noExt.filename.size() > 4
                    && noExt.filename.substr(noExt.filename.size() - 4) == ".png");

    // imagesOnly -> non-image par throw
    bool threw = false;
    try {
        storeUpload(disk, "notes.txt", "ye text hai", "uploads", true);
    } catch (const StorageError&) {
        threw = true;
    }
    NOVA_CHECK_TRUE(threw);
    NOVA_CHECK_TRUE(storeUpload(disk, "ok.png", png, "uploads", true).image.valid());

    // upload ke baad list me dikhta hai
    NOVA_CHECK_TRUE(disk.count("uploads/") >= 3);

    FileSystem::removeAll(root);
}

NOVA_TEST_END()
