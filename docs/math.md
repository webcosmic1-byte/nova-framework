# Math (fluent calculator)

Header: `#include <nova/Math.hpp>`

`nova::Math` ek value ko pakad ke rakhta hai aur har method usi value par kaam karke
`Math&` wapas deta hai — isliye chaining chalti hai. `get()` se result nikalo.

```cpp
double x = nova::Math(10).add(5).multiply(2).sqrt().get();   // 5.477...
```

| Method | Kya karta hai |
|---|---|
| `Math(v)` | value set karo (default 0) |
| `get()` | current value |
| `set(v)` / `reset(v)` | value badlo / 0 par le jao |

## Groups (200 methods)

| Group | Examples |
|---|---|
| Arithmetic | `add`, `subtract`, `multiply`, `divide`, `mod`, `negate`, `square`, `cube`, `reciprocal`, `percent`, `increase`, `decrease` |
| Roots / powers | `sqrt`, `cbrt`, `power`, `root`, `pow2`, `pow3`, `powN`, `hypot`, `exp`, `exp2`, `exp10` |
| Logs | `log`, `log10`, `log2`, `ln`, `logBase`, `log1p`, `logb` |
| Trig | `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sinh`, `cosh`, `tanh`, `sinDeg`, `cosDeg`, `tanDeg` |
| Rounding | `floor`, `ceil`, `round`, `trunc`, `roundTo`, `ceilTo`, `floorTo`, `truncTo`, `snap` |
| Clamp / mix | `clamp`, `min`, `max`, `lerp`, `inverseLerp`, `map`, `remap`, `smoothstep`, `clamp01`, `saturate` |
| Units | `toRadians`, `toDegrees`, `deg2rad`, `rad2deg`, `angleWrap` |
| Checks | `isPositive`, `isNegative`, `isZero`, `isEven`, `isOdd`, `isInteger`, `isPrime`, `primeCheck`, `isnanCheck`, `isinfCheck`, `isfiniteCheck` |
| Statistics | `average`, `sum`, `product`, `harmonic`, `geometric`, `median`-jaisa `quadratic`, `binomial`, `permute`, `combine` |
| Primes / series | `fib`, `fibonacci`, `nextPrime`, `prevPrime`, `factorial`, `gamma` |
| Random | `random(min, max)`, `rand`, `srand(seed)`, `noise`, `perlin` |
| Easing | `easeIn`, `easeOut`, `easeInOut`, `bounce`, `elastic`, `back`, `smooth`, `smootherstep` |
| Constants | `pi`, `e`, `tau`, `phi`, `ln2`, `ln10`, `log10e` |
| Misc | `sign`, `fract`, `integerPart`, `fractionalPart`, `toInt`, `toFloat`, `toPercent`, `toBasisPoints` |

## Example

```cpp
#include <nova/Math.hpp>

nova::Math m(16);
m.sqrt().add(2).multiply(3);          // chain
std::cout << m.get() << "\n";          // 18

nova::Math(37).isPrime().get();        // 1
nova::Math(3.14159).roundTo(2).get();  // 3.14
nova::Math(150).clamp(0, 100).get();   // 100
nova::Math(0.25).lerp(1.0, 0.5).get(); // 0.625
```

`Math::isPrime()` jaise checks 1.0 / 0.0 dete hain (double hi value hai).

Example file: `examples/math_example.cpp`
