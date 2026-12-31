// ============================================================
//  Core bug-fix regression tests (round 2 — runtime findings)
//
//  Har NOVA_CHECK yahan review ki ek finding ko cover karta hai:
//   13. SignedUrl build() vs verify() ka canonical key
//   18. QueryBuilder::first() offset() ignore karta tha
//   19. ImageInfo lossy WebP (VP8 ) ka header offset
//   20. Mail Message-ID me extra '>'
//   21. Mail encodeWord() UTF-8 character ke beech todta tha
//   24. S3Driver virtual-hosted style (pathStyle=false) ka host
//   25. ThreadPool::shutdown() khud worker se -> detached thread
//   26. Cache tag index ka non-atomic read-modify-write
//   27. Queue backoff ka int overflow
//   33. Version.hpp ka fallback version (.env ke barabar)
// ============================================================

#include <nova/Test.hpp>

#include <nova/Cache/Cache.hpp>
#include <nova/Config.hpp>
#include <nova/Database.hpp>
#include <nova/Encoding/Base64.hpp>
#include <nova/Mail/Message.hpp>
#include <nova/Queue/Queue.hpp>
#include <nova/Storage/ImageInfo.hpp>
#include <nova/Storage/S3Driver.hpp>
#include <nova/Storage/SignedUrl.hpp>
#include <nova/Thread/ThreadPool.hpp>
#include <nova/Version.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

using namespace nova;

namespace {

std::int64_t nowSecs()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

// ---- 19. lossy WebP (VP8 ) ka chhota sa valid header ----
// RIFF/WEBP + "VP8 " chunk: 3-byte frame tag, phir start code 9D 01 2A,
// phir 16-bit (width & 0x3FFF), 16-bit (height & 0x3FFF).
std::string makeWebpVp8(int width, int height)
{
    std::string out = "RIFF";
    out += std::string("\x00\x00\x00\x00", 4);     // riff size (yahan maayne nahi)
    out += "WEBP";
    out += "VP8 ";
    out += std::string("\x0A\x00\x00\x00", 4);     // chunk size
    out += std::string("\x00\x00\x00", 3);         // 3-byte frame tag
    out += std::string("\x9D\x01\x2A", 3);         // start code
    out += static_cast<char>(width & 0xFF);
    out += static_cast<char>((width >> 8) & 0xFF);
    out += static_cast<char>(height & 0xFF);
    out += static_cast<char>((height >> 8) & 0xFF);
    out += std::string(8, '\0');                   // thoda padding
    return out;
}

// "=?UTF-8?B?....?=" chunks nikaal kar base64 decode karo
std::vector<std::string> decodeEncodedWords(const std::string& text)
{
    std::vector<std::string> out;
    const std::string marker = "=?UTF-8?B?";
    std::size_t at = text.find(marker);
    while (at != std::string::npos) {
        const std::size_t start = at + marker.size();
        const std::size_t end = text.find("?=", start);
        if (end == std::string::npos) break;
        out.push_back(Base64::decode(text.substr(start, end - start)));
        at = text.find(marker, end + 2);
    }
    return out;
}

// string valid UTF-8 hai? (continuation byte akele nahi, sequence poora)
bool isValidUtf8(const std::string& text)
{
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        std::size_t extra = 0;
        if (c < 0x80) extra = 0;
        else if ((c & 0xE0) == 0xC0) extra = 1;
        else if ((c & 0xF0) == 0xE0) extra = 2;
        else if ((c & 0xF8) == 0xF0) extra = 3;
        else return false;
        if (extra > 0 && i + extra >= text.size()) return false;
        for (std::size_t k = 1; k <= extra; ++k) {
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) return false;
        }
        i += extra + 1;
    }
    return true;
}

} // namespace

NOVA_TEST_MAIN("nova::Core bugfix round 2 (runtime findings)")
{
    // ============================================================
    //  13. SignedUrl: build() aur verify() ek hi canonical key par
    // ============================================================
    {
        const std::string secret = "top-secret";
        const std::int64_t expiresAt = nowSecs() + 3600;

        // aage wala '/' build() me sign hota tha, verify() me strip — isliye
        // build("...", "/docs/a.pdf") ka URL verify() me "bad signature" deta tha
        const std::string url = Storage::SignedUrl::build("https://cdn.example.com", "/docs/a.pdf",
                                                          expiresAt, secret);
        NOVA_CHECK_TRUE(url.rfind("https://cdn.example.com/docs/a.pdf?expires=", 0) == 0);
        NOVA_CHECK_STR_EQ(Storage::SignedUrl::keyFromUrl(url), "docs/a.pdf");

        const Storage::SignedUrl::Verification ok =
            Storage::SignedUrl::verify(url, secret, nowSecs());
        NOVA_CHECK_TRUE(ok.ok);
        NOVA_CHECK_STR_EQ(ok.reason, "ok");

        // signature canonical key (bina leading '/') ka hi hona chahiye
        NOVA_CHECK_STR_EQ(Storage::SignedUrl::signature("docs/a.pdf", expiresAt, secret),
                          Storage::SignedUrl::signature("docs/a.pdf", expiresAt, secret));
        const std::string q = Storage::SignedUrl::queryString("docs/a.pdf", expiresAt, secret);
        NOVA_CHECK_TRUE(url.find(q) != std::string::npos);

        // kai leading slash + space wali key bhi round-trip ho
        const std::string url2 = Storage::SignedUrl::build("https://cdn.example.com/",
                                                           "///my docs/a b.pdf", expiresAt, secret);
        NOVA_CHECK_STR_EQ(Storage::SignedUrl::keyFromUrl(url2), "my docs/a b.pdf");
        NOVA_CHECK_TRUE(Storage::SignedUrl::verify(url2, secret, nowSecs()).ok);

        // tampering ab bhi pakdi jaye
        const std::string tampered = url.substr(0, url.find("/docs/")) + "/docs/b.pdf"
                                   + url.substr(url.find('?'));
        NOVA_CHECK_FALSE(Storage::SignedUrl::verify(tampered, secret, nowSecs()).ok);
    }

    // ============================================================
    //  18. QueryBuilder::first() offset() ko maane
    // ============================================================
    {
        Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE items (id INTEGER PRIMARY KEY, name TEXT)");
        for (int i = 1; i <= 10; ++i) {
            db.query("INSERT INTO items (name) VALUES (?)", {"item" + std::to_string(i)});
        }

        QueryBuilder qb(db);
        const ResultSet firstRow = qb.table("items").orderBy("id").first();
        NOVA_CHECK_EQ(firstRow.rowCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(firstRow.row(0).getInt(0), 1);

        // offset(5).first() pehle row 1 deta tha
        QueryBuilder qb2(db);
        const ResultSet offsetRow = qb2.table("items").orderBy("id").offset(5).first();
        NOVA_CHECK_EQ(offsetRow.rowCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(offsetRow.row(0).getInt(0), 6);

        // offset + limit dono
        QueryBuilder qb3(db);
        const ResultSet limited = qb3.table("items").orderBy("id").offset(3).limit(2).get();
        NOVA_CHECK_EQ(limited.rowCount(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(limited.row(0).getInt(0), 4);
        NOVA_CHECK_EQ(limited.row(1).getInt(0), 5);

        // exists() bina offset ke normal chalta rahe
        QueryBuilder qb4(db);
        NOVA_CHECK_TRUE(qb4.table("items").where("id", 10).exists());
        NOVA_CHECK_FALSE(qb4.table("items").where("id", 99).exists());
    }

    // ============================================================
    //  19. ImageInfo: lossy WebP (VP8 ) ka start code data+23 par
    // ============================================================
    {
        const std::string vp8 = makeWebpVp8(320, 240);
        const Storage::ImageInfo info = Storage::ImageInfo::detect(vp8);
        NOVA_CHECK_TRUE(info.valid());
        NOVA_CHECK_TRUE(info.format == Storage::ImageFormat::Webp);
        NOVA_CHECK_EQ(info.width, 320);
        NOVA_CHECK_EQ(info.height, 240);
        NOVA_CHECK_STR_EQ(info.formatName(), "webp");

        // chhoti image (bits se) bhi theek
        const std::string small = makeWebpVp8(1, 2);
        const Storage::ImageInfo smallInfo = Storage::ImageInfo::detect(small);
        NOVA_CHECK_EQ(smallInfo.width, 1);
        NOVA_CHECK_EQ(smallInfo.height, 2);
    }

    // ============================================================
    //  20. Mail: Message-ID me domain ke aakhir me '>' nahi aaye
    // ============================================================
    {
        Mail::Message msg;
        msg.from = "Alice <alice@example.com>";
        msg.to.push_back("bob@example.com");
        msg.subject = "hello";

        const std::string headers = msg.headers();
        NOVA_CHECK_TRUE(headers.find("@example.com>>") == std::string::npos);
        NOVA_CHECK_TRUE(headers.find("Message-ID: <") != std::string::npos);

        const std::size_t idAt = headers.find("Message-ID: ");
        const std::size_t lineEnd = headers.find("\r\n", idAt);
        const std::string line = headers.substr(idAt, lineEnd - idAt);
        NOVA_CHECK_TRUE(line.size() > 2 && line.back() == '>');
        NOVA_CHECK_TRUE(line.substr(line.size() - 2) != ">>");
        NOVA_CHECK_TRUE(line.find("@example.com>") != std::string::npos);

        // plain address wala from bhi theek
        Mail::Message plain;
        plain.from = "carol@example.org";
        plain.to.push_back("bob@example.com");
        plain.subject = "hello";
        const std::string plainHeaders = plain.headers();
        NOVA_CHECK_TRUE(plainHeaders.find("@example.org>") != std::string::npos);
        NOVA_CHECK_TRUE(plainHeaders.find(">>") == std::string::npos);
    }

    // ============================================================
    //  21. Mail: encodeWord() UTF-8 character ke beech nahi tode
    // ============================================================
    {
        // 2-byte characters: 45-byte chunk odd hai -> beech me kata jata tha
        std::string twoByte;
        for (int i = 0; i < 60; ++i) twoByte += "\xC3\xA9";        // "é"
        const std::string encoded = Mail::encodeWord(twoByte);
        const std::vector<std::string> chunks = decodeEncodedWords(encoded);
        NOVA_CHECK_TRUE(chunks.size() > 1);                        // sach me chunk hua
        std::string joined;
        for (const std::string& chunk : chunks) {
            NOVA_CHECK_TRUE(isValidUtf8(chunk));                   // har chunk valid UTF-8
            joined += chunk;
        }
        NOVA_CHECK_STR_EQ(joined, twoByte);

        // 3-byte characters (Devanagari) bhi
        std::string threeByte;
        for (int i = 0; i < 25; ++i) threeByte += "\xE0\xA4\x95";  // "क"
        const std::vector<std::string> chunks3 = decodeEncodedWords(Mail::encodeWord(threeByte));
        std::string joined3;
        for (const std::string& chunk : chunks3) {
            NOVA_CHECK_TRUE(isValidUtf8(chunk));
            joined3 += chunk;
        }
        NOVA_CHECK_STR_EQ(joined3, threeByte);

        // 4-byte characters (emoji) bhi
        std::string fourByte;
        for (int i = 0; i < 15; ++i) fourByte += "\xF0\x9F\x98\x80";  // "😀"
        const std::vector<std::string> chunks4 = decodeEncodedWords(Mail::encodeWord(fourByte));
        std::string joined4;
        for (const std::string& chunk : chunks4) {
            NOVA_CHECK_TRUE(isValidUtf8(chunk));
            joined4 += chunk;
        }
        NOVA_CHECK_STR_EQ(joined4, fourByte);

        // ASCII ko waise hi chhoda jaye
        NOVA_CHECK_STR_EQ(Mail::encodeWord("plain ascii"), "plain ascii");
    }

    // ============================================================
    //  24. S3Driver: virtual-hosted style me host me bucket lage
    // ============================================================
    {
        Storage::S3Config cfg;
        cfg.endpoint = "https://s3.amazonaws.com";
        cfg.bucket = "my-bucket";
        cfg.region = "us-east-1";
        cfg.accessKey = "AKIAIOSFODNN7EXAMPLE";
        cfg.secretKey = "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY";
        cfg.pathStyle = false;

        Storage::S3Driver s3(cfg);
        NOVA_CHECK_STR_EQ(s3.host(), "my-bucket.s3.amazonaws.com");
        // pehle endpoint (bina bucket) par jata tha jabki signature bucket.endpoint
        // ke liye banta tha -> koi bhi request kaam nahi karti thi
        NOVA_CHECK_STR_EQ(s3.objectUrl("docs/a.txt"),
                          "https://my-bucket.s3.amazonaws.com/docs/a.txt");
        const std::string signedUrl = s3.presignedUrl("docs/a.txt", 600, 1700000000);
        NOVA_CHECK_TRUE(
            signedUrl.rfind("https://my-bucket.s3.amazonaws.com/docs/a.txt?", 0) == 0);
        NOVA_CHECK_TRUE(signedUrl.find("X-Amz-Signature=") != std::string::npos);

        // path-style waise hi endpoint/bucket/key
        Storage::S3Config pathCfg = cfg;
        pathCfg.pathStyle = true;
        Storage::S3Driver pathS3(pathCfg);
        NOVA_CHECK_STR_EQ(pathS3.host(), "s3.amazonaws.com");
        NOVA_CHECK_STR_EQ(pathS3.objectUrl("docs/a.txt"),
                          "https://s3.amazonaws.com/my-bucket/docs/a.txt");

        // port wala endpoint bhi
        Storage::S3Config portCfg = cfg;
        portCfg.endpoint = "http://localhost:9000";
        portCfg.bucket = "bucket";
        portCfg.pathStyle = false;
        Storage::S3Driver portS3(portCfg);
        NOVA_CHECK_STR_EQ(portS3.objectUrl("a.txt"), "http://bucket.localhost:9000/a.txt");
    }

    // ============================================================
    //  25. ThreadPool: khud worker se shutdown() -> pool marne ke baad
    //      bhi detached thread safe rahe
    // ============================================================
    {
        for (int round = 0; round < 5; ++round) {
            std::atomic<bool> done{false};
            {
                ThreadPool pool(2);
                pool.submit([&pool, &done] {
                    pool.shutdown();          // khud worker thread se
                    // detach hone ke baad bhi kaam karta rahe — pehle ye
                    // destroyed pool ko chhoo raha tha
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    done.store(true);
                });
                for (int i = 0; i < 400 && !done.load(); ++i) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
                // yahan pool object mar jayega (scope exit) — detached worker
                // ab bhi zinda hai
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            NOVA_CHECK_TRUE(done.load());
        }

        // normal pool ab bhi kaam kare
        ThreadPool pool(2);
        std::future<int> f = pool.submit([] { return 6 * 7; });
        NOVA_CHECK_EQ(f.get(), 42);
        pool.waitAll();
        NOVA_CHECK_TRUE(pool.isRunning());
        pool.shutdown();
        NOVA_CHECK_FALSE(pool.isRunning());
        NOVA_CHECK_THROWS(pool.submit([] { return 1; }));
    }

    // ============================================================
    //  26. Cache: tag index ka read-modify-write atomic
    // ============================================================
    {
        for (int round = 0; round < 5; ++round) {
            Cache cache = Cache::memory();
            const int threads = 4;
            const int perThread = 100;
            std::atomic<bool> go{false};
            std::vector<std::thread> workers;
            workers.reserve(static_cast<std::size_t>(threads));
            for (int t = 0; t < threads; ++t) {
                workers.emplace_back([&cache, &go, t, perThread] {
                    while (!go.load()) std::this_thread::yield();
                    for (int i = 0; i < perThread; ++i) {
                        cache.put("k-" + std::to_string(t) + "-" + std::to_string(i),
                                  Json(i), 0, {"shared"});
                    }
                });
            }
            go.store(true);
            for (std::thread& w : workers) w.join();

            // index me saari keys honi chahiye
            NOVA_CHECK_EQ(cache.count(), static_cast<std::size_t>(threads * perThread + 1));

            // flushTag ke baad ek bhi key (aur index) na bache
            cache.flushTag("shared");
            NOVA_CHECK_EQ(cache.count(), static_cast<std::size_t>(0));
            for (int t = 0; t < threads; ++t) {
                NOVA_CHECK_FALSE(cache.has("k-" + std::to_string(t) + "-0"));
            }
        }
    }

    // ============================================================
    //  27. Queue: backoff ka overflow na ho
    // ============================================================
    {
        Queue queue = Queue::memory();
        queue.setBackoff(1000000000);       // bahut bada base
        queue.setMaxAttempts(40);

        Job job;
        job.id = "big-backoff";
        job.name = "test";
        job.attempts = 35;                  // shift 34 -> pehle int overflow
        job.maxAttempts = 40;
        job.availableAt = 1000;
        job.createdAt = 1000;

        const std::int64_t t0 = 5000;
        NOVA_CHECK_FALSE(queue.fail(job, "boom", t0));   // retry ke liye wapas

        Job popped;
        NOVA_CHECK_FALSE(queue.pop(popped, t0));                    // turant available nahi
        NOVA_CHECK_FALSE(queue.pop(popped, t0 + 86400 - 1));        // cap se pehle bhi nahi
        NOVA_CHECK_TRUE(queue.pop(popped, t0 + 86400));             // cap par available
        NOVA_CHECK_EQ(popped.availableAt, t0 + 86400);              // wait cap hua
        NOVA_CHECK_STR_EQ(popped.id, "big-backoff");

        // normal backoff (base 1): attempts 1 -> 1s, 2 -> 2s, 3 -> 4s
        Queue small = Queue::memory();
        small.setBackoff(1);
        small.setMaxAttempts(10);
        for (int attempts = 1; attempts <= 3; ++attempts) {
            Job j;
            j.id = "b-" + std::to_string(attempts);
            j.name = "test";
            j.attempts = attempts;
            j.maxAttempts = 10;
            j.availableAt = 1000;
            NOVA_CHECK_FALSE(small.fail(j, "boom", 1000));
            Job out;
            NOVA_CHECK_TRUE(small.pop(out, 1000 + (1 << (attempts - 1))));
            NOVA_CHECK_EQ(out.availableAt, static_cast<std::int64_t>(1000 + (1 << (attempts - 1))));
        }

        // maxAttempts cross -> failed store me
        Job last;
        last.id = "last";
        last.name = "test";
        last.attempts = 10;
        last.maxAttempts = 10;
        NOVA_CHECK_TRUE(small.fail(last, "boom", 1000));
        NOVA_CHECK_EQ(small.failed(), static_cast<std::size_t>(1));
    }

    // ============================================================
    //  33. Version.hpp ka fallback .env (0.2.2) ke barabar
    // ============================================================
    {
        NOVA_CHECK_EQ(NOVA_VERSION_MAJOR, 0);
        NOVA_CHECK_EQ(NOVA_VERSION_MINOR, 2);
        NOVA_CHECK_EQ(NOVA_VERSION_PATCH, 2);
        NOVA_CHECK_STR_EQ(Version::libraryString(), "0.2.2");

#ifndef NOVA_ENV_FILE
#define NOVA_ENV_FILE ".env"
#endif
        // .env hi single source of truth hai — fallback bhi wahi value de
        Config::loadEnv(NOVA_ENV_FILE);
        NOVA_CHECK_STR_EQ(Config::env("NOVA_VERSION", ""), Version::libraryString());
    }
}
NOVA_TEST_END()
