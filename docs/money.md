# Money

Header: `#include <nova/Money.hpp>` (ya alag-alag: `nova/Money/Money.hpp`, `nova/Money/NumberFormat.hpp`)

Paisa **paise** me store hota hai — `int64`, koi float nahi. Isliye `0.1 + 0.2` wala
rounding ka jhanjhat nahi aata. Rate (jaise 18% GST) `double` me aata hai, par result
paise me round hokar hi store hota hai.

Rounding rule har jagah **half away from zero** hai: `1.5 -> 2`, `-1.5 -> -2`.

## Money

```cpp
#include <nova/Money/Money.hpp>

nova::Money a = nova::Money::fromRupees(123456, 78);   // 123456.78
nova::Money b = nova::Money::fromPaise(12345678);      // wahi cheez
nova::Money c = nova::Money::parse("\xE2\x82\xB9" "1,234.56");   // "₹1,234.56"
```

| API | Kaam |
| --- | --- |
| `fromPaise(int64)` | seedha paise se |
| `fromRupees(rupees, paise = 0)` | rupaye + paise (dono ek hi sign ke) |
| `parse(text)` | "₹1,234.56" / "Rs. 1,234.56" / "INR 1234" / "1,234.5" / "-12.50" — galat par `std::invalid_argument` |
| `tryParse(text, out)` | wahi, par `bool` deta hai, kabhi throw nahi |
| `paise()` / `rupees()` / `paisePart()` | kul paise / pure rupaye / 0-99 paise |
| `isZero()` / `isNegative()` / `abs()` | |
| `format(symbol)` | "₹1,23,456.78" (Indian grouping) |
| `toString()` | `format(Money::defaultSymbol())` — default symbol `₹` |
| `formatPlain()` | "1,23,456.78" (symbol ke bina) |
| `formatWestern()` | "123,456.78" (3-3 digit ke group) |
| `toWords()` | "one lakh twenty-three thousand four hundred fifty-six rupees and seventy-eight paise only" |
| `+` `-` `-x` `* int64` `/ int64` `+=` `-=` `*=` | arithmetic (`/ 0` par throw) |
| `== != < <= > >=` | comparison |
| `percent(double)` | is amount ka x% (rounded) |
| `roundToRupee()` / `roundTo(unitPaise)` | nearest rupee / nearest multiple |
| `floorToRupee()` / `ceilToRupee()` | niche / upar wala rupee |

### GST — base + gst = total

```cpp
auto b = nova::Money::gstBreakup(nova::Money::fromRupees(1180), 18.0);
b.base;   // ₹1,000.00
b.gst;    // ₹180.00
b.total;  // ₹1,180.00   (base + gst == total, paise tak exact)

nova::Money::gstFromBase(nova::Money::fromRupees(1000), 18.0);   // ₹180.00
nova::Money::totalWithGst(nova::Money::fromRupees(1000), 18.0);  // ₹1,180.00
nova::Money::baseFromTotal(nova::Money::fromRupees(1180), 18.0); // ₹1,000.00
```

`gstBreakup()` me `gst = total - base` hota hai, isliye teeno hisse jodne par
exactly total aata hai — chahe rate 5% ya 18% ho.

## NumberFormat

```cpp
#include <nova/Money/NumberFormat.hpp>

nova::NumberFormat::indian(1234567);         // "12,34,567"
nova::NumberFormat::western(1234567);        // "1,234,567"
nova::NumberFormat::plain(1234567);          // "1234567"
nova::NumberFormat::indianFixed(123456.78);  // "1,23,456.78"
nova::NumberFormat::westernFixed(123456.5, 1); // "123,456.5"
nova::NumberFormat::compactIndian(120000);   // "1.2 lakh"
nova::NumberFormat::compactIndian(34000000); // "3.4 crore"
nova::NumberFormat::compactWestern(1200000); // "1.2M"
nova::NumberFormat::ordinal(21);             // "21st"
```

| API | Kaam |
| --- | --- |
| `indian(int64)` | Indian grouping: 1,23,456 |
| `western(int64)` | 123,456 |
| `plain(int64)` | 123456 (koi grouping nahi) |
| `indianFixed(double, decimals = 2)` | decimals ke saath, Indian grouping |
| `westernFixed(double, decimals = 2)` | decimals ke saath, Western grouping |
| `compactIndian(double)` | "1.2 thousand" / "1.2 lakh" / "3.4 crore" (int bhi chalega) |
| `compactWestern(double)` | "1.5K" / "1.2M" / "1.2B" |
| `ordinal(int64)` | "1st", "2nd", "3rd", "11th" |

`compactIndian` me `.0` hata diya jaata hai: `100000 -> "1 lakh"`.
