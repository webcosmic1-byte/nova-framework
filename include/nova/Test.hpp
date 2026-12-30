#pragma once

#include <cmath>
#include <cstdio>
#include <exception>
#include <ostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>

namespace nova {

// ============================================================
//  nova::Test — chhote assert macros (har test me 40 line ka harness nahi)
//
//  Usage:
//      #include <nova/Test.hpp>
//
//      int main() {
//          nova::Test::begin("nova::Math");
//          NOVA_CHECK(1 + 1 == 2);
//          NOVA_CHECK_EQ(4, 2 + 2);
//          NOVA_CHECK_STR_EQ(nova::Str(" a ").trim().get(), "a");
//          NOVA_CHECK_THROWS(throw std::runtime_error("boom"));
//          return nova::Test::finish();   // "Total: N checks | PASS: x | FAIL: y"
//      }
//
//  Ya macro se poora main:
//      NOVA_TEST_MAIN("my test") { NOVA_CHECK(true); }
// ============================================================
class Test {
private:
    template <typename A, typename B>
    static bool equalValuesImpl(const A& a, const B& b, std::true_type)
    {
        using Common = typename std::common_type<A, B>::type;
        return static_cast<Common>(a) == static_cast<Common>(b);
    }

    template <typename A, typename B>
    static bool equalValuesImpl(const A& a, const B& b, std::false_type)
    {
        return a == b;
    }

    // operator<< chalta hai ya nahi (non-arithmetic types ke print ke liye)
    template <typename T, typename = void>
    struct HasStreamOut : std::false_type {};
    template <typename T>
    struct HasStreamOut<T, decltype(void(std::declval<std::ostream&>() << std::declval<const T&>()))>
        : std::true_type {};

    template <typename T>
    static std::string valueTextImpl(const T& value)
    {
        if constexpr (std::is_same<T, bool>::value) {
            return value ? "true" : "false";
        } else if constexpr (std::is_floating_point<T>::value) {
            char buffer[64];
            std::snprintf(buffer, sizeof buffer, "%.17g", static_cast<double>(value));
            return std::string(buffer);
        } else if constexpr (std::is_integral<T>::value) {
            return std::to_string(static_cast<long long>(value));
        } else if constexpr (std::is_pointer<T>::value) {
            char buffer[64];
            std::snprintf(buffer, sizeof buffer, "%p", static_cast<const void*>(value));
            return std::string(buffer);
        } else if constexpr (HasStreamOut<T>::value) {
            std::ostringstream out;
            out << value;
            return out.str();
        } else {
            return "<value>";
        }
    }

    static int& passCount();
    static int& failCount();
    static int& totalCount();
    static bool& started();

public:
    static void begin(const std::string& name);
    static void check(bool ok, const std::string& label, const std::string& detail = "");

    static void checkStr(const std::string& label, const std::string& got, const std::string& expected);

    // ---- NOVA_CHECK_EQ ka dil ----
    // Pehle dono operands long long me cast hote the, isliye 1.5 == 1.2 bhi
    // PASS ho jata tha (aur alag type ke pointers compile hi nahi hote the).
    // Ab comparison common type me hota hai aur fail par dono values print hoti hain.
    template <typename A, typename B>
    static void checkEq(const std::string& label, const A& got, const B& expected)
    {
        if (equalValues(got, expected)) {
            check(true, label, "");
            return;
        }
        check(false, label, "got " + valueText(got) + ", expected " + valueText(expected));
    }

    template <typename A, typename B>
    static bool equalValues(const A& a, const B& b)
    {
        return equalValuesImpl(a, b, std::integral_constant<bool, std::is_arithmetic<A>::value &&
                                                                   std::is_arithmetic<B>::value>{});
    }

    template <typename T>
    static std::string valueText(const T& value)
    {
        return valueTextImpl(value);
    }
    static void checkInt(const std::string& label, long long got, long long expected);
    static void checkBool(const std::string& label, bool got, bool expected);
    static void checkNear(const std::string& label, double got, double expected, double epsilon = 1e-9);

    template <typename Fn>
    static void checkThrows(const std::string& label, Fn fn)
    {
        bool threw = false;
        try {
            fn();
        } catch (const std::exception&) {
            threw = true;
        } catch (...) {
            threw = true;
        }
        check(threw, label, threw ? "" : "did not throw");
    }

    template <typename Fn>
    static void checkNoThrow(const std::string& label, Fn fn)
    {
        bool threw = false;
        std::string message;
        try {
            fn();
        } catch (const std::exception& e) {
            threw = true;
            message = e.what();
        } catch (...) {
            threw = true;
            message = "unknown exception";
        }
        check(!threw, label, threw ? ("threw: " + message) : "");
    }

    static int passed();
    static int failed();
    static int total();
    static int finish();          // summary print karta hai, exit code deta hai (0 = sab pass)
    static void reset();
};

} // namespace nova

// ---- macros ----
#define NOVA_CHECK(cond) \
    ::nova::Test::check(static_cast<bool>(cond), #cond, "")

#define NOVA_CHECK_MSG(cond, msg) \
    ::nova::Test::check(static_cast<bool>(cond), #cond, (msg))

#define NOVA_CHECK_TRUE(cond) ::nova::Test::checkBool(#cond, static_cast<bool>(cond), true)
#define NOVA_CHECK_FALSE(cond) ::nova::Test::checkBool(#cond, static_cast<bool>(cond), false)

// NOTE: operands ko common type me compare karta hai (long long cast float
// operands ko truncate kar deta tha: NOVA_CHECK_EQ(1.5, 1.2) -> 1 == 1 = PASS).
#define NOVA_CHECK_EQ(got, expected) \
    ::nova::Test::checkEq(#got " == " #expected, (got), (expected))

// NOTE: ye macros operands ko common type me compare karte hain (long long cast
// float operands ko truncate kar deta tha: NOVA_CHECK_GT(1.5, 1.2) -> 1 > 1 = fail).
#define NOVA_CHECK_NE(got, notExpected) \
    ::nova::Test::check((got) != (notExpected), std::string(#got " != " #notExpected), "")

#define NOVA_CHECK_LT(a, b) \
    ::nova::Test::check((a) < (b), #a " < " #b, "")

#define NOVA_CHECK_LE(a, b) \
    ::nova::Test::check((a) <= (b), #a " <= " #b, "")

#define NOVA_CHECK_GT(a, b) \
    ::nova::Test::check((a) > (b), #a " > " #b, "")

#define NOVA_CHECK_GE(a, b) \
    ::nova::Test::check((a) >= (b), #a " >= " #b, "")

#define NOVA_CHECK_STR_EQ(got, expected) \
    ::nova::Test::checkStr(#got " == " #expected, (got), (expected))

#define NOVA_CHECK_STR_NE(got, notExpected) \
    ::nova::Test::check(std::string(got) != std::string(notExpected), std::string(#got " != " #notExpected), "")

#define NOVA_CHECK_NEAR(got, expected, eps) \
    ::nova::Test::checkNear(#got " ~= " #expected, (got), (expected), (eps))

#define NOVA_CHECK_NEAR_DEFAULT(got, expected) \
    ::nova::Test::checkNear(#got " ~= " #expected, (got), (expected), 1e-9)

#define NOVA_CHECK_THROWS(expr) \
    ::nova::Test::checkThrows(#expr " throws", [&]() { expr; })

#define NOVA_CHECK_NO_THROW(expr) \
    ::nova::Test::checkNoThrow(#expr " no throw", [&]() { expr; })

// poora main ek line me:
#define NOVA_TEST_MAIN(name)          \
    int main()                        \
    {                                 \
        ::nova::Test::begin(name);

#define NOVA_TEST_END()               \
        return ::nova::Test::finish(); \
    }
