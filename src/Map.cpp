// ============================================================
//  nova::Map — implementation
// ============================================================

#include <nova/Map.hpp>

#include <algorithm>
#include <cctype>

namespace nova {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

} // namespace

// ============================================================
//  construction
// ============================================================

Map::Map() = default;

Map::Map(std::initializer_list<Entry> init) : items_(init.begin(), init.end()) {}

Map::Map(std::map<std::string, Json> items) : items_(std::move(items)) {}

Map Map::fromJson(const Json& json)
{
    Map out;
    if (json.isObject()) {
        for (const auto& item : json.items()) out.items_[item.first] = item.second;
    }
    return out;
}

Map Map::of(std::initializer_list<Entry> init)
{
    return Map(init);
}

Json Map::toJson() const
{
    Json out = Json::object();
    for (const auto& item : items_) out[item.first] = item.second;
    return out;
}

std::map<std::string, Json> Map::toStdMap() const
{
    return items_;
}

// ============================================================
//  size
// ============================================================

std::size_t Map::size() const
{
    return items_.size();
}

std::size_t Map::count() const
{
    return items_.size();
}

bool Map::isEmpty() const
{
    return items_.empty();
}

bool Map::isNotEmpty() const
{
    return !items_.empty();
}

// ============================================================
//  access
// ============================================================

bool Map::has(const std::string& key) const
{
    return items_.find(key) != items_.end();
}

bool Map::contains(const std::string& key) const
{
    return has(key);
}

Json Map::get(const std::string& key, const Json& defaultValue) const
{
    const auto it = items_.find(key);
    return it == items_.end() ? defaultValue : it->second;
}

std::string Map::getString(const std::string& key, const std::string& defaultValue) const
{
    const auto it = items_.find(key);
    if (it == items_.end()) return defaultValue;
    if (it->second.isString()) return it->second.asString();
    if (it->second.isNull()) return defaultValue;
    return it->second.dump();
}

int Map::getInt(const std::string& key, int defaultValue) const
{
    const auto it = items_.find(key);
    if (it == items_.end()) return defaultValue;
    if (it->second.isNumber()) {
        try { return it->second.toInt(); } catch (...) { return defaultValue; }   // out-of-range -> default
    }
    if (it->second.isString()) {
        // strict: "42abc" -> default (Str::toInt jaisa)
        try {
            const std::string text = it->second.asString();
            std::size_t used = 0;
            const int v = std::stoi(text, &used);
            return used == text.size() ? v : defaultValue;
        } catch (...) {
            return defaultValue;
        }
    }
    return defaultValue;
}

double Map::getDouble(const std::string& key, double defaultValue) const
{
    const auto it = items_.find(key);
    if (it == items_.end()) return defaultValue;
    if (it->second.isNumber()) return it->second.toDouble();
    if (it->second.isString()) {
        try {
            const std::string text = it->second.asString();
            std::size_t used = 0;
            const double v = std::stod(text, &used);
            return used == text.size() ? v : defaultValue;   // "1.5MB" -> default
        } catch (...) {
            return defaultValue;
        }
    }
    return defaultValue;
}

bool Map::getBool(const std::string& key, bool defaultValue) const
{
    const auto it = items_.find(key);
    if (it == items_.end()) return defaultValue;
    if (it->second.isBoolean()) return it->second.toBool();
    if (it->second.isNumber()) return it->second.toDouble() != 0.0;
    if (it->second.isString()) {
        // case-insensitive: "TRUE"/"Yes"/"ON" bhi true (Config/queryBool jaisa)
        const std::string text = lowerCopy(it->second.asString());
        if (text == "1" || text == "true" || text == "yes" || text == "on") return true;
        if (text == "0" || text == "false" || text == "no" || text == "off" || text.empty()) return false;
        return defaultValue;
    }
    return defaultValue;
}

Json Map::first(const Json& defaultValue) const
{
    return items_.empty() ? defaultValue : items_.begin()->second;
}

Json Map::last(const Json& defaultValue) const
{
    return items_.empty() ? defaultValue : items_.rbegin()->second;
}

Json Map::firstKey(const std::string& defaultValue) const
{
    return items_.empty() ? Json(defaultValue) : Json(items_.begin()->first);
}

Json Map::lastKey(const std::string& defaultValue) const
{
    return items_.empty() ? Json(defaultValue) : Json(items_.rbegin()->first);
}

// ============================================================
//  change
// ============================================================

Map& Map::set(const std::string& key, const Json& value)
{
    items_[key] = value;
    return *this;
}

Map& Map::setMany(const std::initializer_list<Entry>& entries)
{
    for (const auto& entry : entries) items_[entry.first] = entry.second;
    return *this;
}

Map& Map::setMany(const Map& other)
{
    for (const auto& item : other.items_) items_[item.first] = item.second;
    return *this;
}

bool Map::remove(const std::string& key)
{
    return items_.erase(key) > 0;
}

Map& Map::clear()
{
    items_.clear();
    return *this;
}

Map& Map::merge(const Map& other)
{
    for (const auto& item : other.items_) items_[item.first] = item.second;
    return *this;
}

Map& Map::update(const Map& other)
{
    return merge(other);
}

Map& Map::setDefault(const std::string& key, const Json& value)
{
    if (!has(key)) items_[key] = value;
    return *this;
}

// ============================================================
//  views
// ============================================================

std::vector<std::string> Map::keys() const
{
    std::vector<std::string> out;
    out.reserve(items_.size());
    for (const auto& item : items_) out.push_back(item.first);
    return out;
}

std::vector<Json> Map::values() const
{
    std::vector<Json> out;
    out.reserve(items_.size());
    for (const auto& item : items_) out.push_back(item.second);
    return out;
}

std::vector<Map::Entry> Map::items() const
{
    std::vector<Entry> out;
    out.reserve(items_.size());
    for (const auto& item : items_) out.emplace_back(item.first, item.second);
    return out;
}

std::vector<std::string> Map::keysSorted() const
{
    return keys();      // std::map pehle se sorted hai
}

// ============================================================
//  transform
// ============================================================

Map Map::filter(const Predicate& pred) const
{
    Map out;
    for (const auto& item : items_) {
        if (pred(item.first, item.second)) out.items_[item.first] = item.second;
    }
    return out;
}

Map Map::reject(const Predicate& pred) const
{
    Map out;
    for (const auto& item : items_) {
        if (!pred(item.first, item.second)) out.items_[item.first] = item.second;
    }
    return out;
}

Map Map::map(const Callback& fn) const
{
    Map out;
    for (const auto& item : items_) out.items_[item.first] = fn(item.first, item.second);
    return out;
}

Map Map::only(const std::vector<std::string>& keys) const
{
    Map out;
    for (const auto& key : keys) {
        const auto it = items_.find(key);
        if (it != items_.end()) out.items_[key] = it->second;
    }
    return out;
}

Map Map::except(const std::vector<std::string>& keys) const
{
    Map out = *this;
    for (const auto& key : keys) out.items_.erase(key);
    return out;
}

Map Map::flip() const
{
    Map out;
    for (const auto& item : items_) {
        if (item.second.isString()) out.items_[item.second.asString()] = Json(item.first);
    }
    return out;
}

Map Map::sortByKeys(bool ascending) const
{
    // Map ka storage std::map hai -> keys hamesha ascending order me aati hain.
    // Descending order is type me represent hi nahi hota, isliye pehle wala
    // "reverse me insert karo" branch no-op tha (wapas ascending hi deta tha).
    // Ab saaf baat: flag ignore hota hai, copy hi return hoti hai.
    (void)ascending;
    Map out;
    out.items_ = items_;
    return out;
}

void Map::each(const Consumer& fn) const
{
    for (const auto& item : items_) fn(item.first, item.second);
}

bool Map::hasValue(const Json& value) const
{
    for (const auto& item : items_) {
        if (item.second == value) return true;
    }
    return false;
}

std::string Map::keyOf(const Json& value) const
{
    for (const auto& item : items_) {
        if (item.second == value) return item.first;
    }
    return "";
}

// ============================================================
//  compare
// ============================================================

bool Map::operator==(const Map& other) const
{
    return items_ == other.items_;
}

bool Map::operator!=(const Map& other) const
{
    return items_ != other.items_;
}

} // namespace nova
