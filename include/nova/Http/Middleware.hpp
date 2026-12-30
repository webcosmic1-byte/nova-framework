#pragma once

// ============================================================
//  nova::Http::Middleware — pipeline + ready-made middleware
//
//  Middleware ek function hai:
//      bool fn(const Request& req, Response& res)
//  true  = aage badho (handler chalega)
//  false = yahin rok do (response tumne bhar diya — short-circuit)
//
//  "after" hook wo kaam karta hai jo handler ke baad response par
//  hota hai (ETag lagana, gzip karna, header jodna...).
//  After hooks registration order me chalte hain — isliye
//  etag pehle, gzip baad me register karo.
// ============================================================

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>

namespace nova {
namespace Http {

using MiddlewareFn = std::function<bool(const Request&, Response&)>;
using AfterFn = std::function<void(const Request&, Response&)>;
using NextFn = std::function<void()>;
// onion style: khud next() call karo (ya na karo = short-circuit)
using OnionMiddleware = std::function<void(const Request&, Response&, NextFn)>;

// ============================================================
//  MiddlewarePipeline — naam + before + after wala stage
// ============================================================
struct MiddlewareStage {
    std::string name;
    MiddlewareFn before;
    AfterFn after;
};

// ek run ke dauraan ka state (thread-safe: pipeline khud kuch store nahi karta)
struct MiddlewareRun {
    std::vector<std::size_t> entered;
};

class MiddlewarePipeline {
public:
    MiddlewarePipeline& add(const std::string& name, MiddlewareFn before, AfterFn after = nullptr);
    MiddlewarePipeline& addAfter(const std::string& name, AfterFn after);
    MiddlewarePipeline& add(const std::string& name, OnionMiddleware onion);

    bool has(const std::string& name) const;
    std::size_t size() const;
    bool empty() const;
    const std::vector<MiddlewareStage>& stages() const;
    void clear();

    // before hooks order me. false = short-circuit (baaki before/after nahi chalenge)
    bool run(const Request& request, Response& response, MiddlewareRun& state) const;
    // jo before pass hue unke after hooks, registration order me
    void runAfter(const Request& request, Response& response, MiddlewareRun& state) const;

    // poora cycle: before -> handler -> after. false = short-circuit hua
    bool runAll(const Request& request, Response& response, const std::function<void()>& handler) const;

    // onion style chain (first layer sabse bahar)
    static void runOnion(const std::vector<OnionMiddleware>& layers, const Request& request,
                         Response& response, const std::function<void()>& handler);

private:
    std::vector<MiddlewareStage> stages_;
};

// ============================================================
//  MiddlewareDef — ek middleware jiske dono phase hain
//  (Router::use(MiddlewareDef) before -> handler -> after chalata hai)
// ============================================================
struct MiddlewareDef {
    std::string name;
    MiddlewareFn before;
    AfterFn after;
};

// ============================================================
//  ETag / cache helpers
// ============================================================

// 64-bit FNV-1a — deterministic, chhota, bina dependency
std::uint64_t fnv1a64(const std::string& data);
std::string fnv1a64Hex(const std::string& data);
std::string makeEtag(const std::string& body);              // "\"<hex>\"" (quoted)
bool etagMatches(const std::string& ifNoneMatch, const std::string& etag);

// RFC 7231 IMF-fixdate: "Wed, 21 Oct 2015 07:28:00 GMT"
std::string httpDate(std::int64_t epochSeconds);
bool parseHttpDate(const std::string& text, std::int64_t& out);

struct CacheOptions {
    bool etag = true;
    bool lastModified = false;
    std::int64_t lastModifiedEpoch = 0;
    std::string cacheControl = "public, max-age=60";
    bool onlySafeMethods = true;   // sirf GET/HEAD par cache headers
    bool conditional = true;       // If-None-Match / If-Modified-Since -> 304
};

// response cache middleware: ETag + Last-Modified + 304 (handler ke BAAD chalta hai)
MiddlewareDef responseCache(const CacheOptions& options = CacheOptions());

// ============================================================
//  Content negotiation
// ============================================================
struct AcceptType {
    std::string type;       // "application/json" / "text/*" / "*/*"
    double q = 1.0;
};

class ContentNegotiator {
public:
    static std::vector<AcceptType> parse(const std::string& acceptHeader);
    static double qualityFor(const std::string& acceptHeader, const std::string& mime);
    // available me se best match; "" = koi acceptable nahi (406)
    static std::string best(const std::string& acceptHeader, const std::vector<std::string>& available);
};

struct NegotiationOptions {
    std::vector<std::string> offers = {"application/json", "application/xml", "text/html"};
    std::string queryParam = "format";     // ?format=json / ?format=xml / ?format=html
    bool addVary = true;
    bool rejectWith406 = true;             // kuch match na ho to 406
};

// Accept padhta hai (before: 406 short-circuit) aur handler ke baad Content-Type set karta hai
MiddlewareDef contentNegotiation(const NegotiationOptions& options = NegotiationOptions());

// ============================================================
//  Compression
// ============================================================
struct CompressionOptions {
    std::size_t minSize = 256;              // isse chhota body compress nahi
    bool onlySafeMethods = true;
    std::vector<std::string> types = {"application/json", "text/html", "text/plain",
                                      "text/css", "application/xml", "text/event-stream"};
    int level = 6;
};

// Accept-Encoding: gzip ho to body gzip karke Content-Encoding + Vary lagata hai
// (handler ke BAAD chalta hai)
MiddlewareDef gzipCompression(const CompressionOptions& options = CompressionOptions());

} // namespace Http
} // namespace nova
