#pragma once

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Array — Laravel Collection jaisa list (Json values ka)
//
//  Usage:
//      nova::Array a = {3, 1, 2};
//      a.sortAsc();                       // {1, 2, 3}
//      a.map([](const nova::Json& v) { return v.toInt() * 2; });
//      a.filter([](const nova::Json& v) { return v.toInt() > 1; });
//      a.join(", ");                      // "1, 2, 3"
//
//  Har value ek nova::Json hai, isliye number / string / object
//  sab ek hi list me chalte hain. Chain karna ho to
//  Array ke methods naya Array return karte hain.
// ============================================================
class Array {
public:
    using Value = Json;
    using Callback = std::function<Json(const Json&)>;
    using IndexedCallback = std::function<Json(const Json&, std::size_t)>;
    using Predicate = std::function<bool(const Json&)>;
    using Reducer = std::function<Json(const Json&, const Json&)>;
    using Comparator = std::function<bool(const Json&, const Json&)>;
    using Consumer = std::function<void(const Json&)>;
    using IndexedConsumer = std::function<void(const Json&, std::size_t)>;

private:
    std::vector<Json> items_;

    static double numberOf(const Json& value);
    static std::string textOf(const Json& value);
    static Json fieldOf(const Json& item, const std::string& key);

public:
    // ---- construction ----
    Array();
    Array(std::initializer_list<Json> init);
    explicit Array(std::vector<Json> items);

    static Array make(std::initializer_list<Json> init);
    static Array fromJson(const Json& json);                 // Json array -> Array (warna khali)
    static Array range(int start, int end, int step = 1);    // {1,2,3} jaisa
    static Array repeat(const Json& value, std::size_t times);
    static Array fill(const Json& value, std::size_t times);

    Json toJson() const;                                     // Json array
    std::vector<Json> toVector() const;
    std::string toString() const;                            // "1, 2, 3"
    std::string join(const std::string& separator = ", ") const;
    std::string implode(const std::string& separator = ", ") const;

    // ---- size / access ----
    std::size_t size() const;
    std::size_t count() const;
    std::size_t length() const;
    bool isEmpty() const;
    bool isNotEmpty() const;

    Json get(std::size_t index, const Json& defaultValue = Json()) const;
    Json at(std::size_t index) const;                        // throws std::out_of_range
    Json first(const Json& defaultValue = Json()) const;
    Json last(const Json& defaultValue = Json()) const;
    Json operator[](std::size_t index) const;
    Json front() const;
    Json back() const;
    bool has(std::size_t index) const;

    bool contains(const Json& value) const;
    long long indexOf(const Json& value) const;              // -1 = nahi mila
    long long lastIndexOf(const Json& value) const;

    // ---- change (in place) ----
    Array& set(std::size_t index, const Json& value);
    Array& push(const Json& value);
    Array& append(const Json& value);
    Array& pushBack(const Json& value);
    Array& prepend(const Json& value);
    Json pop();
    Json shift();
    Array& unshift(const Json& value);
    Array& insert(std::size_t index, const Json& value);
    bool remove(std::size_t index);
    bool removeValue(const Json& value);
    Array& clear();
    Array& resize(std::size_t size, const Json& fill = Json());
    Array& swap(std::size_t a, std::size_t b);
    Array splice(std::size_t index, std::size_t count = 1);  // nikalta hai, nikaley hue wapas

    // ---- transform (naya Array) ----
    Array map(const Callback& fn) const;
    Array mapIndexed(const IndexedCallback& fn) const;
    Array filter(const Predicate& pred) const;
    Array reject(const Predicate& pred) const;
    void each(const Consumer& fn) const;
    void eachIndexed(const IndexedConsumer& fn) const;
    Json reduce(const Reducer& fn, const Json& initial = Json()) const;
    bool every(const Predicate& pred) const;
    bool some(const Predicate& pred) const;
    bool none(const Predicate& pred) const;
    Json find(const Predicate& pred, const Json& defaultValue = Json()) const;
    long long findIndex(const Predicate& pred) const;        // -1 = nahi mila
    Json firstWhere(const Predicate& pred, const Json& defaultValue = Json()) const;
    Json lastWhere(const Predicate& pred, const Json& defaultValue = Json()) const;

    Array pluck(const std::string& key) const;
    Array where(const std::string& key, const Json& value) const;
    Array whereIn(const std::string& key, const Array& values) const;
    Array whereNotIn(const std::string& key, const Array& values) const;

    Array sortAsc() const;
    Array sortDesc() const;
    Array sort() const;
    Array sortBy(const std::string& key) const;
    Array sortByDesc(const std::string& key) const;
    Array sortWith(const Comparator& less) const;
    Array reverse() const;
    Array unique() const;
    Array uniqueBy(const std::string& key) const;
    Array slice(std::size_t start, long long length = -1) const;
    Array take(std::size_t count) const;
    Array skip(std::size_t count) const;
    Array chunk(std::size_t size) const;                     // Array of Json arrays
    Array flatten() const;
    Array flatMap(const Callback& fn) const;
    Array merge(const Array& other) const;
    Array concat(const Array& other) const;
    Array diff(const Array& other) const;
    Array intersect(const Array& other) const;
    Array unionWith(const Array& other) const;
    Array zip(const Array& other) const;                     // {{a,b}, {c,d}}
    std::pair<Array, Array> partition(const Predicate& pred) const;
    Json groupBy(const std::string& key) const;              // {"k": [...]}
    Json keyBy(const std::string& key) const;
    Json countBy(const std::string& key) const;

    // ---- numbers ----
    double sum(const std::string& key = "") const;
    double avg(const std::string& key = "") const;
    double average(const std::string& key = "") const;
    Json min(const std::string& key = "") const;
    Json max(const std::string& key = "") const;
    double median(const std::string& key = "") const;

    // ---- random ----
    Json random() const;                                     // ek element (khali -> null)
    Array sample(std::size_t count) const;
    Array shuffle() const;
    Array rotate(long long steps) const;

    // ---- compare ----
    bool operator==(const Array& other) const;
    bool operator!=(const Array& other) const;
};

} // namespace nova
