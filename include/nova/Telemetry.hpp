#pragma once

// ============================================================
//  <nova/Telemetry.hpp> — counters, gauges, histograms + Prometheus export
//
//      #include <nova/Telemetry.hpp>
//
//      auto& req = nova::Telemetry::counter("http_requests_total", {{"method", "GET"}});
//      req.inc();
//
//      auto& mem = nova::Telemetry::gauge("memory_bytes");
//      mem.set(1024);
//
//      auto& lat = nova::Telemetry::histogram("request_seconds");
//      lat.observe(0.012);
//
//      std::cout << nova::Telemetry::render();       // Prometheus text format
//      nova::Json snap = nova::Telemetry::snapshot();  // JSON snapshot
//
//  Sab thread-safe hai. Global registry: nova::Telemetry::Registry::global().
// ============================================================

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Telemetry {

using Labels = std::map<std::string, std::string>;

enum class MetricType { Counter, Gauge, Histogram };
const char* metricTypeName(MetricType type);     // "counter" / "gauge" / "histogram"

// ------------------------------------------------------------
//  Counter — sirf badhta hai
// ------------------------------------------------------------

class Counter {
private:
    std::string name_;
    std::string help_;
    Labels labels_;
    mutable std::mutex mutex_;
    double value_ = 0.0;

public:
    explicit Counter(std::string name, std::string help = "", Labels labels = {});

    void inc(double delta = 1.0);          // negative delta ignore hota hai
    void reset();
    double value() const;

    const std::string& name() const { return name_; }
    const std::string& help() const { return help_; }
    const Labels& labels() const { return labels_; }
    MetricType type() const { return MetricType::Counter; }
};

// ------------------------------------------------------------
//  Gauge — upar-neeche dono
// ------------------------------------------------------------

class Gauge {
private:
    std::string name_;
    std::string help_;
    Labels labels_;
    mutable std::mutex mutex_;
    double value_ = 0.0;

public:
    explicit Gauge(std::string name, std::string help = "", Labels labels = {});

    void set(double value);
    void inc(double delta = 1.0);
    void dec(double delta = 1.0);
    void reset();
    double value() const;

    const std::string& name() const { return name_; }
    const std::string& help() const { return help_; }
    const Labels& labels() const { return labels_; }
    MetricType type() const { return MetricType::Gauge; }
};

// ------------------------------------------------------------
//  Histogram — fixed buckets (cumulative counts)
// ------------------------------------------------------------

class Histogram {
private:
    std::string name_;
    std::string help_;
    Labels labels_;
    mutable std::mutex mutex_;
    std::vector<double> bounds_;            // upper bounds, sorted
    std::vector<std::uint64_t> counts_;     // per bucket (non-cumulative), size = bounds+1
    std::uint64_t count_ = 0;
    double sum_ = 0.0;

public:
    explicit Histogram(std::vector<double> bounds = defaultBounds(), std::string name = "",
                       std::string help = "", Labels labels = {});

    void observe(double value);
    void reset();

    std::uint64_t count() const;
    double sum() const;
    double mean() const;
    std::vector<double> bounds() const;
    // cumulative counts: buckets()[i] = kitne observations <= bounds()[i], last = +Inf
    std::vector<std::uint64_t> buckets() const;
    // approximate quantile (0..1) — bucket ki upper bound deta hai
    double quantile(double q) const;

    const std::string& name() const { return name_; }
    const std::string& help() const { return help_; }
    const Labels& labels() const { return labels_; }
    MetricType type() const { return MetricType::Histogram; }

    // Latency ke liye default buckets (seconds).
    static std::vector<double> defaultBounds();
    // start, start+step, ... (count values)
    static std::vector<double> linearBounds(double start, double step, int count);
};

// RAII: scope ke aakhir me histogram me elapsed seconds observe karta hai.
class ScopedTimer {
private:
    Histogram* histogram_;
    std::chrono::steady_clock::time_point started_;

public:
    explicit ScopedTimer(Histogram& histogram);
    ~ScopedTimer();
    ScopedTimer(const ScopedTimer&) = delete;
    ScopedTimer& operator=(const ScopedTimer&) = delete;
};

// ------------------------------------------------------------
//  Registry — named metrics ka collection
// ------------------------------------------------------------

class Registry {
private:
    mutable std::mutex mutex_;
    std::map<std::string, std::shared_ptr<Counter>> counters_;
    std::map<std::string, std::shared_ptr<Gauge>> gauges_;
    std::map<std::string, std::shared_ptr<Histogram>> histograms_;
    std::string prefix_;

    static std::string keyFor(const std::string& name, const Labels& labels);

public:
    Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;

    // Wahi naam + labels dobara maango to wahi object wapas milta hai.
    Counter& counter(const std::string& name, const Labels& labels = Labels(),
                     const std::string& help = "");
    Gauge& gauge(const std::string& name, const Labels& labels = Labels(),
                 const std::string& help = "");
    Histogram& histogram(const std::string& name, const Labels& labels = Labels(),
                         const std::string& help = "",
                         const std::vector<double>& bounds = Histogram::defaultBounds());

    bool has(const std::string& name) const;
    std::size_t metricCount() const;
    std::vector<std::string> names() const;

    void setPrefix(const std::string& prefix);       // "nova_" jaise prefix
    std::string prefix() const;
    void clear();

    // Prometheus text exposition format (0.0.4).
    std::string render() const;
    std::string renderPrometheus() const { return render(); }

    // {"counters":[...],"gauges":[...],"histograms":[...]}
    Json snapshot() const;
    std::string snapshotText(int indent = 2) const;

    static Registry& global();
};

// ---- global registry ke shortcuts ----

Counter& counter(const std::string& name, const Labels& labels = Labels(),
                 const std::string& help = "");
Gauge& gauge(const std::string& name, const Labels& labels = Labels(),
             const std::string& help = "");
Histogram& histogram(const std::string& name, const Labels& labels = Labels(),
                     const std::string& help = "",
                     const std::vector<double>& bounds = Histogram::defaultBounds());

std::string render();                            // global ka Prometheus text
Json snapshot();                                 // global ka JSON snapshot
void reset();                                    // global registry saaf

// Prometheus ke liye naam/label escape helpers
std::string sanitizeMetricName(const std::string& name);
std::string escapeLabelValue(const std::string& value);

} // namespace Telemetry
} // namespace nova
