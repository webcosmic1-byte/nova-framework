#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iosfwd>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nova/Json/JsonError.hpp>

namespace nova {

// The kind of value a Json holds. nlohmann keeps 3 number types apart;
// we keep the same split so nothing is lost.
enum class JsonType {
    Null,
    Boolean,
    NumberInteger,
    NumberUnsigned,
    NumberFloat,
    String,
    Array,
    Object,
    Binary
};

class Json;
class JsonRef;
class JsonPointer;
class JsonIterator;
class JsonConstIterator;

// ============================================================
//  nova::Json — a JSON value
//
//  The user only ever talks to nova::Json / nova::JsonRef.
//  nlohmann is an implementation detail (it lives in src/Json/Json.cpp),
//  so the engine can be swapped later without touching user code.
//
//  Usage:
//      nova::Json j = nova::Json::parse(R"({"name":"nova","tags":["cpp"]})");
//      std::string name = j["name"].asString();
//      j["tags"].pushBack("json");
//      std::string text = j.dump(2);
// ============================================================
class Json {
private:
    struct Impl;                    // defined in src/Json/Json.cpp
    // shared_ptr (pehle unique_ptr tha): JsonRef bhi ise pin karke rakhta hai,
    // taaki owner Json marne ke baad bhi ref zinda (memory-safe) rahe.
    std::shared_ptr<Impl> impl;     // never null

    explicit Json(std::shared_ptr<Impl> p);   // defined in src/Json/Json.cpp

    friend class JsonRef;
    friend class JsonSchema;      // reads impl->j directly (no copies while validating)
    friend class JsonIterator;
    friend class JsonConstIterator;

    friend bool operator==(const Json& a, const Json& b);
    friend bool operator!=(const Json& a, const Json& b);
    friend bool operator<(const Json& a, const Json& b);
    friend bool operator<=(const Json& a, const Json& b);
    friend bool operator>(const Json& a, const Json& b);
    friend bool operator>=(const Json& a, const Json& b);
    friend std::ostream& operator<<(std::ostream& os, const Json& v);

public:
    // ---- constructors ----
    Json();                                   // null
    Json(std::nullptr_t);
    Json(bool v);
    Json(int v);
    Json(unsigned int v);
    Json(long v);
    Json(unsigned long v);
    Json(long long v);
    Json(unsigned long long v);
    Json(double v);
    Json(const char* v);                      // nullptr -> null
    Json(const std::string& v);
    Json(std::string_view v);
    Json(std::initializer_list<Json> init);   // {{"a",1}} -> object, {1,2} -> array, {} -> null
    Json(const std::vector<Json>& init);      // array
    Json(const std::map<std::string, Json>& init);   // object

    Json(const Json& other);
    Json(Json&& other);          // noexcept nahi: make_unique alloc kar sakta hai
    Json& operator=(const Json& other);
    Json& operator=(Json&& other) noexcept;
    ~Json();

    // ---- factories ----
    static Json array();                                      // empty array
    static Json array(std::initializer_list<Json> init);      // always an array
    static Json object();                                     // empty object
    static Json object(std::initializer_list<std::pair<const std::string, Json>> init);
    static Json binary(const std::vector<std::uint8_t>& bytes);
    static Json parse(const std::string& text);               // throws std::runtime_error
    static bool tryParse(const std::string& text, Json& out);
    static bool isValid(const std::string& text);             // is this valid JSON?

    // ---- type ----
    JsonType type() const;
    const char* typeName() const;             // "null", "boolean", "number", "string", "array", "object", "binary"
    bool isNull() const;
    bool isBoolean() const;
    bool isNumber() const;
    bool isNumberInteger() const;             // true for unsigned too (same as nlohmann)
    bool isNumberUnsigned() const;
    bool isNumberFloat() const;
    bool isString() const;
    bool isArray() const;
    bool isObject() const;
    bool isBinary() const;
    bool isStructured() const;                // array or object
    bool isPrimitive() const;                 // not array / object

    // ---- size ----
    std::size_t size() const;
    bool empty() const;
    std::size_t count(const std::string& key) const;   // 1 if the key exists, else 0

    // ---- element access (non-const -> JsonRef, so it can be written to) ----
    JsonRef operator[](const std::string& key);
    JsonRef operator[](const char* key);
    JsonRef operator[](std::size_t index);

    // any other integral type (int, long, unsigned, ...): same as size_t,
    // but a negative value is rejected instead of wrapping around.
    template <typename T, typename std::enable_if<std::is_integral<T>::value &&
                                                  !std::is_same<T, bool>::value, int>::type = 0>
    JsonRef operator[](T index);

    Json operator[](const std::string& key) const;    // copy, null when missing
    Json operator[](const char* key) const;
    Json operator[](std::size_t index) const;

    template <typename T, typename std::enable_if<std::is_integral<T>::value &&
                                                  !std::is_same<T, bool>::value, int>::type = 0>
    Json operator[](T index) const;

    JsonRef at(const std::string& key);                // throws nova::JsonRangeError (std::runtime_error se)
    JsonRef at(std::size_t index);
    Json at(const std::string& key) const;
    Json at(std::size_t index) const;

    JsonRef atPointer(const std::string& pointer);     // JSON pointer: "/a/b/0"
    Json atPointer(const std::string& pointer) const;
    bool containsPointer(const std::string& pointer) const;

    JsonRef atPointer(const JsonPointer& pointer);     // same, with a JsonPointer
    Json atPointer(const JsonPointer& pointer) const;
    bool containsPointer(const JsonPointer& pointer) const;

    JsonRef operator[](const JsonPointer& pointer);    // j["/a/b"] through a pointer
    Json operator[](const JsonPointer& pointer) const;

    Json value(const std::string& key, const Json& defaultValue) const;
    Json value(std::size_t index, const Json& defaultValue) const;

    JsonRef front();
    JsonRef back();
    Json front() const;
    Json back() const;

    bool contains(const std::string& key) const;
    bool contains(std::size_t index) const;
    std::optional<Json> find(const std::string& key) const;

    // ---- modify ----
    void pushBack(const Json& v);
    void pushBack(Json&& v);
    template <typename... Args>
    JsonRef emplaceBack(Args&&... args);
    void popBack();
    void insert(std::size_t index, const Json& v);
    std::size_t erase(const std::string& key);        // number of removed keys (0 or 1)
    void erase(std::size_t index);
    void clear();
    void swap(Json& other);

    void update(const Json& other);                   // merge objects, recursively
    void mergePatch(const Json& patch);               // RFC 7396
    void patch(const Json& patch);                    // RFC 6902
    Json diff(const Json& other) const;               // JSON Patch that turns *this into other
    Json flatten() const;
    Json unflatten() const;

    // ---- walking ----
    std::vector<std::string> keys() const;
    std::vector<Json> values() const;
    std::vector<std::pair<std::string, Json>> items() const;

    // ---- iteration ----
    //   for (nova::JsonRef v : j)            // array elements / object values
    //   for (auto it = j.begin(); it != j.end(); ++it)  it.key()
    JsonIterator begin();
    JsonIterator end();
    JsonConstIterator begin() const;
    JsonConstIterator end() const;

    // ---- text ----
    std::string dump(int indent = -1, bool ensureAscii = false) const;
    std::string toString() const;                     // same as dump()

    // ---- typed access (throws std::runtime_error on the wrong type) ----
    int toInt() const;
    long long toLong() const;
    unsigned long long toULongLong() const;
    double toDouble() const;
    bool toBool() const;
    std::string asString() const;
    std::vector<Json> getArray() const;
    std::map<std::string, Json> getObject() const;
    std::vector<std::uint8_t> getBinary() const;

    template <typename T>
    T get() const {
        if constexpr (std::is_same_v<T, bool>) return toBool();
        else if constexpr (std::is_same_v<T, std::string>) return asString();
        else if constexpr (std::is_same_v<T, std::vector<Json>>) return getArray();
        else if constexpr (std::is_same_v<T, std::map<std::string, Json>>) return getObject();
        else if constexpr (std::is_same_v<T, double>) return toDouble();
        else if constexpr (std::is_same_v<T, float>) return static_cast<float>(toDouble());
        else if constexpr (std::is_unsigned_v<T>) {
            const unsigned long long v = toULongLong();   // full unsigned range
            if (v > static_cast<unsigned long long>(std::numeric_limits<T>::max()))
                throw JsonRangeError("nova::Json::get<T>: value out of range");
            return static_cast<T>(v);
        }
        else if constexpr (std::is_integral_v<T>) {
            const long long v = toLong();                 // signed: throws outside long long
            if (v < static_cast<long long>(std::numeric_limits<T>::min()) ||
                v > static_cast<long long>(std::numeric_limits<T>::max()))
                throw JsonRangeError("nova::Json::get<T>: value out of range");
            return static_cast<T>(v);
        }
        else static_assert(sizeof(T) == 0, "nova::Json::get<T>: unsupported type");
    }
};

// handy names for the two container shapes
using JsonArray = std::vector<Json>;
using JsonObject = std::map<std::string, Json>;

// ============================================================
//  nova::JsonRef — a reference to one value inside a Json
//
//  It is what j["key"], j[0], j.at(...) return, so that
//  j["key"] = 5 and j["a"]["b"] = 1 work in place.
//  It converts to Json (a copy) and forwards every read method.
// ============================================================

// Ek kadam: object ka key ya array ka index. JsonRef apna raasta (path)
// isi se banata hai, taaki node har baar root se dobara resolve ho.
// (Public detail type — JsonRef/JsonIterator dono ise use karte hain.)
namespace json_ref_detail {

struct Step {
    bool isIndex = false;
    std::size_t index = 0;
    std::string key;

    static Step atKey(const std::string& k)
    {
        Step s;
        s.key = k;
        return s;
    }
    static Step atIndex(std::size_t i)
    {
        Step s;
        s.isIndex = true;
        s.index = i;
        return s;
    }
    bool operator==(const Step& other) const
    {
        if (isIndex != other.isIndex) return false;
        return isIndex ? index == other.index : key == other.key;
    }
    bool operator!=(const Step& other) const { return !(*this == other); }
};

} // namespace json_ref_detail

class JsonRef {
private:
    // Pehle yahan ek raw `void* node` tha — nlohmann array ka element reallocate
    // hone par (pushBack/insert) ya owner Json marne par wo dangle karta tha.
    // Ab owner ka shared_ptr + root se path rakhte hain, aur node har access par
    // path se resolve hota hai — isliye ref realloc/move/destroy ke baad bhi safe.
    std::shared_ptr<Json::Impl> owner;
    std::vector<json_ref_detail::Step> path;

    JsonRef(std::shared_ptr<Json::Impl> o, std::vector<json_ref_detail::Step> p)
        : owner(std::move(o)), path(std::move(p)) {}

    // path se node nikalo (defined in src/Json/Json.cpp). create=true -> missing
    // key/index bana deta hai (nlohmann operator[] jaisa), false -> missing par throw.
    void* nodePtr(bool create) const;

    // path me ek step jod kar naya ref (node banana/resolve karna caller ka kaam)
    JsonRef child(const json_ref_detail::Step& s) const
    {
        std::vector<json_ref_detail::Step> p = path;
        p.push_back(s);
        return JsonRef(owner, std::move(p));
    }

    friend class Json;
    friend class JsonIterator;
    friend class JsonConstIterator;

public:
    JsonRef(const JsonRef&) = default;

    // ---- write ----
    // Sirf ye do overload: int/string/bool/null sab Json ke constructor se aate hain.
    // Alag `operator=(bool)` ya `operator=(std::nullptr_t)` mat add karo - wo
    // `j["x"] = 2` / `j["x"] = "s"` ko bhi bool me badal deta hai (int -> bool
    // standard conversion, Json tak user-defined conversion se behtar).
    JsonRef& operator=(const Json& v);
    JsonRef& operator=(const JsonRef& other);

    // ---- nested access ----
    JsonRef operator[](const std::string& key);
    JsonRef operator[](const char* key);
    JsonRef operator[](std::size_t index);

    template <typename T, typename std::enable_if<std::is_integral<T>::value &&
                                                  !std::is_same<T, bool>::value, int>::type = 0>
    JsonRef operator[](T index) {
        if constexpr (std::is_signed<T>::value) {
            if (index < 0) throw JsonRangeError("nova::Json::operator[]: negative index");
        }
        return (*this)[static_cast<std::size_t>(index)];
    }

    JsonRef at(const std::string& key);
    JsonRef at(std::size_t index);
    JsonRef atPointer(const std::string& pointer);
    JsonRef atPointer(const JsonPointer& pointer);
    JsonRef operator[](const JsonPointer& pointer);
    JsonRef front();
    JsonRef back();

    // ---- read: as a Json copy ----
    Json get() const;
    operator Json() const;

    JsonType type() const;
    const char* typeName() const;
    bool isNull() const;
    bool isBoolean() const;
    bool isNumber() const;
    bool isNumberInteger() const;
    bool isNumberUnsigned() const;
    bool isNumberFloat() const;
    bool isString() const;
    bool isArray() const;
    bool isObject() const;
    bool isBinary() const;
    bool isStructured() const;
    bool isPrimitive() const;

    std::size_t size() const;
    bool empty() const;
    std::size_t count(const std::string& key) const;
    bool contains(const std::string& key) const;
    bool contains(std::size_t index) const;
    bool containsPointer(const std::string& pointer) const;
    bool containsPointer(const JsonPointer& pointer) const;
    Json value(const std::string& key, const Json& defaultValue) const;
    Json value(std::size_t index, const Json& defaultValue) const;
    std::optional<Json> find(const std::string& key) const;

    std::vector<std::string> keys() const;
    std::vector<Json> values() const;
    std::vector<std::pair<std::string, Json>> items() const;

    JsonIterator begin();
    JsonIterator end();
    JsonConstIterator begin() const;
    JsonConstIterator end() const;

    std::string dump(int indent = -1, bool ensureAscii = false) const;
    std::string toString() const;

    int toInt() const;
    long long toLong() const;
    unsigned long long toULongLong() const;
    double toDouble() const;
    bool toBool() const;
    std::string asString() const;
    std::vector<Json> getArray() const;
    std::map<std::string, Json> getObject() const;
    std::vector<std::uint8_t> getBinary() const;

    Json diff(const Json& other) const;
    Json flatten() const;
    Json unflatten() const;

    template <typename T>
    T get() const { return get().get<T>(); }

    // ---- write (chained on the referenced value) ----
    JsonRef& pushBack(const Json& v);
    template <typename... Args>
    JsonRef emplaceBack(Args&&... args) {
        pushBack(Json(std::forward<Args>(args)...));
        return back();     // the new element, same as Json::emplaceBack
    }
    JsonRef& popBack();
    JsonRef& insert(std::size_t index, const Json& v);
    JsonRef& erase(const std::string& key);
    JsonRef& erase(std::size_t index);
    JsonRef& clear();
    JsonRef& update(const Json& other);
    JsonRef& mergePatch(const Json& patch);
    JsonRef& patch(const Json& patch);

    // ---- compare ----
    bool operator==(const Json& other) const;
    bool operator!=(const Json& other) const;
};

// ---- compare two Json values ----
bool operator==(const Json& a, const Json& b);
bool operator!=(const Json& a, const Json& b);
bool operator<(const Json& a, const Json& b);
bool operator<=(const Json& a, const Json& b);
bool operator>(const Json& a, const Json& b);
bool operator>=(const Json& a, const Json& b);

std::ostream& operator<<(std::ostream& os, const Json& v);

// ============================================================
//  Iterators
//
//      for (nova::JsonRef v : j)                       // elements / values
//      for (auto it = j.begin(); it != j.end(); ++it)  it.key(), *it
//
//  *it of JsonIterator is a JsonRef (write through it);
//  *it of JsonConstIterator is a Json copy.
//  key() is the object key, or "" for array elements.
// ============================================================
class JsonIterator {
private:
    // container pointer ki jagah owner + path (JsonRef jaisa hi) — iterator ke
    // through bhi value resolve hoti hai, isliye realloc ke baad bhi safe.
    std::shared_ptr<Json::Impl> owner;
    std::vector<json_ref_detail::Step> path;
    std::size_t index;

    JsonIterator(std::shared_ptr<Json::Impl> o, std::vector<json_ref_detail::Step> p, std::size_t i)
        : owner(std::move(o)), path(std::move(p)), index(i) {}
    friend class Json;
    friend class JsonRef;

public:
    JsonRef operator*() const;
    JsonIterator& operator++();
    JsonIterator operator++(int);
    bool operator==(const JsonIterator& other) const;
    bool operator!=(const JsonIterator& other) const;
    const std::string& key() const;
};

class JsonConstIterator {
private:
    const void* container;
    std::size_t index;

    JsonConstIterator(const void* c, std::size_t i) : container(c), index(i) {}
    friend class Json;
    friend class JsonRef;

public:
    Json operator*() const;
    JsonConstIterator& operator++();
    JsonConstIterator operator++(int);
    bool operator==(const JsonConstIterator& other) const;
    bool operator!=(const JsonConstIterator& other) const;
    const std::string& key() const;
};

// defined here: JsonRef is complete now
template <typename... Args>
JsonRef Json::emplaceBack(Args&&... args)
{
    pushBack(Json(std::forward<Args>(args)...));
    return back();
}

template <typename T, typename std::enable_if<std::is_integral<T>::value &&
                                              !std::is_same<T, bool>::value, int>::type>
JsonRef Json::operator[](T index)
{
    if constexpr (std::is_signed<T>::value) {
        if (index < 0) throw JsonRangeError("nova::Json::operator[]: negative index");
    }
    return (*this)[static_cast<std::size_t>(index)];
}

template <typename T, typename std::enable_if<std::is_integral<T>::value &&
                                              !std::is_same<T, bool>::value, int>::type>
Json Json::operator[](T index) const
{
    if constexpr (std::is_signed<T>::value) {
        if (index < 0) return Json();
    }
    return (*this)[static_cast<std::size_t>(index)];
}

} // namespace nova
