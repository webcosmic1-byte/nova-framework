#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace nova {

// ============================================================
//  nova::Value — ek database value (NULL / int / double / text / blob)
//
//  Ye wahi type hai jo bind params me jaata hai aur ResultSet se
//  waapas aata hai:
//
//      nova::Value a = nullptr;          // NULL
//      nova::Value b = 42;               // int
//      nova::Value c = 3.5;              // double
//      nova::Value d = "Ram";            // text
//      nova::Value e = std::string("Sita");
//      nova::Value f = std::vector<unsigned char>{1, 2, 3};   // blob
//
//      a.isNull();      // true
//      b.toInt();       // 42
//      c.toDouble();    // 3.5
//      d.toText();      // "Ram"
//      b.toString();    // "42"   (log ke liye)
// ============================================================
class Value {
public:
    enum class Type { Null, Int, Double, Text, Blob };

    using Storage = std::variant<std::monostate, long long, double, std::string, std::vector<unsigned char>>;

    Value() : data_(std::monostate{}) {}
    Value(std::nullptr_t) : data_(std::monostate{}) {}
    Value(int v) : data_(static_cast<long long>(v)) {}
    Value(long long v) : data_(v) {}
    Value(double v) : data_(v) {}
    Value(bool v) : data_(static_cast<long long>(v ? 1 : 0)) {}
    Value(const char* v) : data_(std::string(v == nullptr ? "" : v)) {}
    Value(const std::string& v) : data_(v) {}
    Value(std::string&& v) : data_(std::move(v)) {}
    Value(std::string_view v) : data_(std::string(v)) {}
    Value(std::vector<unsigned char> v) : data_(std::move(v)) {}

    Type type() const;
    bool isNull() const { return data_.index() == 0; }
    bool isInt() const { return data_.index() == 1; }
    bool isDouble() const { return data_.index() == 2; }
    bool isText() const { return data_.index() == 3; }
    bool isBlob() const { return data_.index() == 4; }

    // Typed getters — galat type par bhi koshish karte hain (text "42" -> 42).
    // NULL par 0 / 0.0 / "" milta hai, exception nahi.
    long long toInt() const;
    double toDouble() const;
    std::string toText() const;
    const std::vector<unsigned char>& toBlob() const;

    // Log/debug ke liye readable form: NULL, 42, 3.5, 'Ram', blob(3)
    std::string toString() const;

    const Storage& raw() const { return data_; }

    bool operator==(const Value& other) const;
    bool operator!=(const Value& other) const { return !(*this == other); }

private:
    Storage data_;
};

} // namespace nova
