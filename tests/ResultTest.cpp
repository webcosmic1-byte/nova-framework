// ============================================================
//  nova::Result / nova::Error self-check
// ============================================================

#include <nova/Result.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Result")

    // ---- Error ----
    {
        const Error e("kuch galat");
        NOVA_CHECK_STR_EQ(e.message(), "kuch galat");
        NOVA_CHECK_EQ(e.code(), 0);
        NOVA_CHECK_FALSE(e.empty());
        NOVA_CHECK_STR_EQ(e.toString(), "kuch galat");

        const Error e2(404, "page nahi mila");
        NOVA_CHECK_EQ(e2.code(), 404);
        NOVA_CHECK_STR_EQ(e2.message(), "page nahi mila");
        NOVA_CHECK_STR_EQ(e2.toString(), "[404] page nahi mila");
        NOVA_CHECK_FALSE(e2.empty());

        const Error empty;
        NOVA_CHECK_TRUE(empty.empty());
        NOVA_CHECK_STR_EQ(empty.toString(), "");

        const Error fromChar("char se");
        NOVA_CHECK_STR_EQ(fromChar.message(), "char se");
    }

    // ---- Result<T>: ok ----
    {
        const Result<int> r = Result<int>::ok(42);
        NOVA_CHECK_TRUE(r.isOk());
        NOVA_CHECK_FALSE(r.isError());
        NOVA_CHECK_TRUE(static_cast<bool>(r));
        NOVA_CHECK_EQ(r.value(), 42);
        NOVA_CHECK_EQ(*r, 42);
        NOVA_CHECK_EQ(r.valueOr(0), 42);
    }

    // ---- Result<T>: fail ----
    {
        const Result<int> r = Result<int>::fail(Error("kuch galat"));
        NOVA_CHECK_FALSE(r.isOk());
        NOVA_CHECK_TRUE(r.isError());
        NOVA_CHECK_FALSE(static_cast<bool>(r));
        NOVA_CHECK_STR_EQ(r.error().message(), "kuch galat");
        NOVA_CHECK_EQ(r.valueOr(0), 0);
    }

    // ---- galat side chhune par ResultError ----
    {
        Result<int> ok = Result<int>::ok(1);
        NOVA_CHECK_THROWS(ok.error());

        Result<int> bad = Result<int>::fail(Error("x"));
        NOVA_CHECK_THROWS(bad.value());
        NOVA_CHECK_THROWS(*bad);
    }

    // ---- value/error mutable access ----
    {
        Result<int> r = Result<int>::ok(10);
        r.value() = 20;
        NOVA_CHECK_EQ(r.value(), 20);

        Result<int> bad = Result<int>::fail(Error("pehla"));
        bad.error() = Error("doosra");
        NOVA_CHECK_STR_EQ(bad.error().message(), "doosra");
    }

    // ---- string value + operator-> ----
    {
        const Result<std::string> r = Result<std::string>::ok("namaste");
        NOVA_CHECK_STR_EQ(r.value(), "namaste");
        NOVA_CHECK_EQ(r->size(), 7u);
        NOVA_CHECK_STR_EQ(*r, "namaste");
        NOVA_CHECK_STR_EQ(r.valueOr("fallback"), "namaste");
    }

    // ---- custom error type ----
    {
        const Result<int, std::string> r = Result<int, std::string>::fail("custom error");
        NOVA_CHECK_TRUE(r.isError());
        NOVA_CHECK_STR_EQ(r.error(), "custom error");
        NOVA_CHECK_EQ(r.valueOr(-1), -1);
    }

    // ---- Result<void> ----
    {
        const Result<void> ok = Result<void>::ok();
        NOVA_CHECK_TRUE(ok.isOk());
        NOVA_CHECK_TRUE(static_cast<bool>(ok));
        NOVA_CHECK_THROWS(ok.error());

        const Result<void> bad = Result<void>::fail(Error("fail ho gaya"));
        NOVA_CHECK_TRUE(bad.isError());
        NOVA_CHECK_FALSE(static_cast<bool>(bad));
        NOVA_CHECK_STR_EQ(bad.error().message(), "fail ho gaya");
    }

    // ---- value type bina default constructor ke bhi chalta hai ----
    {
        struct NoDefault {
            int v;
            explicit NoDefault(int x) : v(x) {}
        };
        const Result<NoDefault> r = Result<NoDefault>::ok(NoDefault(5));
        NOVA_CHECK_EQ(r.value().v, 5);
        const Result<NoDefault> bad = Result<NoDefault>::fail(Error("nope"));
        NOVA_CHECK_EQ(bad.valueOr(NoDefault(9)).v, 9);
    }

NOVA_TEST_END()
