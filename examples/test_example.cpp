// ============================================================
//  examples/test_example.cpp — nova::Test (chhote assert macros)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_test_example
//      ./build/example_test_example
// ============================================================

#include <nova/String/Str.hpp>
#include <nova/Test.hpp>

#include <stdexcept>
#include <string>

NOVA_TEST_MAIN("nova::Str demo")

    // simple checks
    NOVA_CHECK(1 + 1 == 2);
    NOVA_CHECK_TRUE(true);
    NOVA_CHECK_FALSE(false);
    NOVA_CHECK_EQ(4, 2 + 2);
    NOVA_CHECK_NE(4, 5);
    NOVA_CHECK_LT(1, 2);
    NOVA_CHECK_LE(2, 2);
    NOVA_CHECK_GT(3, 2);
    NOVA_CHECK_GE(3, 3);

    // string checks
    NOVA_CHECK_STR_EQ(nova::Str("  Hi  ").trim().get(), "Hi");
    NOVA_CHECK_STR_NE(nova::Str("a").get(), "b");

    // double approx
    NOVA_CHECK_NEAR(0.1 + 0.2, 0.3, 1e-9);
    NOVA_CHECK_NEAR_DEFAULT(0.5 * 2, 1.0);

    // exceptions
    NOVA_CHECK_THROWS(throw std::runtime_error("boom"));
    NOVA_CHECK_NO_THROW({ int x = 1 + 1; (void)x; });

    // apna message
    NOVA_CHECK_MSG(nova::Str("hello").startsWith("he"), "startsWith check");

    // ek fail kaise dikhta hai (jaan-boojh kar galat — report me FAIL dikhega)
    NOVA_CHECK_EQ(nova::Str("42").toInt(), 42);

NOVA_TEST_END()
