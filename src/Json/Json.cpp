#include <nova/Json/Json.hpp>

#include <nlohmann/json.hpp>   // fetched by CMake (FetchContent), private to the library

#include <nova/Json/JsonPointer.hpp>

#include <algorithm>
#include <limits>
#include <new>
#include <ostream>
#include <stdexcept>
#include <utility>

#include "JsonImpl.hpp"

namespace nova {

Json::Json(std::unique_ptr<Impl> p) : impl(std::move(p)) {}

namespace {

JsonType typeOf(const nlohmann::json& value)
{
    if (value.is_null()) return JsonType::Null;
    if (value.is_boolean()) return JsonType::Boolean;
    if (value.is_number_unsigned()) return JsonType::NumberUnsigned;
    if (value.is_number_integer()) return JsonType::NumberInteger;
    if (value.is_number_float()) return JsonType::NumberFloat;
    if (value.is_string()) return JsonType::String;
    if (value.is_binary()) return JsonType::Binary;
    if (value.is_array()) return JsonType::Array;
    return JsonType::Object;
}

// Builds a nlohmann json_pointer; bad pointer text -> JsonPointerError.
nlohmann::json::json_pointer makePointer(const std::string& text)
{
    try {
        return nlohmann::json::json_pointer(text);
    } catch (const nlohmann::json::exception& e) {
        throw JsonPointerError(e.what());
    }
}

// nlohmann ka parser recursive-descent hai aur koi depth cap nahi lagata —
// [[[[... (kuch lakh bytes) stack blow kar deta hai (SIGSEGV, JsonParseError nahi).
// Isliye parse se pehle raw text ka nesting depth gin kar reject karte hain.
const std::size_t kMaxParseDepth = 512;

void checkNestingDepth(const std::string& text)
{
    std::size_t depth = 0;
    std::size_t deepest = 0;
    bool inString = false;
    bool escaped = false;
    for (char c : text) {
        if (inString) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') {
            inString = true;
        } else if (c == '[' || c == '{') {
            if (++depth > deepest) deepest = depth;
            if (deepest > kMaxParseDepth) {
                throw JsonParseError("nova::Json::parse: nesting depth " +
                                     std::to_string(kMaxParseDepth) + " se zyada hai");
            }
        } else if ((c == ']' || c == '}') && depth > 0) {
            --depth;
        }
    }
}

nlohmann::json* nodeOf(void* p) { return static_cast<nlohmann::json*>(p); }
const nlohmann::json* nodeOf(const void* p) { return static_cast<const nlohmann::json*>(p); }

// Runs fn and turns nlohmann's exceptions into nova::Json* errors,
// so that no nlohmann type ever reaches the user.
template <typename Fn>
auto guarded(Fn&& fn) -> decltype(fn())
{
    try {
        return fn();
    } catch (const nlohmann::json::parse_error& e) {
        throw JsonParseError(e.what());
    } catch (const nlohmann::json::type_error& e) {
        throw JsonTypeError(e.what());
    } catch (const nlohmann::json::out_of_range& e) {
        throw JsonRangeError(e.what());
    } catch (const nlohmann::json::exception& e) {
        throw JsonError(e.what());
    }
}

// RFC 6902 patch ke har op ka parent (path ka aakhri token chhod kar) object/array
// hona chahiye — warna nlohmann operation_add me JSON_ASSERT(false) (abort) ya
// operation_remove me silent no-op hota hai. Remove/replace/test ka target bhi hona chahiye.
//
// Patch ke ops SEQUENTIAL hote hain (RFC 6902 §3): har op pichhle ops ke baad wale
// document par lagta hai. Isliye validation bhi "doc" ko op-dar-op apply karte hue
// chalti hai — pehle sab ops original document par check hote the, isliye
// add /a ke baad add /a/b (ya add /x ke baad replace /x) galat tarike se throw karta tha.
void validatePatchOps(nlohmann::json& doc, const nlohmann::json& patch)
{
    if (!patch.is_array()) throw JsonTypeError("nova::Json::patch: patch must be an array of objects");
    for (const auto& op : patch) {
        if (!op.is_object()) throw JsonTypeError("nova::Json::patch: patch entry object hona chahiye");
        if (!op.contains("op") || !op["op"].is_string()) throw JsonTypeError("nova::Json::patch: op missing");
        if (!op.contains("path") || !op["path"].is_string()) throw JsonTypeError("nova::Json::patch: path missing");
        const std::string kind = op["op"].get<std::string>();
        const nlohmann::json::json_pointer ptr(op["path"].get<std::string>());
        if (!ptr.empty()) {
            const nlohmann::json::json_pointer parent = ptr.parent_pointer();
            const nlohmann::json& pnode = parent.empty() ? doc : doc.at(parent);
            if (!pnode.is_object() && !pnode.is_array()) {
                throw JsonTypeError("nova::Json::patch: op '" + kind + "' ka parent object/array nahi hai");
            }
        }
        if (kind == "remove" || kind == "replace" || kind == "test") {
            if (!doc.contains(ptr)) throw JsonRangeError("nova::Json::patch: path maujood nahi: " + ptr.to_string());
        }
        if (kind == "move" || kind == "copy") {
            if (!op.contains("from") || !op["from"].is_string()) throw JsonTypeError("nova::Json::patch: from missing");
            const nlohmann::json::json_pointer from(op["from"].get<std::string>());
            if (!from.empty()) {
                const nlohmann::json::json_pointer fromParent = from.parent_pointer();
                const nlohmann::json& fnode = fromParent.empty() ? doc : doc.at(fromParent);
                if (!fnode.is_object() && !fnode.is_array()) {
                    throw JsonTypeError("nova::Json::patch: op '" + kind + "' ka from-parent object/array nahi hai");
                }
            }
            if (kind == "move" && !doc.contains(from)) {
                throw JsonRangeError("nova::Json::patch: from path maujood nahi: " + from.to_string());
            }
            // RFC 6902 §4.4: "move" me from, path ka proper prefix nahi ho sakta
            // (from /a, path /a/b -> nlohmann /a hata kar uski value /a/b me daal deta tha).
            // "copy" ke liye ye legal hai, isliye wahan check nahi.
            if (kind == "move") {
                const std::string fromStr = from.to_string();
                const std::string pathStr = ptr.to_string();
                if (fromStr.size() < pathStr.size() && pathStr[fromStr.size()] == '/' &&
                    pathStr.compare(0, fromStr.size(), fromStr) == 0) {
                    throw JsonRangeError("nova::Json::patch: move me from, path ka prefix nahi ho sakta: " +
                                         from.to_string() + " -> " + ptr.to_string());
                }
            }
        }
        // op valid hai -> ab ise apply kar do, taaki agla op isi updated document par
        // validate ho (aur caller ko wahi final document mil jaye)
        doc = doc.patch(nlohmann::json::array({op}));
    }
}

} // namespace

// ============================================================
//  constructors
// ============================================================

Json::Json() : impl(std::make_unique<Impl>()) {}
Json::Json(std::nullptr_t) : impl(std::make_unique<Impl>(nlohmann::json(nullptr))) {}
Json::Json(bool v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(int v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(unsigned int v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(long v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(unsigned long v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(long long v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(unsigned long long v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(double v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(const char* v) : impl(std::make_unique<Impl>(v ? nlohmann::json(v) : nlohmann::json(nullptr))) {}
Json::Json(const std::string& v) : impl(std::make_unique<Impl>(nlohmann::json(v))) {}
Json::Json(std::string_view v) : impl(std::make_unique<Impl>(nlohmann::json(std::string(v)))) {}

// nlohmann's rule: {{"a",1}} is an object, {1,2,3} is an array, {} is null.
Json::Json(std::initializer_list<Json> init) : impl(std::make_unique<Impl>())
{
    if (init.size() == 0) {
        impl->j = nullptr;
        return;
    }

    bool allPairs = true;
    for (const Json& v : init) {
        if (!v.impl->j.is_array() || v.impl->j.size() != 2 || !v.impl->j[0].is_string()) {
            allPairs = false;
            break;
        }
    }

    if (allPairs) {
        impl->j = nlohmann::json::object();
        for (const Json& v : init) impl->j[v.impl->j[0].get<std::string>()] = v.impl->j[1];
    } else {
        impl->j = nlohmann::json::array();
        for (const Json& v : init) impl->j.push_back(v.impl->j);
    }
}

Json::Json(const std::vector<Json>& init) : impl(std::make_unique<Impl>())
{
    impl->j = nlohmann::json::array();
    for (const Json& v : init) impl->j.push_back(v.impl->j);
}

Json::Json(const std::map<std::string, Json>& init) : impl(std::make_unique<Impl>())
{
    impl->j = nlohmann::json::object();
    for (const auto& kv : init) impl->j[kv.first] = kv.second.impl->j;
}

Json::Json(const Json& other) : impl(std::make_unique<Impl>(other.impl->j)) {}
Json::Json(Json&& other) : impl(std::make_unique<Impl>(std::move(other.impl->j))) {}
Json& Json::operator=(const Json& other)
{
    if (this != &other) impl->j = other.impl->j;
    return *this;
}
Json& Json::operator=(Json&& other) noexcept
{
    if (this != &other) impl->j = std::move(other.impl->j);
    return *this;
}
Json::~Json() = default;

// ============================================================
//  factories
// ============================================================

Json Json::array()
{
    Json r;
    r.impl->j = nlohmann::json::array();
    return r;
}

Json Json::array(std::initializer_list<Json> init)
{
    Json r;
    r.impl->j = nlohmann::json::array();
    for (const Json& v : init) r.impl->j.push_back(v.impl->j);
    return r;
}

Json Json::object()
{
    Json r;
    r.impl->j = nlohmann::json::object();
    return r;
}

Json Json::object(std::initializer_list<std::pair<const std::string, Json>> init)
{
    Json r;
    r.impl->j = nlohmann::json::object();
    for (const auto& kv : init) r.impl->j[kv.first] = kv.second.impl->j;
    return r;
}

Json Json::binary(const std::vector<std::uint8_t>& bytes)
{
    return Json(std::make_unique<Impl>(nlohmann::json::binary(bytes)));
}

Json Json::parse(const std::string& text)
{
    checkNestingDepth(text);
    try {
        return Json(std::make_unique<Impl>(nlohmann::json::parse(text)));
    } catch (const nlohmann::json::exception& e) {
        throw JsonParseError(e.what());
    }
}

bool Json::tryParse(const std::string& text, Json& out)
{
    try {
        checkNestingDepth(text);
        out = Json(std::make_unique<Impl>(nlohmann::json::parse(text)));
        return true;
    } catch (...) {
        return false;
    }
}

bool Json::isValid(const std::string& text)
{
    try {
        checkNestingDepth(text);
    } catch (const JsonError&) {
        return false;
    }
    return nlohmann::json::accept(text);
}

// ============================================================
//  type
// ============================================================

JsonType Json::type() const { return typeOf(impl->j); }
const char* Json::typeName() const { return impl->j.type_name(); }

bool Json::isNull() const { return impl->j.is_null(); }
bool Json::isBoolean() const { return impl->j.is_boolean(); }
bool Json::isNumber() const { return impl->j.is_number(); }
bool Json::isNumberInteger() const { return impl->j.is_number_integer(); }
bool Json::isNumberUnsigned() const { return impl->j.is_number_unsigned(); }
bool Json::isNumberFloat() const { return impl->j.is_number_float(); }
bool Json::isString() const { return impl->j.is_string(); }
bool Json::isArray() const { return impl->j.is_array(); }
bool Json::isObject() const { return impl->j.is_object(); }
bool Json::isBinary() const { return impl->j.is_binary(); }
bool Json::isStructured() const { return impl->j.is_structured(); }
bool Json::isPrimitive() const { return impl->j.is_primitive(); }

// ============================================================
//  size
// ============================================================

std::size_t Json::size() const { return impl->j.size(); }
bool Json::empty() const { return impl->j.empty(); }
std::size_t Json::count(const std::string& key) const { return impl->j.is_object() ? impl->j.count(key) : 0; }

// ============================================================
//  element access
// ============================================================

JsonRef Json::operator[](const std::string& key)
{
    return guarded([&] { return JsonRef(&impl->j[key]); });
}

JsonRef Json::operator[](const char* key)
{
    return (*this)[std::string(key ? key : "")];
}

JsonRef Json::operator[](std::size_t index)
{
    return guarded([&] {
        // nlohmann array ko index+1 tak grow karta hai (arr[0] = 10 empty array
        // par bhi chalta hai). Par index == SIZE_MAX par idx+1 wrap ho jata hai
        // -> vector out-of-bounds crash. Aisa index reject karo.
        if (index == std::numeric_limits<std::size_t>::max()) {
            throw JsonRangeError("nova::Json::operator[]: index out of range");
        }
        try {
            return JsonRef(&impl->j[index]);
        } catch (const std::bad_alloc&) {
            throw JsonRangeError("nova::Json::operator[]: index too large");
        } catch (const std::length_error&) {
            throw JsonRangeError("nova::Json::operator[]: index too large");
        }
    });
}

Json Json::operator[](const std::string& key) const
{
    if (!impl->j.is_object()) return Json();
    const auto it = impl->j.find(key);
    return it == impl->j.end() ? Json() : Json(std::make_unique<Impl>(*it));
}

Json Json::operator[](const char* key) const
{
    return (*this)[std::string(key ? key : "")];
}

Json Json::operator[](std::size_t index) const
{
    if (!impl->j.is_array() || index >= impl->j.size()) return Json();
    return Json(std::make_unique<Impl>(impl->j[index]));
}

JsonRef Json::at(const std::string& key)
{
    return guarded([&] { return JsonRef(&impl->j.at(key)); });
}

JsonRef Json::at(std::size_t index)
{
    return guarded([&] { return JsonRef(&impl->j.at(index)); });
}

Json Json::at(const std::string& key) const
{
    return guarded([&] { return Json(std::make_unique<Impl>(impl->j.at(key))); });
}

Json Json::at(std::size_t index) const
{
    return guarded([&] { return Json(std::make_unique<Impl>(impl->j.at(index))); });
}

JsonRef Json::atPointer(const std::string& pointer)
{
    const auto ptr = makePointer(pointer);
    return guarded([&] { return JsonRef(&impl->j.at(ptr)); });   // at() throws, it does not create
}

Json Json::atPointer(const std::string& pointer) const
{
    const auto ptr = makePointer(pointer);
    return guarded([&] { return Json(std::make_unique<Impl>(impl->j.at(ptr))); });
}

bool Json::containsPointer(const std::string& pointer) const
{
    const auto ptr = makePointer(pointer);
    return guarded([&] { return impl->j.contains(ptr); });
}

JsonRef Json::atPointer(const JsonPointer& pointer)
{
    return atPointer(pointer.toString());
}

Json Json::atPointer(const JsonPointer& pointer) const
{
    return atPointer(pointer.toString());
}

bool Json::containsPointer(const JsonPointer& pointer) const
{
    return containsPointer(pointer.toString());
}

JsonRef Json::operator[](const JsonPointer& pointer)
{
    return atPointer(pointer.toString());
}

Json Json::operator[](const JsonPointer& pointer) const
{
    return atPointer(pointer.toString());
}

Json Json::value(const std::string& key, const Json& defaultValue) const
{
    if (!impl->j.is_object()) return defaultValue;
    const auto it = impl->j.find(key);
    return it == impl->j.end() ? defaultValue : Json(std::make_unique<Impl>(*it));
}

Json Json::value(std::size_t index, const Json& defaultValue) const
{
    if (!impl->j.is_array() || index >= impl->j.size()) return defaultValue;
    return Json(std::make_unique<Impl>(impl->j[index]));
}

JsonRef Json::front()
{
    return guarded([&] {
        if (!impl->j.is_array() && !impl->j.is_object()) {
            throw JsonRangeError("nova::Json::front: not a container");
        }
        if (impl->j.empty()) throw JsonRangeError("nova::Json::front: empty");
        return JsonRef(&impl->j.front());
    });
}

JsonRef Json::back()
{
    return guarded([&] {
        if (!impl->j.is_array() && !impl->j.is_object()) {
            throw JsonRangeError("nova::Json::back: not a container");
        }
        if (impl->j.empty()) throw JsonRangeError("nova::Json::back: empty");
        return JsonRef(&impl->j.back());
    });
}

Json Json::front() const
{
    return guarded([&] {
        if (!impl->j.is_array() && !impl->j.is_object()) {
            throw JsonRangeError("nova::Json::front: not a container");
        }
        if (impl->j.empty()) throw JsonRangeError("nova::Json::front: empty");
        return Json(std::make_unique<Impl>(impl->j.front()));
    });
}

Json Json::back() const
{
    return guarded([&] {
        if (!impl->j.is_array() && !impl->j.is_object()) {
            throw JsonRangeError("nova::Json::back: not a container");
        }
        if (impl->j.empty()) throw JsonRangeError("nova::Json::back: empty");
        return Json(std::make_unique<Impl>(impl->j.back()));
    });
}

bool Json::contains(const std::string& key) const
{
    return impl->j.contains(key);
}

bool Json::contains(std::size_t index) const
{
    return impl->j.is_array() && index < impl->j.size();
}

std::optional<Json> Json::find(const std::string& key) const
{
    if (!impl->j.is_object()) return std::nullopt;
    const auto it = impl->j.find(key);
    if (it == impl->j.end()) return std::nullopt;
    return Json(std::make_unique<Impl>(*it));
}

// ============================================================
//  modify
// ============================================================

void Json::pushBack(const Json& v)
{
    guarded([&] { impl->j.push_back(v.impl->j); });
}

void Json::pushBack(Json&& v)
{
    guarded([&] { impl->j.push_back(std::move(v.impl->j)); });
}

void Json::popBack()
{
    guarded([&] {
        if (!impl->j.is_array() || impl->j.empty()) throw JsonRangeError("nova::Json::popBack: not a non-empty array");
        impl->j.erase(impl->j.size() - 1);
    });
}

void Json::insert(std::size_t index, const Json& v)
{
    guarded([&] {
        if (!impl->j.is_array()) throw JsonTypeError("nova::Json::insert: value is not an array");
        if (index > impl->j.size()) throw JsonRangeError("nova::Json::insert: index out of range");
        impl->j.insert(impl->j.begin() + static_cast<std::ptrdiff_t>(index), v.impl->j);
    });
}

std::size_t Json::erase(const std::string& key)
{
    return guarded([&] { return impl->j.erase(key); });
}

void Json::erase(std::size_t index)
{
    guarded([&] { impl->j.erase(index); });
}

void Json::clear() { impl->j.clear(); }

void Json::swap(Json& other) { impl->j.swap(other.impl->j); }

void Json::update(const Json& other)
{
    // nlohmann ka update() default me non-recursive hai (object ko poora replace kar deta hai).
    // Header ka wada "merge objects, recursively" hai, isliye merge_objects = true.
    guarded([&] { impl->j.update(other.impl->j, true); });
}

void Json::mergePatch(const Json& patch)
{
    guarded([&] { impl->j.merge_patch(patch.impl->j); });
}

void Json::patch(const Json& patch)
{
    // nlohmann's patch() is const: it returns the patched copy.
    // Root replace (path "") scalar document par bhi valid RFC 6902 hai;
    // har op ka parent pehle validate karo (warna nlohmann abort / silent no-op karta hai).
    guarded([&] {
        nlohmann::json working = impl->j;          // validate + apply ek hi pass me (ops sequential hain)
        validatePatchOps(working, patch.impl->j);
        impl->j = std::move(working);
    });
}

Json Json::diff(const Json& other) const
{
    return guarded([&] { return Json(std::make_unique<Impl>(nlohmann::json::diff(impl->j, other.impl->j))); });
}

Json Json::flatten() const
{
    return guarded([&] { return Json(std::make_unique<Impl>(impl->j.flatten())); });
}

Json Json::unflatten() const
{
    return guarded([&] { return Json(std::make_unique<Impl>(impl->j.unflatten())); });
}

// ============================================================
//  walking
// ============================================================

std::vector<std::string> Json::keys() const
{
    std::vector<std::string> out;
    if (impl->j.is_object()) {
        out.reserve(impl->j.size());
        for (auto it = impl->j.begin(); it != impl->j.end(); ++it) out.push_back(it.key());
    } else if (impl->j.is_array()) {
        out.reserve(impl->j.size());
        for (std::size_t i = 0; i < impl->j.size(); ++i) out.push_back(std::to_string(i));
    }
    return out;
}

std::vector<Json> Json::values() const
{
    std::vector<Json> out;
    if (impl->j.is_array()) {
        out.reserve(impl->j.size());
        for (const auto& v : impl->j) out.push_back(Json(std::make_unique<Impl>(v)));
    } else if (impl->j.is_object()) {
        out.reserve(impl->j.size());
        for (auto it = impl->j.begin(); it != impl->j.end(); ++it) out.push_back(Json(std::make_unique<Impl>(it.value())));
    }
    return out;
}

std::vector<std::pair<std::string, Json>> Json::items() const
{
    std::vector<std::pair<std::string, Json>> out;
    if (impl->j.is_object()) {
        out.reserve(impl->j.size());
        for (auto it = impl->j.begin(); it != impl->j.end(); ++it) out.emplace_back(it.key(), Json(std::make_unique<Impl>(it.value())));
    } else if (impl->j.is_array()) {
        out.reserve(impl->j.size());
        for (std::size_t i = 0; i < impl->j.size(); ++i) out.emplace_back(std::to_string(i), Json(std::make_unique<Impl>(impl->j[i])));
    }
    return out;
}

// ============================================================
//  text
// ============================================================

std::string Json::dump(int indent, bool ensureAscii) const
{
    return guarded([&] { return impl->j.dump(indent, ' ', ensureAscii); });
}

std::string Json::toString() const
{
    return dump();
}

// ============================================================
//  typed access
// ============================================================

int Json::toInt() const
{
    if (!impl->j.is_number()) throw JsonTypeError("nova::Json::toInt: value is not a number");

    if (impl->j.is_number_unsigned()) {
        const unsigned long long u = impl->j.get<unsigned long long>();
        if (u > static_cast<unsigned long long>(std::numeric_limits<int>::max()))
            throw JsonRangeError("nova::Json::toInt: value out of int range");
        return static_cast<int>(u);
    }
    if (impl->j.is_number_integer()) {
        const long long v = impl->j.get<long long>();
        if (v < std::numeric_limits<int>::min() || v > std::numeric_limits<int>::max())
            throw JsonRangeError("nova::Json::toInt: value out of int range");
        return static_cast<int>(v);
    }

    const double d = impl->j.get<double>();
    if (!(d > -2147483649.0 && d < 2147483648.0))      // truncation must stay representable
        throw JsonRangeError("nova::Json::toInt: value out of int range");
    return static_cast<int>(d);
}

long long Json::toLong() const
{
    if (!impl->j.is_number()) throw JsonTypeError("nova::Json::toLong: value is not a number");

    if (impl->j.is_number_unsigned()) {
        const unsigned long long u = impl->j.get<unsigned long long>();
        if (u > static_cast<unsigned long long>(std::numeric_limits<long long>::max()))
            throw JsonRangeError("nova::Json::toLong: value out of long long range");
        return static_cast<long long>(u);
    }
    if (impl->j.is_number_integer()) return impl->j.get<long long>();

    const double d = impl->j.get<double>();
    const double two63 = 9223372036854775808.0;        // 2^63, exactly representable
    if (!(d >= -two63 && d < two63))
        throw JsonRangeError("nova::Json::toLong: value out of long long range");
    return static_cast<long long>(d);
}

unsigned long long Json::toULongLong() const
{
    if (!impl->j.is_number()) throw JsonTypeError("nova::Json::toULongLong: value is not a number");

    if (impl->j.is_number_unsigned()) return impl->j.get<unsigned long long>();
    if (impl->j.is_number_integer()) {
        const long long v = impl->j.get<long long>();
        if (v < 0) throw JsonRangeError("nova::Json::toULongLong: negative value");
        return static_cast<unsigned long long>(v);
    }

    const double d = impl->j.get<double>();
    const double two64 = 18446744073709551616.0;       // 2^64
    if (!(d >= 0.0 && d < two64))
        throw JsonRangeError("nova::Json::toULongLong: value out of unsigned long long range");
    return static_cast<unsigned long long>(d);
}

double Json::toDouble() const
{
    if (!impl->j.is_number()) throw JsonTypeError("nova::Json::toDouble: value is not a number");
    return guarded([&] { return impl->j.get<double>(); });
}

bool Json::toBool() const
{
    if (!impl->j.is_boolean()) throw JsonTypeError("nova::Json::toBool: value is not a boolean");
    return impl->j.get<bool>();
}

std::string Json::asString() const
{
    if (!impl->j.is_string()) throw JsonTypeError("nova::Json::asString: value is not a string");
    return impl->j.get<std::string>();
}

std::vector<Json> Json::getArray() const
{
    if (!impl->j.is_array()) throw JsonTypeError("nova::Json::getArray: value is not an array");
    std::vector<Json> out;
    out.reserve(impl->j.size());
    for (const auto& v : impl->j) out.push_back(Json(std::make_unique<Impl>(v)));
    return out;
}

std::map<std::string, Json> Json::getObject() const
{
    if (!impl->j.is_object()) throw JsonTypeError("nova::Json::getObject: value is not an object");
    std::map<std::string, Json> out;
    for (auto it = impl->j.begin(); it != impl->j.end(); ++it) out.emplace(it.key(), Json(std::make_unique<Impl>(it.value())));
    return out;
}

std::vector<std::uint8_t> Json::getBinary() const
{
    if (!impl->j.is_binary()) throw JsonTypeError("nova::Json::getBinary: value is not binary");
    return impl->j.get_binary();
}

// ============================================================
//  compare
// ============================================================

bool operator==(const Json& a, const Json& b) { return a.impl->j == b.impl->j; }
bool operator!=(const Json& a, const Json& b) { return a.impl->j != b.impl->j; }
bool operator<(const Json& a, const Json& b) { return a.impl->j < b.impl->j; }
bool operator<=(const Json& a, const Json& b) { return a.impl->j <= b.impl->j; }
bool operator>(const Json& a, const Json& b) { return a.impl->j > b.impl->j; }
bool operator>=(const Json& a, const Json& b) { return a.impl->j >= b.impl->j; }

std::ostream& operator<<(std::ostream& os, const Json& v)
{
    return os << v.dump();
}

// ============================================================
//  JsonRef
// ============================================================

JsonRef& JsonRef::operator=(const Json& v)
{
    *nodeOf(node) = v.impl->j;
    return *this;
}

JsonRef& JsonRef::operator=(const JsonRef& other)
{
    *nodeOf(node) = *nodeOf(other.node);
    return *this;
}

JsonRef JsonRef::operator[](const std::string& key)
{
    return guarded([&] { return JsonRef(&(*nodeOf(node))[key]); });
}

JsonRef JsonRef::operator[](const char* key)
{
    return (*this)[std::string(key ? key : "")];
}

JsonRef JsonRef::operator[](std::size_t index)
{
    return guarded([&] {
        // Json::operator[] jaisa hi SIZE_MAX guard (nlohmann idx+1 wrap rokne ke liye)
        if (index == std::numeric_limits<std::size_t>::max()) {
            throw JsonRangeError("nova::JsonRef::operator[]: index out of range");
        }
        try {
            return JsonRef(&(*nodeOf(node))[index]);
        } catch (const std::bad_alloc&) {
            throw JsonRangeError("nova::JsonRef::operator[]: index too large");
        } catch (const std::length_error&) {
            throw JsonRangeError("nova::JsonRef::operator[]: index too large");
        }
    });
}

JsonRef JsonRef::at(const std::string& key)
{
    return guarded([&] { return JsonRef(&nodeOf(node)->at(key)); });
}

JsonRef JsonRef::at(std::size_t index)
{
    return guarded([&] { return JsonRef(&nodeOf(node)->at(index)); });
}

JsonRef JsonRef::atPointer(const std::string& pointer)
{
    const auto ptr = makePointer(pointer);
    return guarded([&] { return JsonRef(&nodeOf(node)->at(ptr)); });   // at() throws, it does not create
}

JsonRef JsonRef::atPointer(const JsonPointer& pointer)
{
    return atPointer(pointer.toString());
}

JsonRef JsonRef::operator[](const JsonPointer& pointer)
{
    return atPointer(pointer.toString());
}

bool JsonRef::containsPointer(const JsonPointer& pointer) const
{
    return containsPointer(pointer.toString());
}

JsonRef JsonRef::front()
{
    return guarded([&] {
        nlohmann::json* n = nodeOf(node);
        if (!n->is_array() && !n->is_object()) throw JsonRangeError("nova::JsonRef::front: not a container");
        if (n->empty()) throw JsonRangeError("nova::JsonRef::front: empty");
        return JsonRef(&n->front());
    });
}

JsonRef JsonRef::back()
{
    return guarded([&] {
        nlohmann::json* n = nodeOf(node);
        if (!n->is_array() && !n->is_object()) throw JsonRangeError("nova::JsonRef::back: not a container");
        if (n->empty()) throw JsonRangeError("nova::JsonRef::back: empty");
        return JsonRef(&n->back());
    });
}

Json JsonRef::get() const { return Json(std::make_unique<Json::Impl>(*nodeOf(node))); }
JsonRef::operator Json() const { return Json(std::make_unique<Json::Impl>(*nodeOf(node))); }

JsonType JsonRef::type() const { return get().type(); }
const char* JsonRef::typeName() const { return nodeOf(node)->type_name(); }

bool JsonRef::isNull() const { return nodeOf(node)->is_null(); }
bool JsonRef::isBoolean() const { return nodeOf(node)->is_boolean(); }
bool JsonRef::isNumber() const { return nodeOf(node)->is_number(); }
bool JsonRef::isNumberInteger() const { return nodeOf(node)->is_number_integer(); }
bool JsonRef::isNumberUnsigned() const { return nodeOf(node)->is_number_unsigned(); }
bool JsonRef::isNumberFloat() const { return nodeOf(node)->is_number_float(); }
bool JsonRef::isString() const { return nodeOf(node)->is_string(); }
bool JsonRef::isArray() const { return nodeOf(node)->is_array(); }
bool JsonRef::isObject() const { return nodeOf(node)->is_object(); }
bool JsonRef::isBinary() const { return nodeOf(node)->is_binary(); }
bool JsonRef::isStructured() const { return nodeOf(node)->is_structured(); }
bool JsonRef::isPrimitive() const { return nodeOf(node)->is_primitive(); }

std::size_t JsonRef::size() const { return nodeOf(node)->size(); }
bool JsonRef::empty() const { return nodeOf(node)->empty(); }
std::size_t JsonRef::count(const std::string& key) const { return get().count(key); }
bool JsonRef::contains(const std::string& key) const { return nodeOf(node)->contains(key); }
bool JsonRef::contains(std::size_t index) const { return get().contains(index); }
bool JsonRef::containsPointer(const std::string& pointer) const
{
    const auto ptr = makePointer(pointer);
    return guarded([&] { return nodeOf(node)->contains(ptr); });
}

Json JsonRef::value(const std::string& key, const Json& defaultValue) const
{
    return get().value(key, defaultValue);
}

Json JsonRef::value(std::size_t index, const Json& defaultValue) const
{
    return get().value(index, defaultValue);
}

std::optional<Json> JsonRef::find(const std::string& key) const
{
    return get().find(key);
}

std::vector<std::string> JsonRef::keys() const { return get().keys(); }
std::vector<Json> JsonRef::values() const { return get().values(); }
std::vector<std::pair<std::string, Json>> JsonRef::items() const { return get().items(); }

std::string JsonRef::dump(int indent, bool ensureAscii) const
{
    return guarded([&] { return nodeOf(node)->dump(indent, ' ', ensureAscii); });
}

std::string JsonRef::toString() const { return dump(); }

int JsonRef::toInt() const { return get().toInt(); }
long long JsonRef::toLong() const { return get().toLong(); }
unsigned long long JsonRef::toULongLong() const { return get().toULongLong(); }
double JsonRef::toDouble() const { return get().toDouble(); }
bool JsonRef::toBool() const { return get().toBool(); }
std::string JsonRef::asString() const { return get().asString(); }
std::vector<Json> JsonRef::getArray() const { return get().getArray(); }
std::map<std::string, Json> JsonRef::getObject() const { return get().getObject(); }
std::vector<std::uint8_t> JsonRef::getBinary() const { return get().getBinary(); }

Json JsonRef::diff(const Json& other) const { return get().diff(other); }
Json JsonRef::flatten() const { return get().flatten(); }
Json JsonRef::unflatten() const { return get().unflatten(); }

JsonRef& JsonRef::pushBack(const Json& v)
{
    guarded([&] { nodeOf(node)->push_back(v.impl->j); });
    return *this;
}

JsonRef& JsonRef::popBack()
{
    guarded([&] {
        if (!nodeOf(node)->is_array() || nodeOf(node)->empty()) throw JsonRangeError("nova::Json::popBack: not a non-empty array");
        nodeOf(node)->erase(nodeOf(node)->size() - 1);
    });
    return *this;
}

JsonRef& JsonRef::insert(std::size_t index, const Json& v)
{
    guarded([&] {
        if (!nodeOf(node)->is_array()) throw JsonTypeError("nova::Json::insert: value is not an array");
        if (index > nodeOf(node)->size()) throw JsonRangeError("nova::Json::insert: index out of range");
        nodeOf(node)->insert(nodeOf(node)->begin() + static_cast<std::ptrdiff_t>(index), v.impl->j);
    });
    return *this;
}

JsonRef& JsonRef::erase(const std::string& key)
{
    guarded([&] { nodeOf(node)->erase(key); });
    return *this;
}

JsonRef& JsonRef::erase(std::size_t index)
{
    guarded([&] { nodeOf(node)->erase(index); });
    return *this;
}

JsonRef& JsonRef::clear()
{
    nodeOf(node)->clear();
    return *this;
}

JsonRef& JsonRef::update(const Json& other)
{
    guarded([&] { nodeOf(node)->update(other.impl->j, true); });
    return *this;
}

JsonRef& JsonRef::mergePatch(const Json& patch)
{
    guarded([&] { nodeOf(node)->merge_patch(patch.impl->j); });
    return *this;
}

JsonRef& JsonRef::patch(const Json& patch)
{
    guarded([&] {
        nlohmann::json& target = *nodeOf(node);
        nlohmann::json working = target;
        validatePatchOps(working, patch.impl->j);
        target = std::move(working);
    });
    return *this;
}

bool JsonRef::operator==(const Json& other) const { return *nodeOf(node) == other.impl->j; }
bool JsonRef::operator!=(const Json& other) const { return *nodeOf(node) != other.impl->j; }

// ============================================================
//  iterators
// ============================================================

JsonIterator Json::begin() { return JsonIterator(&impl->j, 0); }
JsonIterator Json::end() { return JsonIterator(&impl->j, impl->j.size()); }
JsonConstIterator Json::begin() const { return JsonConstIterator(&impl->j, 0); }
JsonConstIterator Json::end() const { return JsonConstIterator(&impl->j, impl->j.size()); }

JsonIterator JsonRef::begin() { return JsonIterator(node, 0); }
JsonIterator JsonRef::end() { return JsonIterator(node, nodeOf(node)->size()); }
JsonConstIterator JsonRef::begin() const { return JsonConstIterator(node, 0); }
JsonConstIterator JsonRef::end() const { return JsonConstIterator(node, nodeOf(node)->size()); }

namespace {

// the i-th element of a nlohmann array / object (objects are walked in key order)
nlohmann::json& elementAt(nlohmann::json* c, std::size_t index)
{
    if (c->is_array()) return (*c)[index];
    auto it = c->begin();
    std::advance(it, static_cast<std::ptrdiff_t>(index));
    return it.value();
}

const nlohmann::json& elementAt(const nlohmann::json* c, std::size_t index)
{
    if (c->is_array()) return (*c)[index];
    auto it = c->begin();
    std::advance(it, static_cast<std::ptrdiff_t>(index));
    return it.value();
}

} // namespace

JsonRef JsonIterator::operator*() const
{
    return JsonRef(&elementAt(nodeOf(container), index));
}

JsonIterator& JsonIterator::operator++()
{
    ++index;
    return *this;
}

JsonIterator JsonIterator::operator++(int)
{
    JsonIterator old = *this;
    ++index;
    return old;
}

bool JsonIterator::operator==(const JsonIterator& other) const
{
    return container == other.container && index == other.index;
}

bool JsonIterator::operator!=(const JsonIterator& other) const
{
    return !(*this == other);
}

const std::string& JsonIterator::key() const
{
    static const std::string empty;
    const nlohmann::json* c = nodeOf(container);
    if (!c->is_object() || index >= c->size()) return empty;
    auto it = c->begin();
    std::advance(it, static_cast<std::ptrdiff_t>(index));
    return it.key();
}

Json JsonConstIterator::operator*() const
{
    return Json(std::make_unique<Json::Impl>(elementAt(nodeOf(container), index)));
}

JsonConstIterator& JsonConstIterator::operator++()
{
    ++index;
    return *this;
}

JsonConstIterator JsonConstIterator::operator++(int)
{
    JsonConstIterator old = *this;
    ++index;
    return old;
}

bool JsonConstIterator::operator==(const JsonConstIterator& other) const
{
    return container == other.container && index == other.index;
}

bool JsonConstIterator::operator!=(const JsonConstIterator& other) const
{
    return !(*this == other);
}

const std::string& JsonConstIterator::key() const
{
    static const std::string empty;
    const nlohmann::json* c = nodeOf(container);
    if (!c->is_object() || index >= c->size()) return empty;
    auto it = c->begin();
    std::advance(it, static_cast<std::ptrdiff_t>(index));
    return it.key();
}

} // namespace nova
