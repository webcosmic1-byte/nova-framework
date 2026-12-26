#pragma once

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Map — key-value map (string key -> Json value)
//
//  Usage:
//      nova::Map m = {{"name", "Nova"}, {"port", 8080}};
//      m.get("name").asString();        // "Nova"
//      m.getInt("port", 80);            // 8080
//      m.has("name");                   // true
//      m.set("debug", true).remove("port");
//      m.toJson();                      // {"name":"Nova","debug":true}
// ============================================================
class Map {
public:
    using Entry = std::pair<std::string, Json>;
    using Predicate = std::function<bool(const std::string&, const Json&)>;
    using Callback = std::function<Json(const std::string&, const Json&)>;
    using Consumer = std::function<void(const std::string&, const Json&)>;

private:
    std::map<std::string, Json> items_;

public:
    // ---- construction ----
    Map();
    Map(std::initializer_list<Entry> init);
    explicit Map(std::map<std::string, Json> items);

    static Map fromJson(const Json& json);            // Json object -> Map (warna khali)
    static Map of(std::initializer_list<Entry> init);
    Json toJson() const;
    std::map<std::string, Json> toStdMap() const;

    // ---- size ----
    std::size_t size() const;
    std::size_t count() const;
    bool isEmpty() const;
    bool isNotEmpty() const;

    // ---- access ----
    bool has(const std::string& key) const;
    bool contains(const std::string& key) const;
    Json get(const std::string& key, const Json& defaultValue = Json()) const;
    std::string getString(const std::string& key, const std::string& defaultValue = "") const;
    int getInt(const std::string& key, int defaultValue = 0) const;
    double getDouble(const std::string& key, double defaultValue = 0.0) const;
    bool getBool(const std::string& key, bool defaultValue = false) const;
    Json first(const Json& defaultValue = Json()) const;
    Json last(const Json& defaultValue = Json()) const;
    Json firstKey(const std::string& defaultValue = "") const;
    Json lastKey(const std::string& defaultValue = "") const;

    // ---- change ----
    Map& set(const std::string& key, const Json& value);
    Map& setMany(const std::initializer_list<Entry>& entries);
    Map& setMany(const Map& other);
    bool remove(const std::string& key);
    Map& clear();
    Map& merge(const Map& other);                    // other jeet jata hai
    Map& update(const Map& other);                   // same as merge
    Map& setDefault(const std::string& key, const Json& value);   // sirf jab key na ho

    // ---- views ----
    std::vector<std::string> keys() const;
    std::vector<Json> values() const;
    std::vector<Entry> items() const;
    std::vector<std::string> keysSorted() const;

    // ---- transform (naya Map) ----
    Map filter(const Predicate& pred) const;
    Map reject(const Predicate& pred) const;
    Map map(const Callback& fn) const;
    Map only(const std::vector<std::string>& keys) const;
    Map except(const std::vector<std::string>& keys) const;
    Map flip() const;                                // key <-> value (string values hi)
    Map sortByKeys(bool ascending = true) const;      // Map std::map par hai -> hamesha key se sorted (ascending)
    void each(const Consumer& fn) const;
    bool hasValue(const Json& value) const;
    std::string keyOf(const Json& value) const;      // "" jab na mile

    // ---- compare ----
    bool operator==(const Map& other) const;
    bool operator!=(const Map& other) const;
};

} // namespace nova
