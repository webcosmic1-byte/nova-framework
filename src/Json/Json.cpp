#include <nova/Json/Json.hpp>

#include <nova/Json/JsonPointer.hpp>

#include <ostream>
#include <stdexcept>
#include <utility>

namespace nova {
namespace {

JsonType typeOf(const nlohmann::json& j)
{
    if (j.is_null()) return JsonType::Null;
    if (j.is_boolean()) return JsonType::Boolean;
    if (j.is_number_unsigned()) return JsonType::NumberUnsigned;
    if (j.is_number_integer()) return JsonType::NumberInteger;
    if (j.is_number_float()) return JsonType::NumberFloat;
    if (j.is_string()) return JsonType::String;
    if (j.is_binary()) return JsonType::Binary;
    if (j.is_array()) return JsonType::Array;
    return JsonType::Object;
}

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

} // namespace

// ============================================================
//  constructors
// ============================================================

Json::Json() : j() {}
Json::Json(std::nullptr_t) : j(nullptr) {}
Json::Json(bool v) : j(v) {}
Json::Json(int v) : j(v) {}
Json::Json(unsigned int v) : j(v) {}
Json::Json(long long v) : j(v) {}
Json::Json(unsigned long long v) : j(v) {}
Json::Json(double v) : j(v) {}
Json::Json(const char* v) : j(v ? nlohmann::json(v) : nlohmann::json(nullptr)) {}
Json::Json(const std::string& v) : j(v) {}
Json::Json(std::string_view v) : j(std::string(v)) {}

// nlohmann's rule: {{"a",1}} is an object, {1,2,3} is an array, {} is null.
Json::Json(std::initializer_list<Json> init)
{
    if (init.size() == 0) {
        j = nullptr;
        return;
    }

    bool allPairs = true;
    for (const Json& v : init) {
        if (!v.j.is_array() || v.j.size() != 2 || !v.j[0].is_string()) {
            allPairs = false;
            break;
        }
    }

    if (allPairs) {
        j = nlohmann::json::object();
        for (const Json& v : init) j[v.j[0].get<std::string>()] = v.j[1];
    } else {
        j = nlohmann::json::array();
        for (const Json& v : init) j.push_back(v.j);
    }
}

Json::Json(const std::vector<Json>& init)
{
    j = nlohmann::json::array();
    for (const Json& v : init) j.push_back(v.j);
}

Json::Json(const std::map<std::string, Json>& init)
{
    j = nlohmann::json::object();
    for (const auto& kv : init) j[kv.first] = kv.second.j;
}

Json::Json(const Json& other) : j(other.j) {}
Json::Json(Json&& other) noexcept : j(std::move(other.j)) {}
Json& Json::operator=(const Json& other)
{
    j = other.j;
    return *this;
}
Json& Json::operator=(Json&& other) noexcept
{
    j = std::move(other.j);
    return *this;
}
Json::~Json() = default;

// ============================================================
//  factories
// ============================================================

Json Json::array()
{
    Json r;
    r.j = nlohmann::json::array();
    return r;
}

Json Json::array(std::initializer_list<Json> init)
{
    Json r;
    r.j = nlohmann::json::array();
    for (const Json& v : init) r.j.push_back(v.j);
    return r;
}

Json Json::object()
{
    Json r;
    r.j = nlohmann::json::object();
    return r;
}

Json Json::object(std::initializer_list<std::pair<const std::string, Json>> init)
{
    Json r;
    r.j = nlohmann::json::object();
    for (const auto& kv : init) r.j[kv.first] = kv.second.j;
    return r;
}

Json Json::binary(const std::vector<std::uint8_t>& bytes)
{
    return Json(nlohmann::json::binary(bytes));
}

Json Json::parse(const std::string& text)
{
    try {
        return Json(nlohmann::json::parse(text));
    } catch (const nlohmann::json::exception& e) {
        throw JsonParseError(e.what());
    }
}

bool Json::tryParse(const std::string& text, Json& out)
{
    try {
        out = Json(nlohmann::json::parse(text));
        return true;
    } catch (...) {
        return false;
    }
}

bool Json::isValid(const std::string& text)
{
    return nlohmann::json::accept(text);
}

// ============================================================
//  type
// ============================================================

JsonType Json::type() const { return typeOf(j); }
const char* Json::typeName() const { return j.type_name(); }

bool Json::isNull() const { return j.is_null(); }
bool Json::isBoolean() const { return j.is_boolean(); }
bool Json::isNumber() const { return j.is_number(); }
bool Json::isNumberInteger() const { return j.is_number_integer(); }
bool Json::isNumberUnsigned() const { return j.is_number_unsigned(); }
bool Json::isNumberFloat() const { return j.is_number_float(); }
bool Json::isString() const { return j.is_string(); }
bool Json::isArray() const { return j.is_array(); }
bool Json::isObject() const { return j.is_object(); }
bool Json::isBinary() const { return j.is_binary(); }
bool Json::isStructured() const { return j.is_structured(); }
bool Json::isPrimitive() const { return j.is_primitive(); }

// ============================================================
//  size
// ============================================================

std::size_t Json::size() const { return j.size(); }
bool Json::empty() const { return j.empty(); }
std::size_t Json::count(const std::string& key) const { return j.is_object() ? j.count(key) : 0; }

// ============================================================
//  element access
// ============================================================

JsonRef Json::operator[](const std::string& key)
{
    return guarded([&] { return JsonRef(&j[key]); });
}

JsonRef Json::operator[](const char* key)
{
    return (*this)[std::string(key ? key : "")];
}

JsonRef Json::operator[](std::size_t index)
{
    return guarded([&] { return JsonRef(&j[index]); });
}

JsonRef Json::operator[](int index)
{
    return (*this)[static_cast<std::size_t>(index)];
}

Json Json::operator[](const std::string& key) const
{
    if (!j.is_object()) return Json();
    const auto it = j.find(key);
    return it == j.end() ? Json() : Json(*it);
}

Json Json::operator[](const char* key) const
{
    return (*this)[std::string(key ? key : "")];
}

Json Json::operator[](std::size_t index) const
{
    if (!j.is_array() || index >= j.size()) return Json();
    return Json(j[index]);
}

Json Json::operator[](int index) const
{
    return (*this)[static_cast<std::size_t>(index)];
}

JsonRef Json::at(const std::string& key)
{
    return guarded([&] { return JsonRef(&j.at(key)); });
}

JsonRef Json::at(std::size_t index)
{
    return guarded([&] { return JsonRef(&j.at(index)); });
}

Json Json::at(const std::string& key) const
{
    return guarded([&] { return Json(j.at(key)); });
}

Json Json::at(std::size_t index) const
{
    return guarded([&] { return Json(j.at(index)); });
}

JsonRef Json::atPointer(const std::string& pointer)
{
    return guarded([&] {
        return JsonRef(&j[nlohmann::json::json_pointer(pointer)]);
    });
}

Json Json::atPointer(const std::string& pointer) const
{
    return guarded([&] {
        return Json(j.at(nlohmann::json::json_pointer(pointer)));
    });
}

bool Json::containsPointer(const std::string& pointer) const
{
    return j.contains(nlohmann::json::json_pointer(pointer));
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
    if (!j.is_object()) return defaultValue;
    const auto it = j.find(key);
    return it == j.end() ? defaultValue : Json(*it);
}

Json Json::value(std::size_t index, const Json& defaultValue) const
{
    if (!j.is_array() || index >= j.size()) return defaultValue;
    return Json(j[index]);
}

JsonRef Json::front()
{
    return guarded([&] { return JsonRef(&j.front()); });
}

JsonRef Json::back()
{
    return guarded([&] { return JsonRef(&j.back()); });
}

Json Json::front() const
{
    return guarded([&] { return Json(j.front()); });
}

Json Json::back() const
{
    return guarded([&] { return Json(j.back()); });
}

bool Json::contains(const std::string& key) const
{
    return j.contains(key);
}

bool Json::contains(std::size_t index) const
{
    return j.is_array() && index < j.size();
}

std::optional<Json> Json::find(const std::string& key) const
{
    if (!j.is_object()) return std::nullopt;
    const auto it = j.find(key);
    if (it == j.end()) return std::nullopt;
    return Json(*it);
}

// ============================================================
//  modify
// ============================================================

void Json::pushBack(const Json& v)
{
    guarded([&] { j.push_back(v.j); });
}

void Json::pushBack(Json&& v)
{
    guarded([&] { j.push_back(std::move(v.j)); });
}

void Json::popBack()
{
    guarded([&] {
        if (!j.is_array() || j.empty()) throw JsonRangeError("nova::Json::popBack: not a non-empty array");
        j.erase(j.size() - 1);
    });
}

void Json::insert(std::size_t index, const Json& v)
{
    guarded([&] {
        j.insert(j.begin() + static_cast<std::ptrdiff_t>(index), v.j);
    });
}

std::size_t Json::erase(const std::string& key)
{
    return guarded([&] { return j.erase(key); });
}

void Json::erase(std::size_t index)
{
    guarded([&] { j.erase(index); });
}

void Json::clear() { j.clear(); }

void Json::swap(Json& other) { j.swap(other.j); }

void Json::update(const Json& other)
{
    guarded([&] { j.update(other.j); });
}

void Json::mergePatch(const Json& patch)
{
    guarded([&] { j.merge_patch(patch.j); });
}

void Json::patch(const Json& patch)
{
    // nlohmann's patch() is const: it returns the patched copy
    guarded([&] { j = j.patch(patch.j); });
}

Json Json::diff(const Json& other) const
{
    return guarded([&] { return Json(nlohmann::json::diff(j, other.j)); });
}

Json Json::flatten() const
{
    return guarded([&] { return Json(j.flatten()); });
}

Json Json::unflatten() const
{
    return guarded([&] { return Json(j.unflatten()); });
}

// ============================================================
//  walking
// ============================================================

std::vector<std::string> Json::keys() const
{
    std::vector<std::string> out;
    if (j.is_object()) {
        out.reserve(j.size());
        for (auto it = j.begin(); it != j.end(); ++it) out.push_back(it.key());
    } else if (j.is_array()) {
        out.reserve(j.size());
        for (std::size_t i = 0; i < j.size(); ++i) out.push_back(std::to_string(i));
    }
    return out;
}

std::vector<Json> Json::values() const
{
    std::vector<Json> out;
    if (j.is_array()) {
        out.reserve(j.size());
        for (const auto& v : j) out.push_back(Json(v));
    } else if (j.is_object()) {
        out.reserve(j.size());
        for (auto it = j.begin(); it != j.end(); ++it) out.push_back(Json(it.value()));
    }
    return out;
}

std::vector<std::pair<std::string, Json>> Json::items() const
{
    std::vector<std::pair<std::string, Json>> out;
    if (j.is_object()) {
        out.reserve(j.size());
        for (auto it = j.begin(); it != j.end(); ++it) out.emplace_back(it.key(), Json(it.value()));
    } else if (j.is_array()) {
        out.reserve(j.size());
        for (std::size_t i = 0; i < j.size(); ++i) out.emplace_back(std::to_string(i), Json(j[i]));
    }
    return out;
}

// ============================================================
//  text
// ============================================================

std::string Json::dump(int indent, bool ensureAscii) const
{
    return j.dump(indent, ' ', ensureAscii);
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
    if (!j.is_number()) throw JsonTypeError("nova::Json::toInt: value is not a number");
    return guarded([&] { return j.get<int>(); });
}

long long Json::toLong() const
{
    if (!j.is_number()) throw JsonTypeError("nova::Json::toLong: value is not a number");
    return guarded([&] { return j.get<long long>(); });
}

double Json::toDouble() const
{
    if (!j.is_number()) throw JsonTypeError("nova::Json::toDouble: value is not a number");
    return guarded([&] { return j.get<double>(); });
}

bool Json::toBool() const
{
    if (!j.is_boolean()) throw JsonTypeError("nova::Json::toBool: value is not a boolean");
    return j.get<bool>();
}

std::string Json::asString() const
{
    if (!j.is_string()) throw JsonTypeError("nova::Json::asString: value is not a string");
    return j.get<std::string>();
}

std::vector<Json> Json::getArray() const
{
    if (!j.is_array()) throw JsonTypeError("nova::Json::getArray: value is not an array");
    std::vector<Json> out;
    out.reserve(j.size());
    for (const auto& v : j) out.push_back(Json(v));
    return out;
}

std::map<std::string, Json> Json::getObject() const
{
    if (!j.is_object()) throw JsonTypeError("nova::Json::getObject: value is not an object");
    std::map<std::string, Json> out;
    for (auto it = j.begin(); it != j.end(); ++it) out.emplace(it.key(), Json(it.value()));
    return out;
}

std::vector<std::uint8_t> Json::getBinary() const
{
    if (!j.is_binary()) throw JsonTypeError("nova::Json::getBinary: value is not binary");
    return j.get_binary();
}

// ============================================================
//  compare
// ============================================================

bool operator==(const Json& a, const Json& b) { return a.j == b.j; }
bool operator!=(const Json& a, const Json& b) { return a.j != b.j; }
bool operator<(const Json& a, const Json& b) { return a.j < b.j; }
bool operator<=(const Json& a, const Json& b) { return a.j <= b.j; }
bool operator>(const Json& a, const Json& b) { return a.j > b.j; }
bool operator>=(const Json& a, const Json& b) { return a.j >= b.j; }

std::ostream& operator<<(std::ostream& os, const Json& v)
{
    return os << v.dump();
}

// ============================================================
//  JsonRef
// ============================================================

JsonRef& JsonRef::operator=(const Json& v)
{
    *node = v.j;
    return *this;
}

JsonRef& JsonRef::operator=(const JsonRef& other)
{
    *node = *other.node;
    return *this;
}

JsonRef& JsonRef::operator=(std::nullptr_t)
{
    *node = nullptr;
    return *this;
}

JsonRef JsonRef::operator[](const std::string& key)
{
    return guarded([&] { return JsonRef(&(*node)[key]); });
}

JsonRef JsonRef::operator[](const char* key)
{
    return (*this)[std::string(key ? key : "")];
}

JsonRef JsonRef::operator[](std::size_t index)
{
    return guarded([&] { return JsonRef(&(*node)[index]); });
}

JsonRef JsonRef::operator[](int index)
{
    return (*this)[static_cast<std::size_t>(index)];
}

JsonRef JsonRef::at(const std::string& key)
{
    return guarded([&] { return JsonRef(&node->at(key)); });
}

JsonRef JsonRef::at(std::size_t index)
{
    return guarded([&] { return JsonRef(&node->at(index)); });
}

JsonRef JsonRef::atPointer(const std::string& pointer)
{
    return guarded([&] {
        return JsonRef(&(*node)[nlohmann::json::json_pointer(pointer)]);
    });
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
    return guarded([&] { return JsonRef(&node->front()); });
}

JsonRef JsonRef::back()
{
    return guarded([&] { return JsonRef(&node->back()); });
}

Json JsonRef::get() const { return Json(*node); }
JsonRef::operator Json() const { return Json(*node); }

JsonType JsonRef::type() const { return get().type(); }
const char* JsonRef::typeName() const { return node->type_name(); }

bool JsonRef::isNull() const { return node->is_null(); }
bool JsonRef::isBoolean() const { return node->is_boolean(); }
bool JsonRef::isNumber() const { return node->is_number(); }
bool JsonRef::isNumberInteger() const { return node->is_number_integer(); }
bool JsonRef::isNumberUnsigned() const { return node->is_number_unsigned(); }
bool JsonRef::isNumberFloat() const { return node->is_number_float(); }
bool JsonRef::isString() const { return node->is_string(); }
bool JsonRef::isArray() const { return node->is_array(); }
bool JsonRef::isObject() const { return node->is_object(); }
bool JsonRef::isBinary() const { return node->is_binary(); }
bool JsonRef::isStructured() const { return node->is_structured(); }
bool JsonRef::isPrimitive() const { return node->is_primitive(); }

std::size_t JsonRef::size() const { return node->size(); }
bool JsonRef::empty() const { return node->empty(); }
std::size_t JsonRef::count(const std::string& key) const { return get().count(key); }
bool JsonRef::contains(const std::string& key) const { return node->contains(key); }
bool JsonRef::contains(std::size_t index) const { return get().contains(index); }
bool JsonRef::containsPointer(const std::string& pointer) const
{
    return node->contains(nlohmann::json::json_pointer(pointer));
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
    return node->dump(indent, ' ', ensureAscii);
}

std::string JsonRef::toString() const { return dump(); }

int JsonRef::toInt() const { return get().toInt(); }
long long JsonRef::toLong() const { return get().toLong(); }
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
    guarded([&] { node->push_back(v.j); });
    return *this;
}

JsonRef& JsonRef::popBack()
{
    guarded([&] {
        if (!node->is_array() || node->empty()) throw JsonRangeError("nova::Json::popBack: not a non-empty array");
        node->erase(node->size() - 1);
    });
    return *this;
}

JsonRef& JsonRef::insert(std::size_t index, const Json& v)
{
    guarded([&] {
        node->insert(node->begin() + static_cast<std::ptrdiff_t>(index), v.j);
    });
    return *this;
}

JsonRef& JsonRef::erase(const std::string& key)
{
    guarded([&] { node->erase(key); });
    return *this;
}

JsonRef& JsonRef::erase(std::size_t index)
{
    guarded([&] { node->erase(index); });
    return *this;
}

JsonRef& JsonRef::clear()
{
    node->clear();
    return *this;
}

JsonRef& JsonRef::update(const Json& other)
{
    guarded([&] { node->update(other.j); });
    return *this;
}

JsonRef& JsonRef::mergePatch(const Json& patch)
{
    guarded([&] { node->merge_patch(patch.j); });
    return *this;
}

JsonRef& JsonRef::patch(const Json& patch)
{
    guarded([&] { *node = node->patch(patch.j); });
    return *this;
}

bool JsonRef::operator==(const Json& other) const { return *node == other.j; }
bool JsonRef::operator!=(const Json& other) const { return *node != other.j; }

// ============================================================
//  iterators
// ============================================================

JsonIterator Json::begin() { return JsonIterator(j.begin()); }
JsonIterator Json::end() { return JsonIterator(j.end()); }
JsonConstIterator Json::begin() const { return JsonConstIterator(j.begin()); }
JsonConstIterator Json::end() const { return JsonConstIterator(j.end()); }

JsonIterator JsonRef::begin() { return JsonIterator(node->begin()); }
JsonIterator JsonRef::end() { return JsonIterator(node->end()); }
JsonConstIterator JsonRef::begin() const { return JsonConstIterator(node->begin()); }
JsonConstIterator JsonRef::end() const { return JsonConstIterator(node->end()); }

JsonRef JsonIterator::operator*() const { return JsonRef(&(*it)); }

JsonIterator& JsonIterator::operator++()
{
    ++it;
    return *this;
}

JsonIterator JsonIterator::operator++(int)
{
    JsonIterator old = *this;
    ++it;
    return old;
}

bool JsonIterator::operator==(const JsonIterator& other) const { return it == other.it; }
bool JsonIterator::operator!=(const JsonIterator& other) const { return it != other.it; }

const std::string& JsonIterator::key() const
{
    // nlohmann throws for array iterators; here the key is just ""
    try {
        return it.key();
    } catch (const nlohmann::json::exception&) {
        static const std::string empty;
        return empty;
    }
}

Json JsonConstIterator::operator*() const { return Json(*it); }

JsonConstIterator& JsonConstIterator::operator++()
{
    ++it;
    return *this;
}

JsonConstIterator JsonConstIterator::operator++(int)
{
    JsonConstIterator old = *this;
    ++it;
    return old;
}

bool JsonConstIterator::operator==(const JsonConstIterator& other) const { return it == other.it; }
bool JsonConstIterator::operator!=(const JsonConstIterator& other) const { return it != other.it; }

const std::string& JsonConstIterator::key() const
{
    try {
        return it.key();
    } catch (const nlohmann::json::exception&) {
        static const std::string empty;
        return empty;
    }
}

} // namespace nova
