# India — validators

Header: `#include <nova/India.hpp>` (ya `nova/India/Validators.hpp`)

Indian documents ke validators. Har validator do tarah se milta hai:

- `isValidX(text)` -> `bool`
- `checkX(text)` -> `nova::India::Validation { bool ok; std::string reason; }`
  (`ok == true` par `reason` khaali; `operator bool()` bhi hai)

Sab validators **case-insensitive** hain aur andar ke space / hyphen / underscore
hata dete hain (`India::normalize()`), isliye `"27 aapfu-0939 f1zv"` bhi chal jaata hai.

```cpp
#include <nova/India.hpp>

nova::India::isValidPin("110001");              // true
nova::India::isValidGstin("27AAPFU0939F1ZV");   // true
auto r = nova::India::checkGstin("27AAPFU0939F1ZX");
r.ok;      // false
r.reason;  // "checksum galat hai (expected V)"
```

| API | Rule |
| --- | --- |
| `checkPin` / `isValidPin` | 6 digit, pehla digit 1-9 |
| `checkGstin` / `isValidGstin` | 15 char: 2 digit state code + 10 char PAN + entity + `Z` + **mod-36 checksum** |
| `gstCheckDigit(first14)` | pehle 14 char ka expected check character (`'0'` = input galat) |
| `gstStateCode(gstin)` | `"27"` (galat par `""`) |
| `isValidGstStateCode(code)` | 01-38, 97, 99 |
| `stateNameFromGstCode(code / int)` | `"27"` -> `"Maharashtra"`, `7` -> `"Delhi"` |
| `checkPan` / `isValidPan` | `AAAAA9999A` + 4th character valid type (`P C H F A T B L J G`) |
| `panTypeName(char)` | `'P'` -> `"Individual"`, `'C'` -> `"Company"` |
| `checkIfsc` / `isValidIfsc` | 4 letter + `'0'` + 6 alphanumeric |
| `checkAadhaar` / `isValidAadhaar` | 12 digit, pehla digit 2-9, **Verhoeff checksum** |
| `maskAadhaar(text)` | `"234123412346"` -> `"XXXX XXXX 2346"` |
| `checkMobile` / `isValidMobile` | 10 digit, 6-9 se shuru, `+91` / `91` / `0` prefix optional |
| `normalizeMobile(text)` | `"+91 98765 43210"` -> `"9876543210"` (galat par `""`) |
| `checkVehicle` / `isValidVehicle` | state code + RTO district (1-2 digit) + series (0-3 letter) + number (1-4 digit); BH series `22BH1234AA` bhi |
| `vehicleStateCode(reg)` / `vehicleStateName(code)` | `"MH12AB1234"` -> `"MH"` -> `"Maharashtra"` |
| `checkUpi` / `isValidUpi` | `naam@handle` — naam 2-80 char `[A-Za-z0-9._-]`, handle 2-64 char `[A-Za-z0-9.]` |
| `upiHandle(upi)` | `"ravi@okaxis"` -> `"okaxis"` |
| `normalize(text)` | trim + uppercase + space/hyphen/underscore/`.` hata do |

## GSTIN checksum (mod-36)

Pehle 14 character ka base-36 value (`0-9` -> 0..9, `A-Z` -> 10..35) leta hai,
even position par 1 se aur odd position par 2 se guna karta hai, phir base-36
digit-sum nikal kar total ka `(36 - sum % 36) % 36` hi 15th character hota hai.

```cpp
nova::India::gstCheckDigit("27AAPFU0939F1Z");   // 'V'
```

## Aadhaar checksum (Verhoeff)

Verhoeff ka `d`, `p` aur `inv` table use hote hain; right se left chalte hue
checksum 0 aaye to number sahi hai.

```cpp
nova::India::isValidAadhaar("234123412346");   // true
nova::India::isValidAadhaar("234123412345");   // false (checksum)
```

## State codes

`stateNameFromGstCode()` GST ke 2-digit codes (01-38, 97, 99) map karta hai.
`vehicleStateName()` vehicle ke 2-letter codes (MH, DL, KA, ...) — purane codes
(OR, UA, TG) bhi valid maane jaate hain.
