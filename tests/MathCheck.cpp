// ============================================================
//  nova-framework :: Math self-check
//
//  Build & run (from the repo root, PC):
//      g++ -std=c++17 -Iinclude main.cpp src/Math.cpp -o math_check
//      ./math_check
//
//  CxxDroid (Android): it compiles ONE file at a time, so you must either
//    (a) hold the Compile button -> "Compile multiple source code files"
//        and add src/Math.cpp, or
//    (b) just run Math_check_single.cpp (everything in one file).
//  Without that you get "undefined reference to nova::Math::..." at link time.
//
//  Every one of the 200 fluent methods is exercised once, plus the
//  accessors, chaining and the divide-by-zero guards.
//  Exit code 0 = all checks passed, 1 = something failed.
// ============================================================

#include <nova/Math.hpp>

#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

using nova::Math;

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double E  = 2.71828182845904523536;

int gPass = 0;
int gFail = 0;
int gNum  = 0;

void check(const char* name, double got, double expected, double tol = 1e-9)
{
    ++gNum;
    const double scale = std::fmax(1.0, std::fmax(std::fabs(got), std::fabs(expected)));
    const bool ok = !std::isnan(got) && std::fabs(got - expected) <= tol * scale;

    if (ok) {
        ++gPass;
        std::printf("[PASS] %3d  %-18s got %.10g\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-18s got %.10g, expected %.10g\n", gNum, name, got, expected);
    }
}

void checkTrue(const char* name, bool cond, double got)
{
    ++gNum;
    if (cond) {
        ++gPass;
        std::printf("[PASS] %3d  %-18s got %.10g\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-18s got %.10g\n", gNum, name, got);
    }
}

template <typename Fn>
void checkThrows(const char* name, Fn fn)
{
    ++gNum;
    bool threw = false;
    try {
        fn();
    } catch (const std::domain_error&) {
        threw = true;
    } catch (...) {
    }
    if (threw) {
        ++gPass;
        std::printf("[PASS] %3d  %-18s threw std::domain_error as expected\n", gNum, name);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-18s did NOT throw\n", gNum, name);
    }
}

} // namespace

int main()
{
    std::printf("nova::Math self-check\n");
    std::printf("=====================\n\n");

    // ---------- constructor, accessors, chaining ----------
    check("ctor/default",   Math().get(), 0.0);
    check("ctor/value",     Math(7).get(), 7.0);
    check("set",            Math(1).set(9).get(), 9.0);
    check("reset",          Math(9).reset().get(), 0.0);
    check("reset/value",    Math(9).reset(4).get(), 4.0);

    check("chain/sheet",    Math(10).add(5).multiply(2).sqrt().get(), std::sqrt(30.0));
    check("chain/fluent",   Math(10).chainAdd(5).chainSub(2).chainMul(2).chainDiv(4).get(), 6.5);

    {
        Math m(10);
        m.add(5).multiply(2);
        check("chain/same obj", m.get(), 30.0);
    }

    std::printf("\n--- 1-50 arithmetic, roots, logs, trig, rounding, percentages ---\n");
    check("add",            Math(10).add(5).get(), 15.0);
    check("subtract",       Math(10).subtract(4).get(), 6.0);
    check("multiply",       Math(3).multiply(4).get(), 12.0);
    check("divide",         Math(12).divide(4).get(), 3.0);
    check("power",          Math(2).power(10).get(), 1024.0);
    check("sqrt",           Math(100).sqrt().get(), 10.0);
    check("cbrt",           Math(27).cbrt().get(), 3.0);
    check("abs",            Math(-5).abs().get(), 5.0);
    check("fabs",           Math(-2.5).fabs().get(), 2.5);
    check("floor",          Math(3.7).floor().get(), 3.0);
    check("ceil",           Math(3.2).ceil().get(), 4.0);
    check("round",          Math(3.7).round().get(), 4.0);
    check("trunc",          Math(3.9).trunc().get(), 3.0);
    check("exp",            Math(0).exp().get(), 1.0);
    check("log",            Math(E).log().get(), 1.0);
    check("log10",          Math(1000).log10().get(), 3.0);
    check("log2",           Math(8).log2().get(), 3.0);
    check("log(base)",      Math(100).log(10).get(), 2.0);
    check("sin",            Math(0).sin().get(), 0.0);
    check("cos",            Math(0).cos().get(), 1.0);
    check("tan",            Math(0).tan().get(), 0.0);
    check("asin",           Math(0).asin().get(), 0.0);
    check("acos",           Math(1).acos().get(), 0.0);
    check("atan",           Math(0).atan().get(), 0.0);
    check("atan2",          Math(1).atan2(1).get(), PI / 4.0);
    check("sinh",           Math(0).sinh().get(), 0.0);
    check("cosh",           Math(0).cosh().get(), 1.0);
    check("tanh",           Math(0).tanh().get(), 0.0);
    check("asinh",          Math(0).asinh().get(), 0.0);
    check("acosh",          Math(1).acosh().get(), 0.0);
    check("atanh",          Math(0).atanh().get(), 0.0);
    check("hypot",          Math(3).hypot(4).get(), 5.0);
    check("fmod",           Math(10).fmod(3).get(), 1.0);
    check("remainder",      Math(10).remainder(3).get(), 1.0);
    check("fmax",           Math(2).fmax(5).get(), 5.0);
    check("fmin",           Math(2).fmin(5).get(), 2.0);
    check("square",         Math(3).square().get(), 9.0);
    check("cube",           Math(3).cube().get(), 27.0);
    check("reciprocal",     Math(4).reciprocal().get(), 0.25);
    check("negate",         Math(5).negate().get(), -5.0);
    check("positive",       Math(-5).positive().get(), 5.0);
    check("mod",            Math(10).mod(3).get(), 1.0);
    check("addInt",         Math(10).addInt(5).get(), 15.0);
    check("subtractInt",    Math(10).subtractInt(5).get(), 5.0);
    check("multiplyInt",    Math(10).multiplyInt(5).get(), 50.0);
    check("divideInt",      Math(10).divideInt(5).get(), 2.0);
    check("percent",        Math(10).percent(25).get(), 2.5);
    check("percentageOf",   Math(200).percentageOf(500).get(), 40.0);
    check("percentChange",  Math(10).percentChange(5).get(), 100.0);
    check("increase",       Math(50).increase(10).get(), 55.0);

    std::printf("\n--- 51-100 clamping, interpolation, units, gamma & error fns ---\n");
    check("decrease",       Math(10).decrease(10).get(), 9.0);
    check("clamp",          Math(10).clamp(0, 5).get(), 5.0);
    check("min",            Math(10).min(3).get(), 3.0);
    check("max",            Math(10).max(30).get(), 30.0);
    check("lerp",           Math(10).lerp(20, 0.5).get(), 15.0);
    check("inverseLerp",    Math(15).inverseLerp(10, 20).get(), 0.5);
    check("map",            Math(5).map(0, 10, 0, 100).get(), 50.0);
    check("remap",          Math(5).remap(0, 10, 100, 200).get(), 150.0);
    check("smoothstep",     Math(0.5).smoothstep(0, 1).get(), 0.5);
    check("normalize",      Math(5).normalize(0, 10).get(), 0.5);
    check("sign",           Math(-2).sign().get(), -1.0);
    check("signum",         Math(3).signum().get(), 1.0);
    check("isPositive",     Math(5).isPositive().get(), 1.0);
    check("isNegative",     Math(-5).isNegative().get(), 1.0);
    check("isZero",         Math(0).isZero().get(), 1.0);
    check("isEven",         Math(10).isEven().get(), 1.0);
    check("isOdd",          Math(3).isOdd().get(), 1.0);
    check("isInteger",      Math(4).isInteger().get(), 1.0);
    check("toRadians",      Math(180).toRadians().get(), PI);
    check("toDegrees",      Math(PI).toDegrees().get(), 180.0);
    check("deg2rad",        Math(90).deg2rad().get(), PI / 2.0);
    check("rad2deg",        Math(PI / 2.0).rad2deg().get(), 90.0);
    check("factorial",      Math(5).factorial().get(), 120.0);
    check("gamma",          Math(5).gamma().get(), 24.0);
    check("tgamma",         Math(4).tgamma().get(), 6.0);
    check("lgamma",         Math(2).lgamma().get(), 0.0);
    check("erf",            Math(0).erf().get(), 0.0);
    check("erfc",           Math(0).erfc().get(), 1.0);
    check("exp2",           Math(3).exp2().get(), 8.0);
    check("exp10",          Math(2).exp10().get(), 100.0);
    check("expm1",          Math(0).expm1().get(), 0.0);
    check("log1p",          Math(0).log1p().get(), 0.0);
    check("logb",           Math(8).logb().get(), 3.0);
    check("cbrtRoot",       Math(8).cbrtRoot().get(), 2.0);
    check("root",           Math(16).root(2).get(), 4.0);
    check("nthRoot",        Math(27).nthRoot(3).get(), 3.0);
    check("pow10",          Math(0).pow10(3).get(), 1000.0);
    check("pow2",           Math(5).pow2().get(), 25.0);
    check("pow3",           Math(2).pow3().get(), 8.0);
    check("powN",           Math(2).powN(5).get(), 32.0);
    check("sqrtAbs",        Math(-4).sqrtAbs().get(), 2.0);
    check("ln",             Math(E).ln().get(), 1.0);
    check("logBase",        Math(8).logBase(2).get(), 3.0);
    check("antilog",        Math(3).antilog(10).get(), 1000.0);
    check("gcd",            Math(12).gcd(18).get(), 6.0);
    check("lcm",            Math(12).lcm(18).get(), 36.0);
    check("average",        Math(10).average(20).get(), 15.0);
    check("sum",            Math(10).sum(5).get(), 15.0);
    check("product",        Math(10).product(5).get(), 50.0);
    check("diff",           Math(10).diff(5).get(), 5.0);

    std::printf("\n--- 101-150 percent helpers, rounding, inverses, constants, C99 extras ---\n");
    check("addPercent",     Math(100).addPercent(10).get(), 110.0);
    check("subPercent",     Math(100).subPercent(10).get(), 90.0);
    check("mulPercent",     Math(100).mulPercent(10).get(), 10.0);
    check("divPercent",     Math(100).divPercent(50).get(), 200.0);
    check("roundTo",        Math(3.14159).roundTo(2).get(), 3.14);
    check("ceilTo",         Math(3.141).ceilTo(2).get(), 3.15);
    check("floorTo",        Math(3.149).floorTo(2).get(), 3.14);
    check("truncTo",        Math(3.149).truncTo(2).get(), 3.14);
    check("snap",           Math(10).snap(3).get(), 9.0);
    check("wrap",           Math(-5).wrap(0, 360).get(), 355.0);
    check("angleWrap",      Math(370.0 * PI / 180.0).angleWrap().get(), 10.0 * PI / 180.0);
    check("distanceTo",     Math(10).distanceTo(4).get(), 6.0);
    check("absDiff",        Math(10).absDiff(4).get(), 6.0);
    check("squared",        Math(3).squared().get(), 9.0);
    check("cubed",          Math(3).cubed().get(), 27.0);
    check("inv",            Math(4).inv().get(), 0.25);
    check("invSquare",      Math(2).invSquare().get(), 0.25);
    check("invCube",        Math(2).invCube().get(), 0.125);
    check("expNeg",         Math(0).expNeg().get(), 1.0);
    check("logNeg",         Math(-1).logNeg().get(), 0.0);
    check("sinDeg",         Math(90).sinDeg().get(), 1.0);
    check("cosDeg",         Math(0).cosDeg().get(), 1.0);
    check("tanDeg",         Math(45).tanDeg().get(), 1.0);
    check("asinDeg",        Math(1).asinDeg().get(), 90.0);
    check("acosDeg",        Math(0).acosDeg().get(), 90.0);
    check("atanDeg",        Math(1).atanDeg().get(), 45.0);
    check("sinhDeg",        Math(0).sinhDeg().get(), 0.0);
    check("coshDeg",        Math(0).coshDeg().get(), 1.0);
    check("degrees",        Math(PI).degrees().get(), 180.0);
    check("radians",        Math(180).radians().get(), PI);
    check("pi",             Math(0).pi().get(), PI);
    check("e",              Math(0).e().get(), E);
    check("tau",            Math(0).tau().get(), 2.0 * PI);
    check("phi",            Math(0).phi().get(), 1.6180339887498949);
    check("ln2",            Math(0).ln2().get(), 0.6931471805599453);
    check("log10e",         Math(0).log10e().get(), std::log10(E));
    check("ln10",           Math(0).ln10().get(), 2.302585092994046);
    check("hypot3",         Math(5).hypot3(12, 0).get(), 13.0);
    check("hypotN",         Math(2).hypotN(3, 6, 0).get(), 7.0);
    check("fdim",           Math(5).fdim(3).get(), 2.0);
    check("fma",            Math(2).fma(3, 4).get(), 10.0);
    check("scalb",          Math(3).scalb(2).get(), 12.0);
    check("scalbn",         Math(3).scalbn(2).get(), 12.0);
    check("nextafter",      Math(5).nextafter(10).get(), 5.0, 1e-12);
    check("copysign",       Math(-3).copysign(2).get(), 3.0);
    check("isnanCheck",     Math(std::numeric_limits<double>::quiet_NaN()).isnanCheck().get(), 1.0);
    check("isinfCheck",     Math(std::numeric_limits<double>::infinity()).isinfCheck().get(), 1.0);
    check("isfiniteCheck",  Math(1).isfiniteCheck().get(), 1.0);
    check("finite",         Math(1).finite().get(), 1.0);
    check("ceilDiv",        Math(10).ceilDiv(3).get(), 4.0);

    std::printf("\n--- 151-200 division/mod helpers, statistics, distributions, primes, easing, misc ---\n");
    check("floorDiv",       Math(10).floorDiv(3).get(), 3.0);
    check("modPositive",    Math(5).modPositive(-3).get(), 2.0);
    check("euclideanMod",   Math(-1).euclideanMod(5).get(), 4.0);
    check("harmonic",       Math(3).harmonic(6).get(), 4.0);
    check("geometric",      Math(4).geometric(9).get(), 6.0);
    check("quadratic",      Math(2).quadratic(1, 2).get(), 8.0);
    check("cubic",          Math(2).cubic(1, 2, 3).get(), 22.0);
    check("sigmoid",        Math(0).sigmoid().get(), 0.5);
    check("softplus",       Math(0).softplus().get(), std::log(2.0));
    check("softsign",       Math(3).softsign().get(), 0.75);
    check("tanhInv",        Math(0).tanhInv().get(), 0.0);
    check("logistic",       Math(0).logistic(1).get(), 0.5);
    check("gaussian",       Math(0).gaussian(0, 1).get(), 0.3989422804014327);
    check("bellCurve",      Math(0).bellCurve(0, 1).get(), 0.3989422804014327);
    check("poisson",        Math(0).poisson(0).get(), 1.0);
    check("poisson/x",      Math(2).poisson(2).get(), std::exp(-2.0) * 4.0 / 2.0);
    check("binomial",       Math(2).binomial(5, 2).get(), 10.0);
    check("permute",        Math(2).permute(5, 2).get(), 20.0);
    check("combine",        Math(2).combine(5, 2).get(), 10.0);
    check("fib",            Math(10).fib().get(), 55.0);
    check("fibonacci",      Math(0).fibonacci(10).get(), 55.0);
    check("primeCheck",     Math(7).primeCheck().get(), 1.0);
    check("isPrime",        Math(9).isPrime().get(), 0.0);
    check("nextPrime",      Math(7).nextPrime().get(), 11.0);
    check("prevPrime",      Math(7).prevPrime().get(), 5.0);

    {
        const double r = Math(0).random(1, 2).get();
        checkTrue("random", r >= 1.0 && r <= 2.0, r);
    }
    {
        const double r = Math(0).rand().get();
        checkTrue("rand", r >= 0.0 && r < 1.0, r);
    }
    {
        Math(0).srand(42);
        const double a = Math(0).rand().get();
        Math(0).srand(42);
        const double b = Math(0).rand().get();
        checkTrue("srand/deterministic", a == b && a >= 0.0 && a < 1.0, a);
    }
    {
        const double n = Math(0).noise().get();
        checkTrue("noise", n >= 0.0 && n < 1.0, n);
    }
    {
        const double p1 = Math(0).perlin(0.5).get();
        const double p2 = Math(0).perlin(0.5).get();
        checkTrue("perlin/range", p1 >= -1.0 && p1 <= 1.0 && p1 == p2, p1);
    }
    check("smooth",         Math(0).smooth(0.25).get(), 0.15625);
    check("smootherstep",   Math(0.5).smootherstep(0, 1).get(), 0.5);
    check("easeIn",         Math(0).easeIn(2).get(), 4.0);
    check("easeOut",        Math(0).easeOut(0.5).get(), 0.75);
    check("easeInOut",      Math(0).easeInOut(0.5).get(), 0.5);
    check("bounce",         Math(0).bounce(1.0).get(), 1.0);
    check("elastic",        Math(0).elastic(1.0).get(), 1.0);
    check("back",           Math(0).back(1.0).get(), 1.0);
    check("clamp01",        Math(3.5).clamp01().get(), 1.0);
    check("saturate",       Math(-1).saturate().get(), 0.0);
    check("fract",          Math(-3.7).fract().get(), 0.3);
    check("integerPart",    Math(3.7).integerPart().get(), 3.0);
    check("fractionalPart", Math(3.7).fractionalPart().get(), 0.7);
    check("toInt",          Math(5.9).toInt().get(), 5.0);
    check("toFloat",        Math(3.9).toFloat().get(), 3.9, 1e-6);
    check("toPercent",      Math(0.25).toPercent().get(), 25.0);
    check("toBasisPoints",  Math(0.25).toBasisPoints().get(), 2500.0);
    check("chainAdd",       Math(10).chainAdd(5).get(), 15.0);
    check("chainSub",       Math(10).chainSub(5).get(), 5.0);
    check("chainMul",       Math(10).chainMul(5).get(), 50.0);
    check("chainDiv",       Math(10).chainDiv(5).get(), 2.0);

    std::printf("\n--- guards (invalid input must throw std::domain_error) ---\n");
    checkThrows("divide/0",      [] { Math(1).divide(0); });
    checkThrows("divideInt/0",   [] { Math(1).divideInt(0); });
    checkThrows("log(base=1)",   [] { Math(1).log(1); });
    checkThrows("logBase(0)",    [] { Math(1).logBase(0); });
    checkThrows("reciprocal/0",  [] { Math(0).reciprocal(); });
    checkThrows("factorial/-1",  [] { Math(-1).factorial(); });

    std::printf("\n--- big values (must not crash / UB) ---\n");
    checkTrue("toInt/huge finite", std::isfinite(Math(1e300).toInt().get()), Math(1e300).toInt().get());
    checkTrue("factorial/200 is inf", std::isinf(Math(200).factorial().get()), Math(200).factorial().get());
    check("gcd/huge", Math(1e300).gcd(2).get(), 1.0);
    checkTrue("lcm/overflow is inf", std::isinf(Math(1e300).lcm(2).get()), Math(1e300).lcm(2).get());
    checkTrue("fib/huge is inf", std::isinf(Math(1e300).fib().get()), Math(1e300).fib().get());
    checkTrue("isPrime/huge", Math(1e300).isPrime().get() == 0.0 || Math(1e300).isPrime().get() == 1.0, Math(1e300).isPrime().get());
    checkTrue("scalb/huge exp", std::isfinite(Math(1).scalb(1e300).get()) || std::isinf(Math(1).scalb(1e300).get()), Math(1).scalb(1e300).get());
    checkTrue("perlin/huge x", std::isfinite(Math(0).perlin(1e300).get()), Math(0).perlin(1e300).get());
    checkThrows("root(0)",       [] { Math(4).root(0); });
    checkThrows("chainDiv/0",    [] { Math(1).chainDiv(0); });

    std::printf("\n--- regression: lcm sign, isEven/isOdd, noise ---\n");
    checkTrue("lcm/negative overflow is inf", std::isinf(Math(-4e18).lcm(3e18).get()), Math(-4e18).lcm(3e18).get());
    checkTrue("lcm/negative ok", std::fabs(Math(-4).lcm(6).get() - 12.0) < 1e-9, Math(-4).lcm(6).get());
    check("isOdd/non-integer", Math(2.5).isOdd().get(), 0.0);
    check("isEven/non-integer", Math(2.5).isEven().get(), 0.0);
    check("isEven/even", Math(4).isEven().get(), 1.0);
    check("isOdd/odd", Math(3).isOdd().get(), 1.0);
    checkTrue("noise/huge finite", std::isfinite(Math(1e308).noise().get()), Math(1e308).noise().get());
    checkTrue("noise/huge in [0,1)", Math(1e308).noise().get() >= 0.0 && Math(1e308).noise().get() < 1.0, Math(1e308).noise().get());

    std::printf("\n=====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    if (gFail == 0) {
        std::printf("ALL CHECKS PASSED\n");
    } else {
        std::printf("SOME CHECKS FAILED\n");
    }
    return gFail == 0 ? 0 : 1;
}
