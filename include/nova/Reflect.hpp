#pragma once

// ============================================================
//  <nova/Reflect.hpp> — macro based compile-time reflection (C++17)
//
//  Kya karta hai: struct ke fields ke naam, type, offset aur
//  Json <-> field converters compile time par hi ban jate hain.
//  Koi C++20 feature nahi chahiye (no requires, no concepts).
//
//  Usage:
//      namespace app {
//          struct Item { int id; std::string name; double price; };
//          NOVA_REFLECT(Item, (int, id), (std::string, name), (double, price))
//      }
//
//      nova::Json j = nova::Reflect::toJson(item);      // {"id":1,"name":"x",...}
//      app::Item back = nova::Reflect::fromJson<app::Item>(j);
//
//  ZAROORI NIYAM: NOVA_REFLECT ko USI namespace me likho jisme
//  struct hai (ya global scope par, jab struct bhi global ho).
//  Macro ADL se dhundha jata hai, isliye namespace match hona chahiye.
//  Struct kisi aur namespace me hai to `NOVA_REFLECT_NS(ns, Type, ...)`
//  global scope se use karo.
//
//  Limits: private/protected fields nahi, base class ke fields nahi,
//  pointers / references / raw arrays nahi, functions nahi.
// ============================================================

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nova/Json/Json.hpp>
#include <nova/Serial/MessagePack.hpp>

namespace nova {
namespace Reflect {

// ============================================================
//  ReflectError — reflection layer ki har galti yahi se aati hai
//  (galat field naam, galat Json type, ...)
// ============================================================
class ReflectError : public std::runtime_error {
public:
    explicit ReflectError(const std::string& what) : std::runtime_error(what) {}
};

// ============================================================
//  FieldInfo — ek field ka poora description
//
//  getJson / setJson / toBinary / fromBinary sab function pointer
//  hain (capture-less lambdas se bante hain), isliye vector me
//  copy karna safe hai aur koi heap allocation per field nahi.
// ============================================================
struct FieldInfo {
    std::string name;       // "id"
    std::string typeName;   // "int", "std::string", "std::vector<Item>" (source me jaisa likha)
    std::size_t offset = 0; // struct ke andar byte offset
    std::size_t size = 0;   // sizeof(field)

    Json (*getJson)(const void* obj) = nullptr;             // field -> Json
    void (*setJson)(void* obj, const Json& v) = nullptr;    // Json -> field
    void (*toBinary)(const void* obj, std::string& out) = nullptr;      // field -> bytes
    bool (*fromBinary)(void* obj, const std::string& in) = nullptr;     // bytes -> field
};

// ---- forward declarations (detail ke converters inhe call karte hain) ----
template <typename T>
const std::vector<FieldInfo>& fields();
template <typename T>
Json toJson(const T& obj);
template <typename T>
void fromJson(const Json& json, T& out);
template <typename T>
T fromJson(const Json& json);

// ------------------------------------------------------------
//  Sentinel: jab type reflectable nahi hai
// ------------------------------------------------------------
struct NoInfo {};

// ------------------------------------------------------------
//  ADL hooks — macro inhi ke overload user ke namespace me banata hai.
//  Ye template fallback hai: exact-match overload nahi mila to yahi
//  select hota hai, aur `HasFields<T>` false ho jata hai.
//  (Fallback `nova::Reflect` me hai taaki unqualified call me
//   ordinary lookup se mil jaye; user ka overload ADL se aata hai.)
// ------------------------------------------------------------
template <typename T>
NoInfo nova_reflect_fields_of(const T*);
template <typename T>
NoInfo nova_reflect_enum_of(const T*);

namespace detail {

template <typename T>
using FieldsOfT = decltype(nova_reflect_fields_of(std::declval<const T*>()));

// Struct reflectable hai? (true = macro us type par laga hai)
template <typename T>
struct HasFields : std::is_same<FieldsOfT<T>, const std::vector<FieldInfo>&> {};

template <typename T>
using EnumOfT = decltype(nova_reflect_enum_of(std::declval<const T*>()));

// Enum ke naam register hain? (NOVA_ENUM_NAMES)
template <typename T>
struct HasEnumNames
    : std::is_same<EnumOfT<T>, const std::vector<std::pair<std::string, long long>>&> {};

template <typename T>
struct AlwaysFalse : std::false_type {};

// ---- container traits ----
template <typename T>
struct IsOptional : std::false_type {};
template <typename T>
struct IsOptional<std::optional<T>> : std::true_type {};

template <typename T>
struct IsVector : std::false_type {};
template <typename T, typename A>
struct IsVector<std::vector<T, A>> : std::true_type {};

template <typename T>
struct IsMap : std::false_type {};
template <typename K, typename V, typename C, typename A>
struct IsMap<std::map<K, V, C, A>> : std::true_type {};
template <typename K, typename V, typename H, typename E, typename A>
struct IsMap<std::unordered_map<K, V, H, E, A>> : std::true_type {};

template <typename T>
struct IsPair : std::false_type {};
template <typename A, typename B>
struct IsPair<std::pair<A, B>> : std::true_type {};

template <typename T>
struct IsStringLike : std::false_type {};
template <>
struct IsStringLike<std::string> : std::true_type {};
template <>
struct IsStringLike<std::string_view> : std::true_type {};

// ------------------------------------------------------------
//  Enum <-> Json
//  Naam register hain (NOVA_ENUM_NAMES) to string, warna number.
// ------------------------------------------------------------
template <typename E>
Json enumToJson(E value)
{
    static_assert(std::is_enum<E>::value, "nova::Reflect: enumToJson sirf enum ke liye");
    if constexpr (HasEnumNames<E>::value) {
        const auto& list = nova_reflect_enum_of(static_cast<const E*>(nullptr));
        const long long raw = static_cast<long long>(value);
        for (const auto& kv : list) {
            if (kv.second == raw) return Json(kv.first);
        }
        return Json(raw);   // naam nahi mila -> number hi theek hai
    } else {
        return Json(static_cast<long long>(value));
    }
}

template <typename E>
E enumFromJson(const Json& value)
{
    static_assert(std::is_enum<E>::value, "nova::Reflect: enumFromJson sirf enum ke liye");
    if (value.isString()) {
        if constexpr (HasEnumNames<E>::value) {
            const std::string name = value.asString();
            const auto& list = nova_reflect_enum_of(static_cast<const E*>(nullptr));
            for (const auto& kv : list) {
                if (kv.first == name) return static_cast<E>(kv.second);
            }
            throw ReflectError("nova::Reflect: enum ka value '" + name + "' register nahi hai");
        } else {
            throw ReflectError("nova::Reflect: enum ke naam register nahi hain (NOVA_ENUM_NAMES dekho)");
        }
    }
    if (value.isNumber()) return static_cast<E>(value.toLong());
    throw ReflectError("nova::Reflect: enum ko string ya number chahiye tha, mila " +
                       std::string(value.typeName()));
}

// ------------------------------------------------------------
//  toJsonValue — ek value (field ya nested) -> Json
// ------------------------------------------------------------
template <typename T>
Json toJsonValue(const T& value)
{
    using D = std::decay_t<T>;
    if constexpr (std::is_same<D, Json>::value) {
        return value;                                   // Json passthrough
    } else if constexpr (std::is_same<D, bool>::value) {
        return Json(value);
    } else if constexpr (std::is_enum<D>::value) {
        return enumToJson(value);
    } else if constexpr (std::is_floating_point<D>::value) {
        return Json(static_cast<double>(value));        // long double -> double
    } else if constexpr (std::is_integral<D>::value) {
        return Json(value);
    } else if constexpr (IsStringLike<D>::value) {
        return Json(std::string(value));
    } else if constexpr (std::is_same<D, const char*>::value || std::is_same<D, char*>::value) {
        return Json(std::string(value == nullptr ? "" : value));
    } else if constexpr (IsOptional<D>::value) {
        if (!value.has_value()) return Json();          // null
        return toJsonValue(*value);
    } else if constexpr (IsVector<D>::value) {
        Json arr = Json::array();
        for (const auto& item : value) arr.pushBack(toJsonValue(item));
        return arr;
    } else if constexpr (IsMap<D>::value) {
        static_assert(std::is_same<typename D::key_type, std::string>::value,
                      "nova::Reflect: map ka key sirf std::string ho sakta hai");
        Json obj = Json::object();
        for (const auto& kv : value) obj[kv.first] = toJsonValue(kv.second);
        return obj;
    } else if constexpr (IsPair<D>::value) {
        Json arr = Json::array();                       // [first, second]
        arr.pushBack(toJsonValue(value.first));
        arr.pushBack(toJsonValue(value.second));
        return arr;
    } else if constexpr (HasFields<D>::value) {
        return toJson(value);                           // nested reflected struct
    } else {
        static_assert(AlwaysFalse<D>::value,
                      "nova::Reflect: ye field type support nahi hai "
                      "(arithmetic, string, vector, map<string,T>, optional, pair, enum, "
                      "nested NOVA_REFLECT struct ya Json use karo)");
        return Json();
    }
}

// ------------------------------------------------------------
//  fromJsonValue — Json -> ek value (out me likhta hai)
// ------------------------------------------------------------
template <typename T>
void fromJsonValue(const Json& json, T& out)
{
    using D = std::decay_t<T>;
    if constexpr (std::is_same<D, Json>::value) {
        out = json;
    } else if constexpr (std::is_same<D, bool>::value) {
        out = json.toBool();
    } else if constexpr (std::is_enum<D>::value) {
        out = enumFromJson<D>(json);
    } else if constexpr (std::is_floating_point<D>::value) {
        out = static_cast<D>(json.toDouble());
    } else if constexpr (std::is_integral<D>::value) {
        out = json.get<D>();                            // range + type check
    } else if constexpr (std::is_same<D, std::string>::value) {
        out = json.asString();
    } else if constexpr (IsOptional<D>::value) {
        if (json.isNull()) {
            out.reset();                                // null -> empty optional
        } else {
            typename D::value_type tmp{};
            fromJsonValue(json, tmp);
            out = std::move(tmp);
        }
    } else if constexpr (IsVector<D>::value) {
        if (!json.isArray())
            throw ReflectError(std::string("nova::Reflect: array chahiye tha, mila ") + json.typeName());
        out.clear();
        out.reserve(json.size());
        for (std::size_t i = 0; i < json.size(); ++i) {
            typename D::value_type tmp{};
            fromJsonValue(json[i], tmp);
            out.push_back(std::move(tmp));
        }
    } else if constexpr (IsMap<D>::value) {
        static_assert(std::is_same<typename D::key_type, std::string>::value,
                      "nova::Reflect: map ka key sirf std::string ho sakta hai");
        if (!json.isObject())
            throw ReflectError(std::string("nova::Reflect: object chahiye tha, mila ") + json.typeName());
        out.clear();
        for (const auto& kv : json.items()) {
            typename D::mapped_type tmp{};
            fromJsonValue(kv.second, tmp);
            out[kv.first] = std::move(tmp);
        }
    } else if constexpr (IsPair<D>::value) {
        if (!json.isArray() || json.size() != 2)
            throw ReflectError("nova::Reflect: pair ke liye 2 ka array chahiye tha");
        fromJsonValue(json[0], out.first);
        fromJsonValue(json[1], out.second);
    } else if constexpr (HasFields<D>::value) {
        fromJson(json, out);
    } else {
        static_assert(AlwaysFalse<D>::value,
                      "nova::Reflect: ye field type support nahi hai");
    }
}

// ------------------------------------------------------------
//  Per-field binary helpers (FieldInfo::toBinary / fromBinary ka dil)
//  Encoding = nova::MessagePack(field ka Json). Self-describing hai,
//  isliye nested struct / vector / optional sab khud chal jate hain.
// ------------------------------------------------------------
template <typename T>
void fieldToBinary(const T& value, std::string& out)
{
    out = ::nova::MessagePack::encode(toJsonValue(value));
}

template <typename T>
bool fieldFromBinary(const std::string& in, T& value)
{
    try {
        const Json json = ::nova::MessagePack::decode(in);
        fromJsonValue(json, value);
        return true;
    } catch (const std::exception&) {
        return false;   // galat bytes -> false (caller ReflectError deta hai)
    }
}

// ------------------------------------------------------------
//  memberOffset — offsetof() non-standard-layout structs par
//  clang -Winvalid-offsetof warning deta hai, isliye null base par
//  member pointer ka address nikaal ke offset banate hain.
// ------------------------------------------------------------
template <typename T, typename F>
std::size_t memberOffset(F T::* member)
{
    T* base = nullptr;
    return static_cast<std::size_t>(
        reinterpret_cast<const char*>(&(base->*member)) - reinterpret_cast<const char*>(base));
}

} // namespace detail

// ------------------------------------------------------------
//  isReflectable<T> / has_fields<T> — compile time check
// ------------------------------------------------------------
template <typename T>
inline constexpr bool isReflectable = detail::HasFields<std::decay_t<T>>::value;

template <typename T>
struct has_fields : detail::HasFields<std::decay_t<T>> {};

// ============================================================
//  Meta<T> — macro se "specialised" jaisa. Asal me ye ADL hook
//  (nova_reflect_fields_of) ko call karta hai, isliye ek hi
//  definition sab types ke liye kaam karta hai.
// ============================================================
template <typename T>
struct Meta {
    static const std::vector<FieldInfo>& fields()
    {
        using D = std::decay_t<T>;
        if constexpr (detail::HasFields<D>::value) {
            return nova_reflect_fields_of(static_cast<const D*>(nullptr));
        } else {
            static_assert(detail::HasFields<D>::value,
                          "nova::Reflect: is type par NOVA_REFLECT nahi laga hai "
                          "(macro usi namespace me likho jisme struct hai)");
            static const std::vector<FieldInfo> none;
            return none;
        }
    }

    static constexpr bool known() { return detail::HasFields<std::decay_t<T>>::value; }
};

// ============================================================
//  Macro ke liye non-template helpers (src/Reflect.cpp me define)
// ============================================================
namespace detail {

// FieldInfo ek hi jagah banti hai (macro se call hota hai)
FieldInfo makeField(std::string name, std::string typeName, std::size_t offset, std::size_t size,
                    Json (*getJson)(const void*), void (*setJson)(void*, const Json&),
                    void (*toBinary)(const void*, std::string&),
                    bool (*fromBinary)(void*, const std::string&));

} // namespace detail

// naam se field dhundho, na mile to ReflectError
const FieldInfo& findField(const std::vector<FieldInfo>& list, const std::string& name);

// field me Json likho; andar ki JsonError ko ReflectError me badal deta hai
void applyJson(const FieldInfo& field, void* obj, const Json& value);

// ---- field list access ----
template <typename T>
const std::vector<FieldInfo>& fields()
{
    return Meta<T>::fields();
}

template <typename T>
std::size_t fieldCount()
{
    return fields<T>().size();
}

template <typename T>
std::vector<std::string> fieldNames()
{
    std::vector<std::string> out;
    for (const FieldInfo& f : fields<T>()) out.push_back(f.name);
    return out;
}

template <typename T>
bool hasField(const std::string& name)
{
    for (const FieldInfo& f : fields<T>()) {
        if (f.name == name) return true;
    }
    return false;
}

// ============================================================
//  struct <-> Json
//
//  toJson: object banata hai, har field apni declaration order me
//  add hoti hai. NOTE: nova::Json andar se nlohmann (std::map) hai,
//  isliye dump() me keys ALPHABETICAL order me aati hain. Declaration
//  order fieldNames()/fields<T>() me milta hai.
//
//  fromJson: missing field -> default (ya in-place me purani value),
//  anjaan key -> chhup-chaap ignore.
// ============================================================
template <typename T>
Json toJson(const T& obj)
{
    Json out = Json::object();
    for (const FieldInfo& f : fields<T>()) out[f.name] = f.getJson(&obj);
    return out;
}

// sirf chuni hui fields (unknown naam ignore hote hain)
template <typename T>
Json toJson(const T& obj, const std::vector<std::string>& only)
{
    Json out = Json::object();
    for (const FieldInfo& f : fields<T>()) {
        if (std::find(only.begin(), only.end(), f.name) == only.end()) continue;
        out[f.name] = f.getJson(&obj);
    }
    return out;
}

template <typename T>
void fromJson(const Json& json, T& out)
{
    if (json.isNull()) return;                          // null = sab default
    if (!json.isObject())
        throw ReflectError(std::string("nova::Reflect: object chahiye tha, mila ") + json.typeName());
    for (const FieldInfo& f : fields<T>()) {
        if (!json.contains(f.name)) continue;           // missing -> default
        applyJson(f, &out, json[f.name]);
    }
}

template <typename T>
T fromJson(const Json& json)
{
    T out{};
    fromJson(json, out);
    return out;
}

// ---- ek field ----
template <typename T>
Json getField(const T& obj, const std::string& name)
{
    const FieldInfo& f = findField(fields<T>(), name);
    return f.getJson(&obj);
}

template <typename T>
void setField(T& obj, const std::string& name, const Json& value)
{
    const FieldInfo& f = findField(fields<T>(), name);
    applyJson(f, &obj, value);
}

} // namespace Reflect
} // namespace nova

// ============================================================
//  Preprocessor ka for-each (MSVC ke traditional preprocessor par
//  bhi chalta hai — EVAL/MAP_NEXT wala well-known pattern).
// ============================================================
#define NOVA_PP_EVAL0(...) __VA_ARGS__
#define NOVA_PP_EVAL1(...) NOVA_PP_EVAL0(NOVA_PP_EVAL0(NOVA_PP_EVAL0(__VA_ARGS__)))
#define NOVA_PP_EVAL2(...) NOVA_PP_EVAL1(NOVA_PP_EVAL1(NOVA_PP_EVAL1(__VA_ARGS__)))
#define NOVA_PP_EVAL(...) NOVA_PP_EVAL2(NOVA_PP_EVAL2(NOVA_PP_EVAL2(__VA_ARGS__)))

#define NOVA_PP_MAP_END(...)
#define NOVA_PP_MAP_OUT
#define NOVA_PP_UNPAREN(...) __VA_ARGS__

#define NOVA_PP_GET_END2() 0, NOVA_PP_MAP_END
#define NOVA_PP_GET_END1(...) NOVA_PP_GET_END2
#define NOVA_PP_GET_END(...) NOVA_PP_GET_END1
#define NOVA_PP_NEXT0(test, next, ...) next NOVA_PP_MAP_OUT
#define NOVA_PP_NEXT1(test, next) NOVA_PP_NEXT0(test, next, 0)
#define NOVA_PP_NEXT(test, next) NOVA_PP_NEXT1(NOVA_PP_GET_END test, next)

#define NOVA_PP_MAP0(Q, f, x, peek, ...) \
    f(Q, x) NOVA_PP_NEXT(peek, NOVA_PP_MAP1)(Q, f, peek, __VA_ARGS__)
#define NOVA_PP_MAP1(Q, f, x, peek, ...) \
    f(Q, x) NOVA_PP_NEXT(peek, NOVA_PP_MAP0)(Q, f, peek, __VA_ARGS__)

#define NOVA_PP_MAP(Q, f, ...) \
    NOVA_PP_EVAL(NOVA_PP_MAP1(Q, f, __VA_ARGS__, ()()(), ()()(), ()()(), 0))

// ---- ek field ka FieldInfo ----
// tuple "(int, id)" ko argument-list me kholne ke liye pehle
// NOVA_PP_CALL ke arguments prescan hote hain: tab "NOVA_PP_UNPAREN (int, id)"
// -> "int, id" ban jata hai aur rescan par NOVA_REFLECT_ADD_I(Q, int, id)
// theek 3 arguments ke saath invoke hota hai.
#define NOVA_PP_CALL(m, ...) m(__VA_ARGS__)
#define NOVA_REFLECT_ADD(Q, tuple) NOVA_PP_CALL(NOVA_REFLECT_ADD_I, Q, NOVA_PP_UNPAREN tuple)

#define NOVA_REFLECT_ADD_I(Q, T, name)                                                        \
    out.push_back(::nova::Reflect::detail::makeField(                                         \
        #name, #T,                                                                            \
        ::nova::Reflect::detail::memberOffset<Q, T>(&Q::name),                                \
        sizeof(T),                                                                            \
        [](const void* p) -> ::nova::Json {                                                   \
            return ::nova::Reflect::detail::toJsonValue(static_cast<const Q*>(p)->name);      \
        },                                                                                    \
        [](void* p, const ::nova::Json& v) {                                                  \
            ::nova::Reflect::detail::fromJsonValue(v, static_cast<Q*>(p)->name);              \
        },                                                                                    \
        [](const void* p, ::std::string& s) {                                                 \
            ::nova::Reflect::detail::fieldToBinary(static_cast<const Q*>(p)->name, s);        \
        },                                                                                    \
        [](void* p, const ::std::string& s) -> bool {                                         \
            return ::nova::Reflect::detail::fieldFromBinary(s, static_cast<Q*>(p)->name);     \
        }));

// ============================================================
//  NOVA_REFLECT(Type, (Type1, field1), (Type2, field2), ...)
//
//  Struct ke saath USI namespace me (ya global scope par, global
//  struct ke liye) likho. Ye ek inline function banata hai jo ADL se
//  milta hai — isliye namespace match hona zaroori hai.
// ============================================================
#define NOVA_REFLECT_BODY(QType, ...)                                                   \
    inline const ::std::vector<::nova::Reflect::FieldInfo>&                             \
    nova_reflect_fields_of(const QType*)                                                \
    {                                                                                   \
        static const ::std::vector<::nova::Reflect::FieldInfo> nova_reflect_list = [] { \
            ::std::vector<::nova::Reflect::FieldInfo> out;                              \
            NOVA_PP_MAP(QType, NOVA_REFLECT_ADD, __VA_ARGS__)                           \
            return out;                                                                 \
        }();                                                                            \
        return nova_reflect_list;                                                       \
    }

#define NOVA_REFLECT(QType, ...) NOVA_REFLECT_BODY(QType, __VA_ARGS__)

// Doosre namespace ke type ko global scope se reflect karna:
//   NOVA_REFLECT_NS(app, Item, (int, id), (std::string, name))
// (nested namespace bhi chalega: NOVA_REFLECT_NS(a::b, Item, ...))
#define NOVA_REFLECT_NS(NS, Type, ...) \
    namespace NS { NOVA_REFLECT_BODY(Type, __VA_ARGS__) }

// ============================================================
//  NOVA_ENUM_NAMES(Enum, A, B, C) — enum ke naam register karo,
//  taaki Json me string (naam) aaye, number nahi.
//  Enum ke saath usi namespace me likho.
// ============================================================
#define NOVA_ENUM_ADD(Q, name) out.push_back(std::make_pair(::std::string(#name), static_cast<long long>(Q::name)));

#define NOVA_ENUM_NAMES(EnumType, ...)                                                       \
    inline const ::std::vector<::std::pair<::std::string, long long>>&                       \
    nova_reflect_enum_of(const EnumType*)                                                    \
    {                                                                                        \
        static const ::std::vector<::std::pair<::std::string, long long>> nova_enum_list =   \
            [] {                                                                             \
                ::std::vector<::std::pair<::std::string, long long>> out;                    \
                NOVA_PP_MAP(EnumType, NOVA_ENUM_ADD, __VA_ARGS__)                            \
                return out;                                                                  \
            }();                                                                             \
        return nova_enum_list;                                                               \
    }
