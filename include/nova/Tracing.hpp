#pragma once

// ============================================================
//  <nova/Tracing.hpp> — request id, spans, current span, JSON export
//
//      #include <nova/Tracing.hpp>
//
//      std::string rid = nova::Tracing::newRequestId();
//
//      auto span = nova::Tracing::Tracer::global().startSpan("GET /users");
//      span->setAttribute("http.method", "GET");
//      ...
//      span->end();
//
//      // ya RAII se:
//      nova::Tracing::trace("db.query", []{
//          // andar ka koi bhi trace() is span ka child ban jaata hai
//      });
//
//      std::cout << nova::Tracing::Tracer::global().exportJsonString(2);
//
//  Har span ka: traceId, spanId, parentId, start/end (epoch ms), duration,
//  attributes, events, status. Finished spans Tracer me collect hote hain.
//  Optional: setLogHook(true) -> finished span nova::Log me debug line bhi likhta hai.
// ============================================================

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Tracing {

// ------------------------------------------------------------
//  Ids
// ------------------------------------------------------------

std::string randomHex(std::size_t bytes);      // 2*bytes lowercase hex chars
std::string newTraceId();                      // 32 hex chars
std::string newSpanId();                       // 16 hex chars
std::string newRequestId();                    // "req-" + 16 hex chars

// ------------------------------------------------------------
//  Span
// ------------------------------------------------------------

class Span {
private:
    std::string name_;
    std::string traceId_;
    std::string spanId_;
    std::string parentId_;
    mutable std::mutex mutex_;
    std::map<std::string, std::string> attributes_;
    std::vector<std::string> events_;
    std::chrono::system_clock::time_point startWall_;
    std::chrono::steady_clock::time_point startMono_;
    std::chrono::steady_clock::time_point endMono_;
    bool ended_ = false;
    bool ok_ = true;
    std::string statusMessage_;

public:
    Span(std::string name, std::string traceId, std::string spanId, std::string parentId);

    // ---- attributes ----
    Span& setAttribute(const std::string& key, const std::string& value);
    Span& setAttribute(const std::string& key, const char* value);
    Span& setAttribute(const std::string& key, long long value);
    Span& setAttribute(const std::string& key, int value);
    Span& setAttribute(const std::string& key, double value);
    Span& setAttribute(const std::string& key, bool value);
    std::string attribute(const std::string& key, const std::string& fallback = "") const;
    std::size_t attributeCount() const;
    std::map<std::string, std::string> attributes() const;

    // ---- events ----
    Span& addEvent(const std::string& name);
    std::vector<std::string> events() const;
    std::size_t eventCount() const;

    // ---- status ----
    void setStatus(bool ok, const std::string& message = "");
    bool ok() const;
    std::string statusMessage() const;

    // ---- time ----
    void end();                          // ek hi baar asar karta hai
    bool ended() const;
    double durationMs() const;           // end se pehle = ab tak ka
    double durationSeconds() const;
    std::uint64_t startEpochMs() const;
    std::uint64_t endEpochMs() const;

    // ---- identity ----
    const std::string& name() const { return name_; }
    const std::string& traceId() const { return traceId_; }
    const std::string& spanId() const { return spanId_; }
    const std::string& parentId() const { return parentId_; }
    bool isRoot() const { return parentId_.empty(); }

    // ---- export ----
    Json toJson() const;
    std::string toJsonString(int indent = -1) const;
};

// ------------------------------------------------------------
//  Current span (thread-local)
// ------------------------------------------------------------

std::shared_ptr<Span> currentSpan();
void setCurrentSpan(const std::shared_ptr<Span>& span);
void clearCurrentSpan();

// ------------------------------------------------------------
//  Tracer — finished spans ka collector
// ------------------------------------------------------------

class Tracer {
private:
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<Span>> finished_;
    std::size_t maxFinished_ = 1024;
    bool enabled_ = true;
    bool logHook_ = false;
    std::size_t startCount_ = 0;

public:
    explicit Tracer(std::size_t maxFinished = 1024);

    // Naya root span (parent optional).
    std::shared_ptr<Span> startSpan(const std::string& name,
                                    const std::shared_ptr<Span>& parent = nullptr);
    // Current span ka child.
    std::shared_ptr<Span> startChild(const std::string& name);

    // Finished span collect karo (maxFinished se zyada ho to purane gir jaate hain).
    void record(const std::shared_ptr<Span>& span);

    std::vector<std::shared_ptr<Span>> finished() const;
    std::size_t finishedCount() const;
    std::size_t startCount() const;
    void clear();

    void setMaxFinished(std::size_t count);
    std::size_t maxFinished() const;

    void setEnabled(bool on);
    bool enabled() const;

    // true -> har finished span nova::Log me debug line likhta hai
    void setLogHook(bool on);
    bool logHook() const;

    // Finished spans ka JSON array
    Json exportJson() const;
    std::string exportJsonString(int indent = -1) const;

    static Tracer& global();
};

// ------------------------------------------------------------
//  SpanScope — RAII span (current span set karta hai, dtor me end + record)
// ------------------------------------------------------------

class SpanScope {
private:
    std::shared_ptr<Span> span_;
    std::shared_ptr<Span> previous_;
    Tracer* tracer_ = nullptr;
    bool ended_ = false;

public:
    explicit SpanScope(const std::string& name, Tracer* tracer = nullptr);
    ~SpanScope();
    SpanScope(const SpanScope&) = delete;
    SpanScope& operator=(const SpanScope&) = delete;

    Span& span() { return *span_; }
    const Span& span() const { return *span_; }
    const std::shared_ptr<Span>& get() const { return span_; }
    const std::string& name() const;
    void end();                      // jaldi khatam karo (dtor dobara nahi karega)
};

// trace("naam", fn) — fn ko span ke andar chalao, span auto-finish.
template <typename Fn>
auto trace(const std::string& name, Fn&& fn) -> decltype(fn())
{
    SpanScope scope(name);
    return fn();
}

} // namespace Tracing
} // namespace nova
