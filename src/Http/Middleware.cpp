// ============================================================
//  nova::Http::Middleware — implementation
// ============================================================

#include <nova/Http/Middleware.hpp>

#include <nova/Format/Gzip.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <memory>
#include <utility>

namespace nova {
namespace Http {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trimCopy(const std::string& text)
{
    std::size_t a = 0;
    std::size_t b = text.size();
    while (a < b && (text[a] == ' ' || text[a] == '\t' || text[a] == '\r' || text[a] == '\n')) ++a;
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\t' || text[b - 1] == '\r'
                     || text[b - 1] == '\n')) --b;
    return text.substr(a, b - a);
}

// "text/html; charset=utf-8" -> "text/html"
std::string mimeOnly(const std::string& value)
{
    const std::size_t semi = value.find(';');
    return lowerCopy(trimCopy(semi == std::string::npos ? value : value.substr(0, semi)));
}

bool isSafeMethod(const Request& request)
{
    return request.method() == "GET" || request.method() == "HEAD";
}

bool inList(const std::vector<std::string>& list, const std::string& value)
{
    return std::find(list.begin(), list.end(), value) != list.end();
}

// "gzip, deflate;q=0.5" me gzip ka q
double encodingQuality(const std::string& acceptEncoding, const std::string& coding)
{
    double best = -1.0;
    std::size_t start = 0;
    while (start <= acceptEncoding.size()) {
        std::size_t comma = acceptEncoding.find(',', start);
        const std::string item = trimCopy(acceptEncoding.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start));
        if (!item.empty()) {
            const std::size_t semi = item.find(';');
            const std::string name = lowerCopy(trimCopy(semi == std::string::npos ? item : item.substr(0, semi)));
            double q = 1.0;
            if (semi != std::string::npos) {
                const std::string params = lowerCopy(item.substr(semi + 1));
                const std::size_t qpos = params.find("q=");
                if (qpos != std::string::npos) {
                    try {
                        q = std::stod(params.substr(qpos + 2));
                    } catch (...) {
                        q = 1.0;
                    }
                }
            }
            if (name == coding) best = std::max(best, q);
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return best;
}

} // namespace

// ============================================================
//  MiddlewarePipeline
// ============================================================

MiddlewarePipeline& MiddlewarePipeline::add(const std::string& name, MiddlewareFn before, AfterFn after)
{
    MiddlewareStage stage;
    stage.name = name;
    stage.before = std::move(before);
    stage.after = std::move(after);
    stages_.push_back(std::move(stage));
    return *this;
}

MiddlewarePipeline& MiddlewarePipeline::addAfter(const std::string& name, AfterFn after)
{
    return add(name, nullptr, std::move(after));
}

MiddlewarePipeline& MiddlewarePipeline::add(const std::string& name, OnionMiddleware onion)
{
    // onion ko before/after me todo: before me "next" ek flag set karta hai.
    // Flag PER-REQUEST hona chahiye (aur thread-safe) — pehle ek hi shared_ptr sab
    // requests me bant raha tha, isliye ek baar next() call hone ke baad aage ke
    // short-circuit requests bhi nikal jate the (aur worker threads me data race).
    MiddlewareFn before = [onion](const Request& request, Response& response) {
        auto proceeded = std::make_shared<bool>(false);   // har call ka apna flag
        NextFn next = [proceeded]() { *proceeded = true; };
        onion(request, response, next);
        return *proceeded;
    };
    return add(name, std::move(before), nullptr);
}

bool MiddlewarePipeline::has(const std::string& name) const
{
    for (const auto& stage : stages_) {
        if (stage.name == name) return true;
    }
    return false;
}

std::size_t MiddlewarePipeline::size() const
{
    return stages_.size();
}

bool MiddlewarePipeline::empty() const
{
    return stages_.empty();
}

const std::vector<MiddlewareStage>& MiddlewarePipeline::stages() const
{
    return stages_;
}

void MiddlewarePipeline::clear()
{
    stages_.clear();
}

bool MiddlewarePipeline::run(const Request& request, Response& response, MiddlewareRun& state) const
{
    state.entered.clear();
    for (std::size_t i = 0; i < stages_.size(); ++i) {
        const MiddlewareStage& stage = stages_[i];
        if (stage.before && !stage.before(request, response)) {
            state.entered.push_back(i);   // iske after hook bhi chalenge (cleanup)
            return false;
        }
        state.entered.push_back(i);
    }
    return true;
}

void MiddlewarePipeline::runAfter(const Request& request, Response& response, MiddlewareRun& state) const
{
    for (const std::size_t index : state.entered) {
        if (index >= stages_.size()) continue;
        const MiddlewareStage& stage = stages_[index];
        if (stage.after) stage.after(request, response);
    }
    state.entered.clear();
}

bool MiddlewarePipeline::runAll(const Request& request, Response& response,
                                const std::function<void()>& handler) const
{
    MiddlewareRun state;
    const bool proceed = run(request, response, state);
    if (proceed && handler) handler();
    runAfter(request, response, state);
    return proceed;
}

void MiddlewarePipeline::runOnion(const std::vector<OnionMiddleware>& layers, const Request& request,
                                  Response& response, const std::function<void()>& handler)
{
    std::function<void(std::size_t)> step = [&](std::size_t index) {
        if (index >= layers.size()) {
            if (handler) handler();
            return;
        }
        if (!layers[index]) {
            step(index + 1);
            return;
        }
        bool moved = false;
        layers[index](request, response, [&]() {
            if (moved) return;      // next() do baar call ho to bhi ek hi baar chale
            moved = true;
            step(index + 1);
        });
    };
    step(0);
}

// ============================================================
//  ETag / dates
// ============================================================

std::uint64_t fnv1a64(const std::string& data)
{
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : data) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string fnv1a64Hex(const std::string& data)
{
    static const char* digits = "0123456789abcdef";
    const std::uint64_t hash = fnv1a64(data);
    std::string out;
    out.reserve(16);
    for (int i = 15; i >= 0; --i) out += digits[(hash >> (i * 4)) & 0xFu];
    return out;
}

std::string makeEtag(const std::string& body)
{
    return "\"" + fnv1a64Hex(body) + "\"";
}

bool etagMatches(const std::string& ifNoneMatch, const std::string& etag)
{
    const std::string wanted = trimCopy(ifNoneMatch);
    if (wanted.empty() || etag.empty()) return false;
    if (wanted == "*") return true;
    std::size_t start = 0;
    while (start <= wanted.size()) {
        std::size_t comma = wanted.find(',', start);
        std::string item = trimCopy(wanted.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start));
        // weak etag: W/"abc" bhi match mana jayega (RFC 7232 weak comparison)
        if (item.size() > 2 && item[0] == 'W' && item[1] == '/') item = item.substr(2);
        if (item == etag) return true;
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return false;
}

std::string httpDate(std::int64_t epochSeconds)
{
    static const char* days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const std::time_t t = static_cast<std::time_t>(epochSeconds);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%s, %02d %s %04d %02d:%02d:%02d GMT",
                  days[tm.tm_wday % 7], tm.tm_mday, months[tm.tm_mon % 12], tm.tm_year + 1900,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buffer);
}

bool parseHttpDate(const std::string& text, std::int64_t& out)
{
    static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    // "Wed, 21 Oct 2015 07:28:00 GMT"
    const std::size_t comma = text.find(',');
    if (comma == std::string::npos) return false;
    std::string rest = trimCopy(text.substr(comma + 1));
    int day = 0;
    char mon[4] = {0, 0, 0, 0};
    int year = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    if (std::sscanf(rest.c_str(), "%d %3s %d %d:%d:%d", &day, mon, &year, &hour, &minute, &second) != 6) {
        return false;
    }
    int month = -1;
    for (int i = 0; i < 12; ++i) {
        if (lowerCopy(mon) == lowerCopy(months[i])) {
            month = i;
            break;
        }
    }
    if (month < 0) return false;
    std::tm tm{};
    tm.tm_mday = day;
    tm.tm_mon = month;
    tm.tm_year = year - 1900;
    tm.tm_hour = hour;
    tm.tm_min = minute;
    tm.tm_sec = second;
#if defined(_WIN32)
    const std::time_t t = _mkgmtime(&tm);
#else
    const std::time_t t = timegm(&tm);
#endif
    if (t == static_cast<std::time_t>(-1)) return false;
    out = static_cast<std::int64_t>(t);
    return true;
}

// ============================================================
//  responseCache — ETag + Last-Modified + 304
// ============================================================

MiddlewareDef responseCache(const CacheOptions& options)
{
    MiddlewareDef def;
    def.name = "responseCache";
    def.after = [options](const Request& request, Response& response) {
        if (options.onlySafeMethods && !isSafeMethod(request)) return;
        if (!response.isSuccessful() || response.status() == 204) return;
        if (response.isChunked()) return;          // streaming par ETag nahi

        std::string etag = response.etag();
        if (options.etag) {
            if (etag.empty()) etag = makeEtag(response.body());
            response.setEtag(etag);
        }
        if (options.lastModified && options.lastModifiedEpoch > 0) {
            response.setHeader("Last-Modified", httpDate(options.lastModifiedEpoch));
        }
        if (!options.cacheControl.empty()) response.setCacheControl(options.cacheControl);

        if (!options.conditional) return;

        bool fresh = false;
        const std::string ifNoneMatch = request.header("If-None-Match");
        if (!ifNoneMatch.empty() && !etag.empty() && etagMatches(ifNoneMatch, etag)) {
            fresh = true;
        } else if (options.lastModified && options.lastModifiedEpoch > 0) {
            const std::string ifModifiedSince = request.header("If-Modified-Since");
            std::int64_t since = 0;
            if (!ifModifiedSince.empty() && parseHttpDate(ifModifiedSince, since)
                && options.lastModifiedEpoch <= since) {
                fresh = true;
            }
        }
        if (fresh) {
            const std::string keepEtag = etag;
            const std::string keepModified = response.header("Last-Modified");
            const std::string keepCache = response.cacheControl();
            response.clearBody();
            response.setStatus(Status::NotModified);
            response.removeHeader("Content-Length");
            response.removeHeader("Content-Type");
            if (!keepEtag.empty()) response.setEtag(keepEtag);
            if (!keepModified.empty()) response.setHeader("Last-Modified", keepModified);
            if (!keepCache.empty()) response.setCacheControl(keepCache);
        }
    };
    return def;
}

// ============================================================
//  Content negotiation
// ============================================================

std::vector<AcceptType> ContentNegotiator::parse(const std::string& acceptHeader)
{
    std::vector<AcceptType> out;
    std::size_t start = 0;
    int order = 0;
    std::vector<std::pair<int, AcceptType>> ranked;
    while (start <= acceptHeader.size()) {
        std::size_t comma = acceptHeader.find(',', start);
        const std::string item = trimCopy(acceptHeader.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start));
        if (!item.empty()) {
            AcceptType entry;
            const std::size_t semi = item.find(';');
            entry.type = lowerCopy(trimCopy(semi == std::string::npos ? item : item.substr(0, semi)));
            entry.q = 1.0;
            if (semi != std::string::npos) {
                const std::string params = lowerCopy(item.substr(semi + 1));
                const std::size_t qpos = params.find("q=");
                if (qpos != std::string::npos) {
                    try {
                        entry.q = std::stod(params.substr(qpos + 2));
                    } catch (...) {
                        entry.q = 1.0;
                    }
                }
            }
            if (entry.q < 0.0) entry.q = 0.0;
            if (entry.q > 1.0) entry.q = 1.0;
            if (!entry.type.empty()) ranked.emplace_back(order++, entry);
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    // q descending, barabar par original order (stable)
    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const std::pair<int, AcceptType>& a, const std::pair<int, AcceptType>& b) {
                         if (a.second.q != b.second.q) return a.second.q > b.second.q;
                         return a.first < b.first;
                     });
    out.reserve(ranked.size());
    for (const auto& item : ranked) out.push_back(item.second);
    return out;
}

double ContentNegotiator::qualityFor(const std::string& acceptHeader, const std::string& mime)
{
    const std::string wanted = mimeOnly(mime);
    const std::string major = wanted.substr(0, wanted.find('/'));
    const std::vector<AcceptType> list = parse(acceptHeader);
    // RFC 7231: sabse SPECIFIC match ka q decide karta hai, max q nahi.
    // Isliye "text/html;q=0, */*;q=0.8" me text/html ka q = 0 (acceptable nahi).
    // specificity: exact = 3, type/* = 2, */* = 1
    double bestQ = 0.0;
    int bestSpec = 0;
    for (const auto& item : list) {
        int spec = 0;
        if (item.type == wanted) spec = 3;
        else if (item.type == "*/*") spec = 1;
        else if (item.type.size() > 2 && item.type.compare(item.type.size() - 2, 2, "/*") == 0
                 && item.type.substr(0, item.type.size() - 2) == major) spec = 2;
        if (spec == 0) continue;
        if (spec > bestSpec) {
            bestSpec = spec;
            bestQ = item.q;              // zyada specific ne pehle wala override kiya
        } else if (spec == bestSpec) {
            bestQ = std::max(bestQ, item.q);   // same specificity -> best q
        }
    }
    return bestQ;
}

std::string ContentNegotiator::best(const std::string& acceptHeader, const std::vector<std::string>& available)
{
    if (available.empty()) return "";
    if (trimCopy(acceptHeader).empty()) return available.front();   // header nahi = pehla option
    std::string winner;
    double winnerQ = 0.0;
    double winnerSpecificity = -1.0;
    for (const auto& candidate : available) {
        const double q = qualityFor(acceptHeader, candidate);
        if (q <= 0.0) continue;
        // specificity: exact > type/* > */*
        double specificity = 0.0;
        for (const auto& item : parse(acceptHeader)) {
            const std::string wanted = mimeOnly(candidate);
            if (item.type == wanted) specificity = std::max(specificity, 2.0);
            else if (item.type.size() > 2 && item.type.compare(item.type.size() - 2, 2, "/*") == 0
                     && wanted.rfind(item.type.substr(0, item.type.size() - 2), 0) == 0) {
                specificity = std::max(specificity, 1.0);
            }
        }
        if (q > winnerQ || (q == winnerQ && specificity > winnerSpecificity)) {
            winnerQ = q;
            winnerSpecificity = specificity;
            winner = candidate;
        }
    }
    return winner;
}

MiddlewareDef contentNegotiation(const NegotiationOptions& options)
{
    MiddlewareDef def;
    def.name = "contentNegotiation";

    // ---- before: Accept padho, kuch match na ho to 406 se rok do ----
    def.before = [options](const Request& request, Response& response) {
        if (options.addVary) response.setHeader("Vary", "Accept");

        // ?format=json shortcut
        if (!options.queryParam.empty()) {
            const std::string wanted = lowerCopy(trimCopy(request.queryParam(options.queryParam)));
            if (!wanted.empty()) {
                for (const auto& offer : options.offers) {
                    const std::size_t slash = offer.find('/');
                    const std::string sub = (slash == std::string::npos) ? offer : offer.substr(slash + 1);
                    const std::string major = (slash == std::string::npos) ? offer : offer.substr(0, slash);
                    if (wanted == sub || wanted == offer || wanted == major) {
                        response.setHeader("X-Negotiated-Type", offer);
                        return true;
                    }
                }
                if (options.rejectWith406) {
                    response = Response::error(Status::NotAcceptable, "Not Acceptable");
                    return false;
                }
            }
        }

        const std::string accept = request.header("Accept");
        if (trimCopy(accept).empty()) return true;      // client ne kuch nahi maanga
        const std::string picked = ContentNegotiator::best(accept, options.offers);
        if (picked.empty()) {
            if (options.rejectWith406) {
                response = Response::error(Status::NotAcceptable, "Not Acceptable");
                return false;
            }
            return true;
        }
        response.setHeader("X-Negotiated-Type", picked);
        return true;
    };

    // ---- after: negotiated type ko Content-Type par lagao ----
    def.after = [options](const Request&, Response& response) {
        const std::string picked = response.header("X-Negotiated-Type");
        if (picked.empty() || !response.isSuccessful()) return;
        const std::string current = mimeOnly(response.contentType());
        // response ka apna Content-Type agar offer list me hi hai to negotiated se badlo
        if (current.empty() || inList(options.offers, current)) {
            response.setContentType(picked + (picked == "text/html" ? "; charset=utf-8" : ""));
        }
    };
    return def;
}

// ============================================================
//  gzip compression
// ============================================================

MiddlewareDef gzipCompression(const CompressionOptions& options)
{
    MiddlewareDef def;
    def.name = "gzipCompression";
    def.after = [options](const Request& request, Response& response) {
        if (options.onlySafeMethods && !isSafeMethod(request)) return;
        if (!response.isSuccessful() || response.status() == Status::NotModified) return;
        if (response.isChunked()) return;
        if (response.hasHeader("Content-Encoding")) return;
        if (response.body().size() < options.minSize) return;

        const std::string type = mimeOnly(response.contentType());
        if (type.empty() || !inList(options.types, type)) return;

        const double q = encodingQuality(lowerCopy(request.header("Accept-Encoding")), "gzip");
        if (q <= 0.0) {
            // Accept-Encoding me gzip nahi (ya q=0) -> Vary to banta hai
            const std::string vary = response.header("Vary");
            if (vary.find("Accept-Encoding") == std::string::npos) {
                response.setHeader("Vary", vary.empty() ? "Accept-Encoding" : vary + ", Accept-Encoding");
            }
            return;
        }

        std::string packed;
        try {
            packed = Gzip::compress(response.body());
        } catch (...) {
            return;    // compress fail -> plain body hi bhejo
        }
        if (packed.size() >= response.body().size()) return;   // fayda nahi

        response.setBody(packed);
        response.setHeader("Content-Encoding", "gzip");
        response.removeHeader("Content-Length");
        response.setHeader("Content-Length", std::to_string(response.bodySize()));
        const std::string vary = response.header("Vary");
        if (vary.find("Accept-Encoding") == std::string::npos) {
            response.setHeader("Vary", vary.empty() ? "Accept-Encoding" : vary + ", Accept-Encoding");
        }
        // ETag ab body ke hisaab se badal gaya — purana hata do
        if (response.hasHeader("ETag")) response.removeHeader("ETag");
    };
    return def;
}

} // namespace Http
} // namespace nova
