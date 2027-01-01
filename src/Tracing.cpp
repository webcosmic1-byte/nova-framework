#include <nova/Tracing.hpp>

#include <nova/Log.hpp>

#include <exception>
#include <random>
#include <sstream>

namespace nova {
namespace Tracing {

namespace {

std::string hexOf(std::uint64_t value, std::size_t nibbles)
{
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(nibbles);
    for (std::size_t i = 0; i < nibbles; ++i) {
        const std::size_t shift = (nibbles - 1 - i) * 4;
        out.push_back(digits[(value >> shift) & 0xF]);
    }
    return out;
}

std::mt19937_64& engine()
{
    static thread_local std::mt19937_64 rng([] {
        std::random_device device;
        std::uint64_t seed = (static_cast<std::uint64_t>(device()) << 32) ^ static_cast<std::uint64_t>(device());
        seed ^= static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        return seed;
    }());
    return rng;
}

std::shared_ptr<Span>& currentSlot()
{
    static thread_local std::shared_ptr<Span> slot;
    return slot;
}

std::uint64_t epochMs(std::chrono::system_clock::time_point tp)
{
    const std::chrono::duration<double, std::milli> d = tp.time_since_epoch();
    const double ms = d.count();
    return ms <= 0.0 ? 0 : static_cast<std::uint64_t>(ms);
}

} // namespace

// ------------------------------------------------------------
//  Ids
// ------------------------------------------------------------

std::string randomHex(std::size_t bytes)
{
    std::string out;
    out.reserve(bytes * 2);
    std::mt19937_64& rng = engine();
    while (out.size() < bytes * 2) {
        out += hexOf(rng(), 16);
    }
    out.resize(bytes * 2);
    return out;
}

std::string newTraceId()
{
    return randomHex(16);        // 32 hex chars
}

std::string newSpanId()
{
    return randomHex(8);         // 16 hex chars
}

std::string newRequestId()
{
    return "req-" + randomHex(8);
}

// ------------------------------------------------------------
//  Span
// ------------------------------------------------------------

Span::Span(std::string name, std::string traceId, std::string spanId, std::string parentId)
    : name_(std::move(name)),
      traceId_(std::move(traceId)),
      spanId_(std::move(spanId)),
      parentId_(std::move(parentId)),
      startWall_(std::chrono::system_clock::now()),
      startMono_(std::chrono::steady_clock::now()),
      endMono_(startMono_)
{
}

Span& Span::setAttribute(const std::string& key, const std::string& value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    attributes_[key] = value;
    return *this;
}

Span& Span::setAttribute(const std::string& key, const char* value)
{
    return setAttribute(key, std::string(value == nullptr ? "" : value));
}

Span& Span::setAttribute(const std::string& key, long long value)
{
    return setAttribute(key, std::to_string(value));
}

Span& Span::setAttribute(const std::string& key, int value)
{
    return setAttribute(key, std::to_string(value));
}

Span& Span::setAttribute(const std::string& key, double value)
{
    std::ostringstream out;
    out << value;
    return setAttribute(key, out.str());
}

Span& Span::setAttribute(const std::string& key, bool value)
{
    return setAttribute(key, std::string(value ? "true" : "false"));
}

std::string Span::attribute(const std::string& key, const std::string& fallback) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = attributes_.find(key);
    return it == attributes_.end() ? fallback : it->second;
}

std::size_t Span::attributeCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return attributes_.size();
}

std::map<std::string, std::string> Span::attributes() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return attributes_;
}

Span& Span::addEvent(const std::string& name)
{
    std::lock_guard<std::mutex> lock(mutex_);
    events_.push_back(name);
    return *this;
}

std::vector<std::string> Span::events() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return events_;
}

std::size_t Span::eventCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return events_.size();
}

void Span::setStatus(bool ok, const std::string& message)
{
    std::lock_guard<std::mutex> lock(mutex_);
    ok_ = ok;
    statusMessage_ = message;
}

bool Span::ok() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return ok_;
}

std::string Span::statusMessage() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return statusMessage_;
}

void Span::end()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (ended_) {
        return;
    }
    ended_ = true;
    endMono_ = std::chrono::steady_clock::now();
}

bool Span::ended() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return ended_;
}

double Span::durationMs() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const std::chrono::steady_clock::time_point endPoint =
        ended_ ? endMono_ : std::chrono::steady_clock::now();
    const std::chrono::duration<double, std::milli> d = endPoint - startMono_;
    return d.count();
}

double Span::durationSeconds() const
{
    return durationMs() / 1000.0;
}

std::uint64_t Span::startEpochMs() const
{
    return epochMs(startWall_);
}

std::uint64_t Span::endEpochMs() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const std::chrono::steady_clock::time_point endPoint =
        ended_ ? endMono_ : std::chrono::steady_clock::now();
    const std::chrono::steady_clock::duration offset = endPoint - startMono_;
    const std::chrono::system_clock::duration wallOffset =
        std::chrono::duration_cast<std::chrono::system_clock::duration>(offset);
    return epochMs(startWall_ + wallOffset);
}

Json Span::toJson() const
{
    Json item = Json::object();
    item["name"] = name_;
    item["traceId"] = traceId_;
    item["spanId"] = spanId_;
    item["parentId"] = parentId_;
    item["startMs"] = static_cast<unsigned long long>(startEpochMs());
    item["endMs"] = static_cast<unsigned long long>(endEpochMs());
    item["durationMs"] = durationMs();
    item["ok"] = ok();

    Json attributeJson = Json::object();
    const std::map<std::string, std::string> attrs = attributes();
    for (const auto& kv : attrs) {
        attributeJson[kv.first] = kv.second;
    }
    item["attributes"] = attributeJson;

    Json eventJson = Json::array();
    const std::vector<std::string> evs = events();
    for (const auto& e : evs) {
        eventJson.pushBack(e);
    }
    item["events"] = eventJson;

    const std::string message = statusMessage();
    if (!message.empty()) {
        item["statusMessage"] = message;
    }
    return item;
}

std::string Span::toJsonString(int indent) const
{
    return toJson().dump(indent);
}

// ------------------------------------------------------------
//  Current span
// ------------------------------------------------------------

std::shared_ptr<Span> currentSpan()
{
    return currentSlot();
}

void setCurrentSpan(const std::shared_ptr<Span>& span)
{
    currentSlot() = span;
}

void clearCurrentSpan()
{
    currentSlot().reset();
}

// ------------------------------------------------------------
//  Tracer
// ------------------------------------------------------------

Tracer::Tracer(std::size_t maxFinished)
{
    maxFinished_ = maxFinished == 0 ? 1024 : maxFinished;
}

std::shared_ptr<Span> Tracer::startSpan(const std::string& name, const std::shared_ptr<Span>& parent)
{
    const std::string traceId = parent ? parent->traceId() : newTraceId();
    const std::string spanId = newSpanId();
    const std::string parentId = parent ? parent->spanId() : std::string();
    std::shared_ptr<Span> span = std::make_shared<Span>(name, traceId, spanId, parentId);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        startCount_ += 1;
    }
    return span;
}

std::shared_ptr<Span> Tracer::startChild(const std::string& name)
{
    return startSpan(name, currentSpan());
}

void Tracer::record(const std::shared_ptr<Span>& span)
{
    if (!span) {
        return;
    }
    span->end();

    bool hook = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!enabled_) {
            return;
        }
        finished_.push_back(span);
        if (finished_.size() > maxFinished_) {
            finished_.erase(finished_.begin(), finished_.begin() + static_cast<std::ptrdiff_t>(finished_.size() - maxFinished_));
        }
        hook = logHook_;
    }

    if (hook) {
        std::ostringstream out;
        out << "span " << span->name() << " trace=" << span->traceId() << " span=" << span->spanId();
        if (!span->parentId().empty()) {
            out << " parent=" << span->parentId();
        }
        out << " duration=" << span->durationMs() << "ms";
        if (!span->ok()) {
            out << " status=error " << span->statusMessage();
        }
        Logger::defaultLogger().log(LogLevel::Debug, out.str(), __FILE__, __LINE__);
    }
}

std::vector<std::shared_ptr<Span>> Tracer::finished() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return finished_;
}

std::size_t Tracer::finishedCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return finished_.size();
}

std::size_t Tracer::startCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return startCount_;
}

void Tracer::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    finished_.clear();
    startCount_ = 0;
}

void Tracer::setMaxFinished(std::size_t count)
{
    std::lock_guard<std::mutex> lock(mutex_);
    maxFinished_ = count == 0 ? 1024 : count;
    if (finished_.size() > maxFinished_) {
        finished_.erase(finished_.begin(), finished_.begin() + static_cast<std::ptrdiff_t>(finished_.size() - maxFinished_));
    }
}

std::size_t Tracer::maxFinished() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return maxFinished_;
}

void Tracer::setEnabled(bool on)
{
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = on;
}

bool Tracer::enabled() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return enabled_;
}

void Tracer::setLogHook(bool on)
{
    std::lock_guard<std::mutex> lock(mutex_);
    logHook_ = on;
}

bool Tracer::logHook() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return logHook_;
}

Json Tracer::exportJson() const
{
    Json root = Json::array();
    const std::vector<std::shared_ptr<Span>> spans = finished();
    for (const auto& span : spans) {
        if (span) {
            root.pushBack(span->toJson());
        }
    }
    return root;
}

std::string Tracer::exportJsonString(int indent) const
{
    return exportJson().dump(indent);
}

Tracer& Tracer::global()
{
    static Tracer tracer;
    return tracer;
}

// ------------------------------------------------------------
//  SpanScope
// ------------------------------------------------------------

SpanScope::SpanScope(const std::string& name, Tracer* tracer)
    : tracer_(tracer == nullptr ? &Tracer::global() : tracer)
{
    previous_ = currentSpan();
    span_ = tracer_->startSpan(name, previous_);
    setCurrentSpan(span_);
}

SpanScope::~SpanScope()
{
    if (!span_) {
        return;
    }
    if (!ended_) {
        if (std::uncaught_exceptions() > 0) {
            span_->setStatus(false, "exception");
        }
        end();
    }
    // current span wapas parent par
    if (currentSpan() == span_) {
        if (previous_) {
            setCurrentSpan(previous_);
        } else {
            clearCurrentSpan();
        }
    }
}

const std::string& SpanScope::name() const
{
    return span_->name();
}

void SpanScope::end()
{
    if (!span_ || ended_) {
        return;
    }
    ended_ = true;
    span_->end();
    if (tracer_ != nullptr) {
        tracer_->record(span_);
    }
}

} // namespace Tracing
} // namespace nova
