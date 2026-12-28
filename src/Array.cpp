// ============================================================
//  nova::Array — implementation
// ============================================================

#include <nova/Array.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

namespace nova {

// ============================================================
//  helpers
// ============================================================

double Array::numberOf(const Json& value)
{
    if (value.isNumber()) return value.toDouble();
    if (value.isBoolean()) return value.toBool() ? 1.0 : 0.0;
    if (value.isString()) {
        try {
            return std::stod(value.asString());
        } catch (...) {
            return 0.0;
        }
    }
    return 0.0;
}

std::string Array::textOf(const Json& value)
{
    if (value.isNull()) return "";
    if (value.isString()) return value.asString();
    if (value.isBoolean()) return value.toBool() ? "true" : "false";
    return value.dump();
}

Json Array::fieldOf(const Json& item, const std::string& key)
{
    if (key.empty()) return item;
    if (!item.isObject()) return Json();
    return item[key];
}

// ============================================================
//  construction
// ============================================================

Array::Array() = default;

Array::Array(std::initializer_list<Json> init) : items_(init) {}

Array::Array(std::vector<Json> items) : items_(std::move(items)) {}

Array Array::make(std::initializer_list<Json> init)
{
    return Array(init);
}

Array Array::fromJson(const Json& json)
{
    Array out;
    if (json.isArray()) out.items_ = json.getArray();
    return out;
}

Array Array::range(int start, int end, int step)
{
    Array out;
    if (step == 0) return out;
    // long long counter: int i += step INT_MAX/INT_MIN par overflow (UB) tha
    if (step > 0) {
        for (long long i = start; i <= end; i += step) out.items_.emplace_back(static_cast<int>(i));
    } else {
        for (long long i = start; i >= end; i += step) out.items_.emplace_back(static_cast<int>(i));
    }
    return out;
}

Array Array::repeat(const Json& value, std::size_t times)
{
    Array out;
    out.items_.assign(times, value);
    return out;
}

Array Array::fill(const Json& value, std::size_t times)
{
    return repeat(value, times);
}

Json Array::toJson() const
{
    return Json(items_);
}

std::vector<Json> Array::toVector() const
{
    return items_;
}

std::string Array::toString() const
{
    return join(", ");
}

std::string Array::join(const std::string& separator) const
{
    std::string out;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (i > 0) out += separator;
        out += textOf(items_[i]);
    }
    return out;
}

std::string Array::implode(const std::string& separator) const
{
    return join(separator);
}

// ============================================================
//  size / access
// ============================================================

std::size_t Array::size() const
{
    return items_.size();
}

std::size_t Array::count() const
{
    return items_.size();
}

std::size_t Array::length() const
{
    return items_.size();
}

bool Array::isEmpty() const
{
    return items_.empty();
}

bool Array::isNotEmpty() const
{
    return !items_.empty();
}

Json Array::get(std::size_t index, const Json& defaultValue) const
{
    return index < items_.size() ? items_[index] : defaultValue;
}

Json Array::at(std::size_t index) const
{
    if (index >= items_.size()) {
        throw std::out_of_range("nova::Array::at: index " + std::to_string(index) + " out of range");
    }
    return items_[index];
}

Json Array::first(const Json& defaultValue) const
{
    return items_.empty() ? defaultValue : items_.front();
}

Json Array::last(const Json& defaultValue) const
{
    return items_.empty() ? defaultValue : items_.back();
}

Json Array::operator[](std::size_t index) const
{
    return index < items_.size() ? items_[index] : Json();
}

Json Array::front() const
{
    return first();
}

Json Array::back() const
{
    return last();
}

bool Array::has(std::size_t index) const
{
    return index < items_.size();
}

bool Array::contains(const Json& value) const
{
    return indexOf(value) >= 0;
}

long long Array::indexOf(const Json& value) const
{
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (items_[i] == value) return static_cast<long long>(i);
    }
    return -1;
}

long long Array::lastIndexOf(const Json& value) const
{
    for (std::size_t i = items_.size(); i > 0; --i) {
        if (items_[i - 1] == value) return static_cast<long long>(i - 1);
    }
    return -1;
}

// ============================================================
//  change (in place)
// ============================================================

Array& Array::set(std::size_t index, const Json& value)
{
    if (index < items_.size()) items_[index] = value;
    return *this;
}

Array& Array::push(const Json& value)
{
    items_.push_back(value);
    return *this;
}

Array& Array::append(const Json& value)
{
    return push(value);
}

Array& Array::pushBack(const Json& value)
{
    return push(value);
}

Array& Array::prepend(const Json& value)
{
    items_.insert(items_.begin(), value);
    return *this;
}

Json Array::pop()
{
    if (items_.empty()) return Json();
    Json value = items_.back();
    items_.pop_back();
    return value;
}

Json Array::shift()
{
    if (items_.empty()) return Json();
    Json value = items_.front();
    items_.erase(items_.begin());
    return value;
}

Array& Array::unshift(const Json& value)
{
    return prepend(value);
}

Array& Array::insert(std::size_t index, const Json& value)
{
    if (index > items_.size()) index = items_.size();
    items_.insert(items_.begin() + static_cast<std::ptrdiff_t>(index), value);
    return *this;
}

bool Array::remove(std::size_t index)
{
    if (index >= items_.size()) return false;
    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

bool Array::removeValue(const Json& value)
{
    const long long index = indexOf(value);
    if (index < 0) return false;
    return remove(static_cast<std::size_t>(index));
}

Array& Array::clear()
{
    items_.clear();
    return *this;
}

Array& Array::resize(std::size_t size, const Json& fill)
{
    items_.resize(size, fill);
    return *this;
}

Array& Array::swap(std::size_t a, std::size_t b)
{
    if (a < items_.size() && b < items_.size()) std::swap(items_[a], items_[b]);
    return *this;
}

Array Array::splice(std::size_t index, std::size_t count)
{
    Array removed;
    if (index >= items_.size()) return removed;
    // index + count wrap kar sakta tha (bada count) -> reversed erase range (UB)
    const std::size_t end = (count > items_.size() - index) ? items_.size() : index + count;
    for (std::size_t i = index; i < end; ++i) removed.items_.push_back(items_[i]);
    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(index),
                 items_.begin() + static_cast<std::ptrdiff_t>(end));
    return removed;
}

// ============================================================
//  transform
// ============================================================

Array Array::map(const Callback& fn) const
{
    Array out;
    out.items_.reserve(items_.size());
    for (const auto& item : items_) out.items_.push_back(fn(item));
    return out;
}

Array Array::mapIndexed(const IndexedCallback& fn) const
{
    Array out;
    out.items_.reserve(items_.size());
    for (std::size_t i = 0; i < items_.size(); ++i) out.items_.push_back(fn(items_[i], i));
    return out;
}

Array Array::filter(const Predicate& pred) const
{
    Array out;
    for (const auto& item : items_) {
        if (pred(item)) out.items_.push_back(item);
    }
    return out;
}

Array Array::reject(const Predicate& pred) const
{
    Array out;
    for (const auto& item : items_) {
        if (!pred(item)) out.items_.push_back(item);
    }
    return out;
}

void Array::each(const Consumer& fn) const
{
    for (const auto& item : items_) fn(item);
}

void Array::eachIndexed(const IndexedConsumer& fn) const
{
    for (std::size_t i = 0; i < items_.size(); ++i) fn(items_[i], i);
}

Json Array::reduce(const Reducer& fn, const Json& initial) const
{
    Json acc = initial;
    for (const auto& item : items_) acc = fn(acc, item);
    return acc;
}

bool Array::every(const Predicate& pred) const
{
    for (const auto& item : items_) {
        if (!pred(item)) return false;
    }
    return true;
}

bool Array::some(const Predicate& pred) const
{
    for (const auto& item : items_) {
        if (pred(item)) return true;
    }
    return false;
}

bool Array::none(const Predicate& pred) const
{
    return !some(pred);
}

Json Array::find(const Predicate& pred, const Json& defaultValue) const
{
    for (const auto& item : items_) {
        if (pred(item)) return item;
    }
    return defaultValue;
}

long long Array::findIndex(const Predicate& pred) const
{
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (pred(items_[i])) return static_cast<long long>(i);
    }
    return -1;
}

Json Array::firstWhere(const Predicate& pred, const Json& defaultValue) const
{
    return find(pred, defaultValue);
}

Json Array::lastWhere(const Predicate& pred, const Json& defaultValue) const
{
    for (std::size_t i = items_.size(); i > 0; --i) {
        if (pred(items_[i - 1])) return items_[i - 1];
    }
    return defaultValue;
}

Array Array::pluck(const std::string& key) const
{
    Array out;
    out.items_.reserve(items_.size());
    for (const auto& item : items_) out.items_.push_back(fieldOf(item, key));
    return out;
}

Array Array::where(const std::string& key, const Json& value) const
{
    Array out;
    for (const auto& item : items_) {
        if (fieldOf(item, key) == value) out.items_.push_back(item);
    }
    return out;
}

Array Array::whereIn(const std::string& key, const Array& values) const
{
    Array out;
    for (const auto& item : items_) {
        if (values.contains(fieldOf(item, key))) out.items_.push_back(item);
    }
    return out;
}

Array Array::whereNotIn(const std::string& key, const Array& values) const
{
    Array out;
    for (const auto& item : items_) {
        if (!values.contains(fieldOf(item, key))) out.items_.push_back(item);
    }
    return out;
}

// ============================================================
//  sorting
// ============================================================

Array Array::sortAsc() const
{
    Array out = *this;
    std::stable_sort(out.items_.begin(), out.items_.end(),
                     [](const Json& a, const Json& b) { return a < b; });
    return out;
}

Array Array::sortDesc() const
{
    Array out = *this;
    std::stable_sort(out.items_.begin(), out.items_.end(),
                     [](const Json& a, const Json& b) { return b < a; });
    return out;
}

Array Array::sort() const
{
    return sortAsc();
}

Array Array::sortBy(const std::string& key) const
{
    Array out = *this;
    std::stable_sort(out.items_.begin(), out.items_.end(),
                     [&key](const Json& a, const Json& b) { return fieldOf(a, key) < fieldOf(b, key); });
    return out;
}

Array Array::sortByDesc(const std::string& key) const
{
    Array out = *this;
    std::stable_sort(out.items_.begin(), out.items_.end(),
                     [&key](const Json& a, const Json& b) { return fieldOf(b, key) < fieldOf(a, key); });
    return out;
}

Array Array::sortWith(const Comparator& less) const
{
    Array out = *this;
    std::stable_sort(out.items_.begin(), out.items_.end(), less);
    return out;
}

Array Array::reverse() const
{
    Array out = *this;
    std::reverse(out.items_.begin(), out.items_.end());
    return out;
}

Array Array::unique() const
{
    Array out;
    for (const auto& item : items_) {
        if (!out.contains(item)) out.items_.push_back(item);
    }
    return out;
}

Array Array::uniqueBy(const std::string& key) const
{
    Array out;
    Array seen;
    for (const auto& item : items_) {
        const Json value = fieldOf(item, key);
        if (!seen.contains(value)) {
            seen.push(value);
            out.items_.push_back(item);
        }
    }
    return out;
}

Array Array::slice(std::size_t start, long long length) const
{
    Array out;
    if (start >= items_.size()) return out;
    const std::size_t end = (length < 0)
                                ? items_.size()
                                : std::min(items_.size(), start + static_cast<std::size_t>(length));
    for (std::size_t i = start; i < end; ++i) out.items_.push_back(items_[i]);
    return out;
}

Array Array::take(std::size_t count) const
{
    return slice(0, static_cast<long long>(count));
}

Array Array::skip(std::size_t count) const
{
    return slice(count);
}

Array Array::chunk(std::size_t size) const
{
    Array out;
    if (size == 0) return out;
    for (std::size_t i = 0; i < items_.size(); i += size) {
        Array part;
        const std::size_t end = std::min(items_.size(), i + size);
        for (std::size_t j = i; j < end; ++j) part.items_.push_back(items_[j]);
        out.items_.push_back(part.toJson());
    }
    return out;
}

Array Array::flatten() const
{
    Array out;
    for (const auto& item : items_) {
        if (item.isArray()) {
            for (const auto& sub : item.getArray()) out.items_.push_back(sub);
        } else {
            out.items_.push_back(item);
        }
    }
    return out;
}

Array Array::flatMap(const Callback& fn) const
{
    return map(fn).flatten();
}

Array Array::merge(const Array& other) const
{
    Array out = *this;
    for (const auto& item : other.items_) out.items_.push_back(item);
    return out;
}

Array Array::concat(const Array& other) const
{
    return merge(other);
}

Array Array::diff(const Array& other) const
{
    Array out;
    for (const auto& item : items_) {
        if (!other.contains(item)) out.items_.push_back(item);
    }
    return out;
}

Array Array::intersect(const Array& other) const
{
    Array out;
    for (const auto& item : items_) {
        if (other.contains(item) && !out.contains(item)) out.items_.push_back(item);
    }
    return out;
}

Array Array::unionWith(const Array& other) const
{
    return merge(other).unique();
}

Array Array::zip(const Array& other) const
{
    Array out;
    const std::size_t n = std::min(items_.size(), other.items_.size());
    for (std::size_t i = 0; i < n; ++i) {
        out.items_.push_back(Json(std::vector<Json>{items_[i], other.items_[i]}));
    }
    return out;
}

std::pair<Array, Array> Array::partition(const Predicate& pred) const
{
    Array yes;
    Array no;
    for (const auto& item : items_) {
        if (pred(item)) yes.items_.push_back(item);
        else no.items_.push_back(item);
    }
    return {yes, no};
}

Json Array::groupBy(const std::string& key) const
{
    Json out = Json::object();
    for (const auto& item : items_) {
        const std::string name = textOf(fieldOf(item, key));
        Json bucket = out[name];
        if (!bucket.isArray()) bucket = Json::array();
        bucket.pushBack(item);
        out[name] = bucket;
    }
    return out;
}

Json Array::keyBy(const std::string& key) const
{
    Json out = Json::object();
    for (const auto& item : items_) {
        out[textOf(fieldOf(item, key))] = item;
    }
    return out;
}

Json Array::countBy(const std::string& key) const
{
    Json out = Json::object();
    for (const auto& item : items_) {
        const std::string name = textOf(fieldOf(item, key));
        out[name] = static_cast<long long>(out[name].isNumber() ? out[name].toLong() + 1 : 1);
    }
    return out;
}

// ============================================================
//  numbers
// ============================================================

double Array::sum(const std::string& key) const
{
    double total = 0.0;
    for (const auto& item : items_) total += numberOf(fieldOf(item, key));
    return total;
}

double Array::avg(const std::string& key) const
{
    if (items_.empty()) return 0.0;
    return sum(key) / static_cast<double>(items_.size());
}

double Array::average(const std::string& key) const
{
    return avg(key);
}

Json Array::min(const std::string& key) const
{
    if (items_.empty()) return Json();
    // missing key (null) ko chhodo — warna null sabse chhota maan kar min null aa jata tha
    bool have = false;
    Json best;
    for (const auto& item : items_) {
        const Json value = fieldOf(item, key);
        if (value.isNull()) continue;
        if (!have || value < best) { best = value; have = true; }
    }
    return have ? best : Json();
}

Json Array::max(const std::string& key) const
{
    if (items_.empty()) return Json();
    Json best = fieldOf(items_.front(), key);
    for (const auto& item : items_) {
        const Json value = fieldOf(item, key);
        if (best < value) best = value;
    }
    return best;
}

double Array::median(const std::string& key) const
{
    if (items_.empty()) return 0.0;
    std::vector<double> values;
    values.reserve(items_.size());
    for (const auto& item : items_) values.push_back(numberOf(fieldOf(item, key)));
    std::sort(values.begin(), values.end());
    const std::size_t n = values.size();
    if (n % 2 == 1) return values[n / 2];
    return (values[n / 2 - 1] + values[n / 2]) / 2.0;
}

// ============================================================
//  random
// ============================================================

namespace {

std::mt19937& randomEngine()
{
    static thread_local std::mt19937 engine = [] {
        std::random_device rd;
        std::seed_seq seed{rd(), rd(), rd(), rd()};
        return std::mt19937(seed);
    }();
    return engine;
}

} // namespace

Json Array::random() const
{
    if (items_.empty()) return Json();
    std::uniform_int_distribution<std::size_t> dist(0, items_.size() - 1);
    return items_[dist(randomEngine())];
}

Array Array::sample(std::size_t count) const
{
    Array shuffled = shuffle();
    return shuffled.take(std::min(count, items_.size()));
}

Array Array::shuffle() const
{
    Array out = *this;
    std::shuffle(out.items_.begin(), out.items_.end(), randomEngine());
    return out;
}

Array Array::rotate(long long steps) const
{
    Array out;
    if (items_.empty()) return out;
    const long long n = static_cast<long long>(items_.size());
    long long shift = steps % n;
    if (shift < 0) shift += n;
    for (long long i = 0; i < n; ++i) {
        out.items_.push_back(items_[static_cast<std::size_t>((i + shift) % n)]);
    }
    return out;
}

// ============================================================
//  compare
// ============================================================

bool Array::operator==(const Array& other) const
{
    return items_ == other.items_;
}

bool Array::operator!=(const Array& other) const
{
    return items_ != other.items_;
}

} // namespace nova
