# Storage — File Storage (Section C)

Nova ka storage layer: local disk driver, signed URLs, S3-compatible driver
(AWS Signature V4) aur chhote image/upload helpers. Sab kuch
`#include <nova/Storage.hpp>` se aata hai.

```cpp
#include <nova/Storage.hpp>

nova::Storage::Disk disk("/var/www/storage/app");
disk.put("uploads/a.txt", "hello");
auto text = disk.get("uploads/a.txt");   // std::optional<std::string>
```

Har galti (galat key, disk fail, galat config) `nova::Storage::StorageError`
throw karta hai — jo `std::runtime_error` hi hai.

---

## 1. `nova::Storage::Disk` — local disk driver

Ek folder ko "storage root" maan leta hai. Root na ho to khud bana leta hai.

```cpp
nova::Storage::Disk disk("/var/www/storage/app");

disk.put("uploads/a.txt", "hello");            // folder khud ban jaata hai
disk.putBytes("bin/data.bin", raw.data(), raw.size());
disk.putFile("copies/a.txt", "/tmp/a.txt");    // ek file copy karke store

auto text = disk.get("uploads/a.txt");         // std::optional<std::string>
auto raw  = disk.getBytes("bin/data.bin");     // std::optional<std::vector<uint8_t>>

disk.exists("uploads/a.txt");                  // true
disk.size("uploads/a.txt");                    // bytes (missing -> 0)
disk.remove("uploads/a.txt");                  // true = hata diya

disk.list();                                   // saari keys (sorted)
disk.list("uploads/");                         // prefix wali keys
disk.count("uploads/");                        // kitni keys

disk.path("uploads/a.txt");                    // /var/www/storage/app/uploads/a.txt
disk.url("uploads/a.txt", "https://cdn.example.com");
// https://cdn.example.com/uploads/a.txt
```

### Path traversal protection

Key kabhi root se bahar nahi ja sakti. `..`, absolute keys (`/etc/passwd`),
backslash (`a\b`), drive letter (`C:/...`), control characters — sab reject
hote hain:

```cpp
nova::Storage::Disk::isValidKey("../secret.txt");   // false
nova::Storage::Disk::isValidKey("/etc/passwd");     // false
nova::Storage::Disk::isValidKey("a/b/c.txt");       // true

disk.put("../escape.txt", "x");     // false (kuch nahi likha jaata)
disk.get("../escape.txt");          // std::nullopt
disk.path("../escape.txt");         // StorageError throw
```

`put/get/exists/remove/size` galat key par chup-chaap fail hote hain
(`false` / `nullopt` / `0`), aur `path()` seedha `StorageError` throw karta hai.
`Disk::cleanKey("a//b/")` extra slash hata kar `"a/b"` deta hai.

---

## 2. `nova::Storage::SignedUrl` — HMAC-SHA256 signed URLs

Signature = `hex(HMAC-SHA256(secret, key + "\n" + expiresAt))`.
Compare constant-time hota hai (`nova::Hmac::equals`), isliye timing se
signature leak nahi hota.

```cpp
const std::string secret = "nova-top-secret";
const std::int64_t expiresAt = 1893456000;      // unix seconds

std::string url = nova::Storage::SignedUrl::build(
        "https://cdn.example.com", "docs/a.pdf", expiresAt, secret);
// https://cdn.example.com/docs/a.pdf?expires=1893456000&signature=ab12...

auto v = nova::Storage::SignedUrl::verify(url, secret);
if (!v.ok) {
    v.reason;      // "expired" / "bad signature" / "missing signature" ...
}

// apna time do (test ke liye)
v = nova::Storage::SignedUrl::verify(url, secret, 1893455999);
v = nova::Storage::SignedUrl::verifyParams("docs/a.pdf", "1893456000", sig, secret, now);
```

Verify ke reasons: `ok`, `missing query`, `missing expires`, `missing signature`,
`missing key`, `invalid expires`, `expired`, `bad signature`.

Tukde jo alag se bhi chahiye:

```cpp
nova::Storage::SignedUrl::signature("docs/a.pdf", expiresAt, secret);  // 64 hex
nova::Storage::SignedUrl::queryString("docs/a.pdf", expiresAt, secret);
// expires=1893456000&signature=...

nova::Storage::SignedUrl::parseQuery("a=1&b=hello%20world");   // map
nova::Storage::SignedUrl::keyFromUrl(url);                     // "docs/a.pdf"
nova::Storage::SignedUrl::encodeComponent("a b/c");            // "a%20b%2Fc"
nova::Storage::SignedUrl::decodeComponent("a%20b%2Fc");        // "a b/c"
nova::Storage::SignedUrl::isExpired(expiresAt, now);
nova::Storage::SignedUrl::now();                               // unix seconds
```

URL me key percent-encode hoke jaati hai (space -> `%20`), aur verify ke waqt
wahi key wapas decode hoti hai — isliye `"my docs/a b.pdf"` bhi chalta hai.

---

## 3. `nova::Storage::S3Driver` — S3-compatible driver

AWS Signature V4 (`nova::Crypto` ke `Hmac` + `Sha256` se) aur
`nova::Http::Client` par bana hai. MinIO / Cloudflare R2 / LocalStack / AWS S3
— sab chalte hain.

```cpp
nova::Storage::S3Config cfg;
cfg.endpoint  = "https://s3.ap-south-1.amazonaws.com";
cfg.bucket    = "nova-files";
cfg.region    = "ap-south-1";
cfg.accessKey = "AKIA...";
cfg.secretKey = "wJalr...";
cfg.pathStyle = true;          // true = endpoint/bucket/key, false = bucket.endpoint/key
cfg.timeoutSeconds = 30;
cfg.verifyTls = true;          // default true

nova::Storage::S3Driver s3(cfg);

s3.putObject("docs/a.txt", "hello", "text/plain");
auto body = s3.getObject("docs/a.txt");            // std::optional<std::string>
s3.deleteObject("docs/a.txt");

auto objects = s3.listObjects("docs/", 1000);      // vector<S3Object>
for (const auto& o : objects) {
    o.key; o.size; o.lastModified; o.etag;
}

s3.objectUrl("docs/a.txt");                        // bina sign wala URL
s3.presignedUrl("docs/a.txt", 3600);               // 1 ghante ka GET link
s3.lastError();                                    // fail hone par wajah
```

### Presigned GET URL

```cpp
std::string url = s3.presignedUrl("docs/a.txt", 3600);
// https://endpoint/bucket/docs/a.txt
//   ?X-Amz-Algorithm=AWS4-HMAC-SHA256
//   &X-Amz-Credential=AKIA...%2F20260101%2Fap-south-1%2Fs3%2Faws4_request
//   &X-Amz-Date=20260101T000000Z
//   &X-Amz-Expires=3600
//   &X-Amz-SignedHeaders=host
//   &X-Amz-Signature=...
```

Ye browser ko seedha de sakte ho — 1 ghante me khud expire ho jaata hai.
`sessionToken` set ho to `X-Amz-Security-Token` bhi URL me aata hai.

### SigV4 ke tukde (deterministic, test ke liye public)

Same time + same input -> same signature. Isliye signing ko bina network
ke test kar sakte ho:

```cpp
nova::Storage::S3Driver::sha256Hex("");            // payload ka hash
nova::Storage::S3Driver::amzDate(1369353600);      // "20130524T000000Z"
nova::Storage::S3Driver::dateStamp(1369353600);    // "20130524"
nova::Storage::S3Driver::uriEncode("a b/c");       // "a%20b%2Fc"

std::string signedHeaders;
std::string creq = nova::Storage::S3Driver::canonicalRequest(
        "GET", "/test.txt", "", headers, payloadHash, &signedHeaders);
std::string scope = nova::Storage::S3Driver::credentialScope("20130524", "us-east-1");
std::string sts   = nova::Storage::S3Driver::stringToSign("20130524T000000Z", scope, creq);
std::string sig   = nova::Storage::S3Driver::sign(secretKey, "20130524", "us-east-1", "s3", sts);

// poora Authorization header (fixed time par fixed value)
auto hdrs = s3.signHeaders("GET", "/test.txt", "", {{"range", "bytes=0-9"}},
                           nova::Storage::S3Driver::sha256Hex(""), 1369353600);
hdrs.at("Authorization");
// AWS4-HMAC-SHA256 Credential=AKIAIOSFODNN7EXAMPLE/20130524/us-east-1/s3/aws4_request,
//   SignedHeaders=host;range;x-amz-content-sha256;x-amz-date, Signature=...
```

Self-check: AWS docs ke official vectors (GET Object with `Range`,
2013-05-24 00:00:00 UTC, key `wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY`)
exactly match karte hain —

* canonical request ka sha256: `7344ae5b7ee6c3e7e6b0fe0640412a37625d1fbfff95c48bbb2dc43964946972`
* request signature: `f0e8bdb87c964420e857bd35b5d6ed310bd44f0170aba48dd91039c6036bdb41`
* presigned signature: `aeeed9bbccd4d02ee5c0109b86d86835f995330da4c265957d157751f604d404`

Ye teeno `tests/Storage/StorageTest.cpp` me check hote hain.

### List objects ka XML

`listObjects()` `ListBucketResult` ko `nova::Xml` se parse karta hai —
`/ListBucketResult/Contents` ke andar `Key`, `Size`, `LastModified`, `ETag`.

---

## 4. Image helpers — `nova::Storage::ImageInfo`

Magic bytes se format, aur PNG / JPEG / GIF / WebP ke width-height.

```cpp
auto info = nova::Storage::ImageInfo::detect(bytes);
info.valid();            // image hai?
info.formatName();       // "png" / "jpeg" / "gif" / "webp" / "unknown"
info.extension();        // "png" / "jpg" / "gif" / "webp" / ""
info.width; info.height; // dimensions (na mile to 0)
info.hasDimensions();
info.bytes;              // kitne bytes

nova::Storage::ImageInfo::isImage(bytes);          // true/false
nova::Storage::ImageInfo::formatOf(bytes);         // ImageFormat::Png ...
```

Format kaise pakda jaata hai:

| Format | Magic | Dimensions |
|--------|-------|------------|
| PNG  | `89 50 4E 47 0D 0A 1A 0A` | IHDR se (big-endian) |
| JPEG | `FF D8 FF` | SOF0..SOF3/5..7/9..15 segment se |
| GIF  | `GIF87a` / `GIF89a` | 16-bit little-endian |
| WebP | `RIFF....WEBP` | VP8X / VP8 (lossy) / VP8L (lossless) |

---

## 5. Upload helper — `nova::Storage::storeUpload`

User ke upload ko safe naam se disk par daal deta hai.

```cpp
auto stored = nova::Storage::storeUpload(disk, "../../secret dir/My Photo.png",
                                         bytes, "uploads");
stored.key;        // "uploads/My-Photo-1767...-0.png"  (unique + safe)
stored.filename;   // "My-Photo-1767...-0.png"
stored.size;       // bytes
stored.image;      // ImageInfo (width/height bhi)

// sirf image allow karni ho
nova::Storage::storeUpload(disk, "notes.txt", text, "uploads", true);   // StorageError
```

Tukde alag se:

```cpp
nova::Storage::sanitiseFilename("../../etc/passwd");   // "passwd"
nova::Storage::sanitiseFilename("my photo (1).PNG");   // "my-photo-1-.PNG"
nova::Storage::sanitiseFilename("..");                 // "file"

nova::Storage::uniqueFilename("photo.png");            // "photo-1767...-0.png"
```

Sanitise kya karta hai:

* path ka hissa hata deta hai (`a/b/c.png` -> `c.png`)
* `[A-Za-z0-9._-]` ke alawa sab `-` ban jaata hai
* shuru/ant ke dash aur dot hata dete hain (hidden file / Windows trailing dot)
* naam 100 characters se lamba nahi
* extension missing ho aur bytes image ho to detect se lag jaata hai

---


Naam har haal me 100 characters se chhota rehta hai — bahut lambi extension (100+
chars) wale naam me pehle `size_t` underflow ho jaata tha (cap kaam nahi karta tha).
## Tests

`tests/Storage/StorageTest.cpp` — 230 checks, network ki zaroorat nahi
(S3 ke liye ek local fake HTTP endpoint `nova::Server` se banta hai):

* Disk: put/get/exists/size/remove/list/putFile/bytes, traversal rejection,
  auto folder creation, url/path
* SignedUrl: sign/verify, expired, tampered key/expiry/signature, wrong secret,
  query parse, encode/decode
* S3: AWS ke official SigV4 vectors, canonical request, presigned URL ka shape,
  `signHeaders` determinism, session token, aur local fake endpoint par
  PUT/GET/DELETE/LIST ka poora round trip
* ImageInfo: haath se banaye PNG / JPEG / GIF / WebP bytes
* Upload: sanitise, unique, `storeUpload`, `imagesOnly`
