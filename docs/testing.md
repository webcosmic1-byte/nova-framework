# Test (chhote assert macros)

Header: `#include <nova/Test.hpp>`

Har test me apna 40-line ka harness likhne ki zaroorat nahi — `nova::Test` counters
rakhta hai aur `finish()` summary print karke exit code deta hai (0 = sab pass).

```cpp
#include <nova/Test.hpp>

int main() {
    nova::Test::begin("nova::Math");
    NOVA_CHECK(1 + 1 == 2);
    NOVA_CHECK_EQ(4, 2 + 2);
    NOVA_CHECK_STR_EQ(nova::Str(" a ").trim().get(), "a");
    NOVA_CHECK_THROWS(throw std::runtime_error("boom"));
    return nova::Test::finish();
}
```

Ya poora `main` macro se:

```cpp
NOVA_TEST_MAIN("my test")
    NOVA_CHECK(true);
NOVA_TEST_END()
```

## Macros

| Macro | Kya check karta hai |
|---|---|
| `NOVA_CHECK(cond)` | cond true |
| `NOVA_CHECK_MSG(cond, msg)` | cond true + apna message |
| `NOVA_CHECK_TRUE(cond)` / `NOVA_CHECK_FALSE(cond)` | bool |
| `NOVA_CHECK_EQ(got, expected)` / `NOVA_CHECK_NE(got, notExpected)` | integer compare |
| `NOVA_CHECK_LT`, `NOVA_CHECK_LE`, `NOVA_CHECK_GT`, `NOVA_CHECK_GE` | ordering |
| `NOVA_CHECK_STR_EQ(got, expected)` / `NOVA_CHECK_STR_NE(...)` | string compare |
| `NOVA_CHECK_NEAR(got, expected, eps)` | double approx |
| `NOVA_CHECK_NEAR_DEFAULT(got, expected)` | eps = 1e-9 |
| `NOVA_CHECK_THROWS(expr)` | exception aata hai |
| `NOVA_CHECK_NO_THROW(expr)` | exception nahi aata |

## Test class

`Test::begin(name)`, `Test::check(ok, label, detail)`, `checkStr(label, got, expected)`,
`checkInt(label, got, expected)`, `checkBool(label, got, expected)`,
`checkNear(label, got, expected, eps)`, `checkThrows(label, fn)`,
`checkNoThrow(label, fn)`, `passed()`, `failed()`, `total()`, `finish()`, `reset()`.

Example file: `examples/test_example.cpp`
