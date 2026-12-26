# Version (semver 2.0.0)

Header: `#include <nova/Version.hpp>`

```cpp
#include <nova/Version.hpp>

nova::Version v("1.2.3-beta.1+build.5");
v.major(); v.minor(); v.patch();        // 1, 2, 3
v.prerelease();                          // {"beta", "1"}
v.build();                               // {"build", "5"}
v.toString();                            // "1.2.3-beta.1+build.5"
v.toCoreString();                        // "1.2.3"
v.bumpMinor();                           // 1.3.0
v.isStable();                            // false
nova::Version::parse("2.0.0") < v;       // comparison
```

## Order (semver section 11)

`major -> minor -> patch -> prerelease`; build metadata comparison me nahi aata.
`"1.0.0-alpha" < "1.0.0-alpha.1" < "1.0.0-beta" < "1.0.0"`.
Isliye `"1.0.0+a" == "1.0.0+b"`. Exact text match ke liye `equalsExact()`.

## Methods

| Group | Methods |
|---|---|
| Construct | `Version()`, `Version(major, minor, patch)`, `Version(major, minor, patch, pre, build)`, `Version(text)` |
| Parse | `parse`, `fromString`, `tryParse(text, out)`, `isValid(text)`, `zero()` |
| Library | `Version::library()`, `Version::libraryString()`, `NOVA_VERSION_STRING`, `NOVA_VERSION_MAJOR/MINOR/PATCH` |
| Components | `major`, `minor`, `patch`, `prerelease`, `build` |
| Text | `toString`, `toCoreString`, `toStringWithoutBuild`, `prereleaseString`, `buildString` |
| Checks | `isPrerelease`, `isStable`, `hasBuild`, `isZero`, `sameMajor`, `sameMinor` |
| Bumps | `bumpMajor`, `bumpMinor`, `bumpPatch`, `withPrerelease`, `withoutPrerelease`, `withBuild`, `withoutBuild` |
| Ranges | `satisfiesCaret(base)` (`^1.2.0`), `satisfiesTilde(base)` (`~1.2.0`) |
| Compare | `compare`, `equalsExact`, `==`, `!=`, `<`, `<=`, `>`, `>=`, `std::hash` |

Galat text -> `nova::VersionError` (tryParse/isValid throw nahi karte).

Example file: `examples/version_example.cpp`
