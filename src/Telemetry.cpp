#include <nova/Telemetry.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace nova {
namespace Telemetry {

namespace {

std::string formatNumber(double value)
{
    if (value == value && value != 0.0 && (std::fabs(value) >= 1e15 || std::fabs(value) < 1e-9)) {
        char buffer[64];
        std::snprintf(buffer, sizeof buffer, "%.9g", value);
        return std::string(buffer);
    }
    if (value == std::floor(value) && std::fabs(value) < 1e15) {
        char buffer[64];
        std::snprintf(buffer, sizeof buffer, "%.0f", value);
        return std::string(buffer);
    }
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.9g", value);
    return std::string(buffer);
}

std::string labelsText(const Labels& labels)
{
    if (labels.empty()) {
        return "";
    }
    std::string out = "{";
    bool first = true;
    for (const auto& kv : labels) {
        if (!first) {
            out += ",";
        }
        first = false;
        out += sanitizeMetricName(kv.first);
        out += "=\"";
        out += escapeLabelValue(kv.second);
        out += "\"";
    }
    out += "}";
    return out;
}

} // namespace

const char* metricTypeName(MetricType type)
{
    switch (type) {
        case MetricType::Counter:   return "counter";
        case MetricType::Gauge:     return "gauge";
        case MetricType::Histogram: return "histogram";
    }
    return "untyped";
}

std::string sanitizeMetricName(const std::string& name)
{
    std::string out;
    out.reserve(name.size());
    for (std::size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool digit = (c >= '0' && c <= '9');
        if (letter || c == '_' || c == ':' || (digit && !out.empty())) {
            out.push_back(c);
        } else if (digit && out.empty()) {
            out.push_back('_');
            out.push_back(c);
        } else {
            out.push_back('_');
        }
    }
    if (out.empty()) {
        out = "metric";
    }
    return out;
}

std::string escapeLabelValue(const std::string& value)
{
    std::string out;
    out.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if (c == '\\') {
            out += "\\\\";
        } else if (c == '"') {
            out += "\\\"";
        } else if (c == '\n') {
            out += "\\n";
        } else {
            out.push_back(c);
        }
    }
    return out;
}

// ------------------------------------------------------------
//  Counter
// ------------------------------------------------------------

Counter::Counter(std::string name, std::string help, Labels labels)
    : name_(std::move(name)), help_(std::move(help)), labels_(std::move(labels))
{
}

void Counter::inc(double delta)
{
    if (!(delta > 0.0)) {
        return;      // counter kabhi kam nahi hota
    }
    std::lock_guard<std::mutex> lock(mutex_);
    value_ += delta;
}

void Counter::reset()
{
    std::lock_guard<std::mutex> lock(mutex_);
    value_ = 0.0;
}

double Counter::value() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return value_;
}

// ------------------------------------------------------------
//  Gauge
// ------------------------------------------------------------

Gauge::Gauge(std::string name, std::string help, Labels labels)
    : name_(std::move(name)), help_(std::move(help)), labels_(std::move(labels))
{
}

void Gauge::set(double value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    value_ = value;
}

void Gauge::inc(double delta)
{
    std::lock_guard<std::mutex> lock(mutex_);
    value_ += delta;
}

void Gauge::dec(double delta)
{
    std::lock_guard<std::mutex> lock(mutex_);
    value_ -= delta;
}

void Gauge::reset()
{
    std::lock_guard<std::mutex> lock(mutex_);
    value_ = 0.0;
}

double Gauge::value() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return value_;
}

// ------------------------------------------------------------
//  Histogram
// ------------------------------------------------------------

std::vector<double> Histogram::defaultBounds()
{
    return {0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1.0, 2.5, 5.0, 10.0};
}

std::vector<double> Histogram::linearBounds(double start, double step, int count)
{
    std::vector<double> out;
    if (count <= 0) {
        return out;
    }
    for (int i = 0; i < count; ++i) {
        out.push_back(start + step * static_cast<double>(i));
    }
    return out;
}

Histogram::Histogram(std::vector<double> bounds, std::string name, std::string help, Labels labels)
    : name_(std::move(name)), help_(std::move(help)), labels_(std::move(labels))
{
    bounds_.assign(bounds.begin(), bounds.end());
    std::sort(bounds_.begin(), bounds_.end());
    // duplicate/NaN bounds hata do
    std::vector<double> clean;
    for (double b : bounds_) {
        if (b != b) {
            continue;
        }
        if (clean.empty() || clean[clean.size() - 1] != b) {
            clean.push_back(b);
        }
    }
    bounds_ = clean;
    counts_.assign(bounds_.size() + 1, 0);
}

void Histogram::observe(double value)
{
    if (value != value) {
        return;      // NaN ignore
    }
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t index = bounds_.size();
    for (std::size_t i = 0; i < bounds_.size(); ++i) {
        if (value <= bounds_[i]) {
            index = i;
            break;
        }
    }
    counts_[index] += 1;
    count_ += 1;
    sum_ += value;
}

void Histogram::reset()
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& c : counts_) {
        c = 0;
    }
    count_ = 0;
    sum_ = 0.0;
}

std::uint64_t Histogram::count() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
}

double Histogram::sum() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return sum_;
}

double Histogram::mean() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (count_ == 0) {
        return 0.0;
    }
    return sum_ / static_cast<double>(count_);
}

std::vector<double> Histogram::bounds() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return bounds_;
}

std::vector<std::uint64_t> Histogram::buckets() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::uint64_t> out;
    out.reserve(counts_.size());
    std::uint64_t running = 0;
    for (std::size_t i = 0; i < counts_.size(); ++i) {
        running += counts_[i];
        out.push_back(running);
    }
    return out;
}

double Histogram::quantile(double q) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (count_ == 0 || bounds_.empty()) {
        return 0.0;
    }
    if (q < 0.0) {
        q = 0.0;
    }
    if (q > 1.0) {
        q = 1.0;
    }
    const double target = q * static_cast<double>(count_);
    std::uint64_t running = 0;
    for (std::size_t i = 0; i < counts_.size(); ++i) {
        running += counts_[i];
        if (static_cast<double>(running) >= target) {
            if (i < bounds_.size()) {
                return bounds_[i];
            }
            return bounds_.empty() ? 0.0 : bounds_[bounds_.size() - 1];
        }
    }
    return bounds_.empty() ? 0.0 : bounds_[bounds_.size() - 1];
}

// ------------------------------------------------------------
//  ScopedTimer
// ------------------------------------------------------------

ScopedTimer::ScopedTimer(Histogram& histogram)
    : histogram_(&histogram), started_(std::chrono::steady_clock::now())
{
}

ScopedTimer::~ScopedTimer()
{
    if (histogram_ != nullptr) {
        const std::chrono::duration<double> d = std::chrono::steady_clock::now() - started_;
        histogram_->observe(d.count());
    }
}

// ------------------------------------------------------------
//  Registry
// ------------------------------------------------------------

std::string Registry::keyFor(const std::string& name, const Labels& labels)
{
    std::string key = name;
    for (const auto& kv : labels) {
        key += "\x1f" + kv.first + "=" + kv.second;
    }
    return key;
}

Counter& Registry::counter(const std::string& name, const Labels& labels, const std::string& help)
{
    const std::string key = keyFor(name, labels);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = counters_.find(key);
    if (it != counters_.end()) {
        return *it->second;
    }
    auto metric = std::make_shared<Counter>(name, help, labels);
    counters_[key] = metric;
    return *metric;
}

Gauge& Registry::gauge(const std::string& name, const Labels& labels, const std::string& help)
{
    const std::string key = keyFor(name, labels);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = gauges_.find(key);
    if (it != gauges_.end()) {
        return *it->second;
    }
    auto metric = std::make_shared<Gauge>(name, help, labels);
    gauges_[key] = metric;
    return *metric;
}

Histogram& Registry::histogram(const std::string& name, const Labels& labels, const std::string& help,
                               const std::vector<double>& bounds)
{
    const std::string key = keyFor(name, labels);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = histograms_.find(key);
    if (it != histograms_.end()) {
        return *it->second;
    }
    auto metric = std::make_shared<Histogram>(bounds, name, help, labels);
    histograms_[key] = metric;
    return *metric;
}

bool Registry::has(const std::string& name) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& kv : counters_) {
        if (kv.second->name() == name) {
            return true;
        }
    }
    for (const auto& kv : gauges_) {
        if (kv.second->name() == name) {
            return true;
        }
    }
    for (const auto& kv : histograms_) {
        if (kv.second->name() == name) {
            return true;
        }
    }
    return false;
}

std::size_t Registry::metricCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return counters_.size() + gauges_.size() + histograms_.size();
}

std::vector<std::string> Registry::names() const
{
    std::vector<std::string> out;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& kv : counters_) {
        out.push_back(kv.second->name());
    }
    for (const auto& kv : gauges_) {
        out.push_back(kv.second->name());
    }
    for (const auto& kv : histograms_) {
        out.push_back(kv.second->name());
    }
    return out;
}

void Registry::setPrefix(const std::string& prefix)
{
    std::lock_guard<std::mutex> lock(mutex_);
    prefix_ = prefix;
}

std::string Registry::prefix() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return prefix_;
}

void Registry::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    counters_.clear();
    gauges_.clear();
    histograms_.clear();
}

std::string Registry::render() const
{
    std::vector<std::shared_ptr<Counter>> counters;
    std::vector<std::shared_ptr<Gauge>> gauges;
    std::vector<std::shared_ptr<Histogram>> histograms;
    std::string prefix;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        prefix = prefix_;
        for (const auto& kv : counters_) {
            counters.push_back(kv.second);
        }
        for (const auto& kv : gauges_) {
            gauges.push_back(kv.second);
        }
        for (const auto& kv : histograms_) {
            histograms.push_back(kv.second);
        }
    }

    std::string out;
    for (const auto& metric : counters) {
        const std::string full = sanitizeMetricName(prefix + metric->name());
        if (!metric->help().empty()) {
            out += "# HELP " + full + " " + metric->help() + "\n";
        }
        out += "# TYPE " + full + " counter\n";
        out += full + labelsText(metric->labels()) + " " + formatNumber(metric->value()) + "\n";
    }
    for (const auto& metric : gauges) {
        const std::string full = sanitizeMetricName(prefix + metric->name());
        if (!metric->help().empty()) {
            out += "# HELP " + full + " " + metric->help() + "\n";
        }
        out += "# TYPE " + full + " gauge\n";
        out += full + labelsText(metric->labels()) + " " + formatNumber(metric->value()) + "\n";
    }
    for (const auto& metric : histograms) {
        const std::string full = sanitizeMetricName(prefix + metric->name());
        if (!metric->help().empty()) {
            out += "# HELP " + full + " " + metric->help() + "\n";
        }
        out += "# TYPE " + full + " histogram\n";

        const std::vector<double> bounds = metric->bounds();
        const std::vector<std::uint64_t> buckets = metric->buckets();
        Labels base = metric->labels();
        for (std::size_t i = 0; i < bounds.size(); ++i) {
            Labels withLe = base;
            withLe["le"] = formatNumber(bounds[i]);
            out += full + "_bucket" + labelsText(withLe) + " " + std::to_string(buckets[i]) + "\n";
        }
        Labels withInf = base;
        withInf["le"] = "+Inf";
        const std::uint64_t total = buckets.empty() ? 0 : buckets[buckets.size() - 1];
        out += full + "_bucket" + labelsText(withInf) + " " + std::to_string(total) + "\n";
        out += full + "_sum" + labelsText(base) + " " + formatNumber(metric->sum()) + "\n";
        out += full + "_count" + labelsText(base) + " " + std::to_string(metric->count()) + "\n";
    }
    return out;
}

Json Registry::snapshot() const
{
    Json root = Json::object();
    root["counters"] = Json::array();
    root["gauges"] = Json::array();
    root["histograms"] = Json::array();

    std::vector<std::shared_ptr<Counter>> counters;
    std::vector<std::shared_ptr<Gauge>> gauges;
    std::vector<std::shared_ptr<Histogram>> histograms;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& kv : counters_) {
            counters.push_back(kv.second);
        }
        for (const auto& kv : gauges_) {
            gauges.push_back(kv.second);
        }
        for (const auto& kv : histograms_) {
            histograms.push_back(kv.second);
        }
    }

    for (const auto& metric : counters) {
        Json item = Json::object();
        item["name"] = metric->name();
        item["help"] = metric->help();
        item["value"] = metric->value();
        Json labels = Json::object();
        for (const auto& kv : metric->labels()) {
            labels[kv.first] = kv.second;
        }
        item["labels"] = labels;
        root["counters"].pushBack(item);
    }
    for (const auto& metric : gauges) {
        Json item = Json::object();
        item["name"] = metric->name();
        item["help"] = metric->help();
        item["value"] = metric->value();
        Json labels = Json::object();
        for (const auto& kv : metric->labels()) {
            labels[kv.first] = kv.second;
        }
        item["labels"] = labels;
        root["gauges"].pushBack(item);
    }
    for (const auto& metric : histograms) {
        Json item = Json::object();
        item["name"] = metric->name();
        item["help"] = metric->help();
        item["count"] = static_cast<unsigned long long>(metric->count());
        item["sum"] = metric->sum();
        Json labels = Json::object();
        for (const auto& kv : metric->labels()) {
            labels[kv.first] = kv.second;
        }
        item["labels"] = labels;
        Json buckets = Json::array();
        const std::vector<double> bounds = metric->bounds();
        const std::vector<std::uint64_t> counts = metric->buckets();
        for (std::size_t i = 0; i < bounds.size() && i < counts.size(); ++i) {
            Json bucket = Json::object();
            bucket["le"] = bounds[i];
            bucket["count"] = static_cast<unsigned long long>(counts[i]);
            buckets.pushBack(bucket);
        }
        item["buckets"] = buckets;
        root["histograms"].pushBack(item);
    }
    return root;
}

std::string Registry::snapshotText(int indent) const
{
    return snapshot().dump(indent);
}

Registry& Registry::global()
{
    static Registry registry;
    return registry;
}

// ------------------------------------------------------------
//  Global shortcuts
// ------------------------------------------------------------

Counter& counter(const std::string& name, const Labels& labels, const std::string& help)
{
    return Registry::global().counter(name, labels, help);
}

Gauge& gauge(const std::string& name, const Labels& labels, const std::string& help)
{
    return Registry::global().gauge(name, labels, help);
}

Histogram& histogram(const std::string& name, const Labels& labels, const std::string& help,
                     const std::vector<double>& bounds)
{
    return Registry::global().histogram(name, labels, help, bounds);
}

std::string render()
{
    return Registry::global().render();
}

Json snapshot()
{
    return Registry::global().snapshot();
}

void reset()
{
    Registry::global().clear();
}

} // namespace Telemetry
} // namespace nova
