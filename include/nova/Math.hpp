#pragma once

#include <cmath>
#include <limits>
#include <algorithm>
#include <stdexcept>

namespace nova {

// ============================================================
//  nova::Math — Fluent Mathematical Operations
//  All methods return Math& to enable method chaining.
//  The internal `value` stores the current result.
//
//  Usage:
//      nova::Math(10).add(5).multiply(2).sqrt().get();   // 5.477...
// ============================================================
class Math {
private:
    double value;   // <-- data saved here for chaining

public:
    // ---- Constructor & Accessors ----
    explicit Math(double v = 0.0) : value(v) {}
    double get() const { return value; }
    Math& set(double v) { value = v; return *this; }
    Math& reset(double v = 0.0) { value = v; return *this; }

    // ---- 200 Fluent Methods (Math& return) ----

    // ---- 1-50   Arithmetic, roots, logs, trig, rounding, percentages ----
    Math& add(double v);
    Math& subtract(double v);
    Math& multiply(double v);
    Math& divide(double v);
    Math& power(double exp);
    Math& sqrt();
    Math& cbrt();
    Math& abs();
    Math& fabs();
    Math& floor();
    Math& ceil();
    Math& round();
    Math& trunc();
    Math& exp();
    Math& log();
    Math& log10();
    Math& log2();
    Math& log(double base);
    Math& sin();
    Math& cos();
    Math& tan();
    Math& asin();
    Math& acos();
    Math& atan();
    Math& atan2(double y);
    Math& sinh();
    Math& cosh();
    Math& tanh();
    Math& asinh();
    Math& acosh();
    Math& atanh();
    Math& hypot(double y);
    Math& fmod(double y);
    Math& remainder(double y);
    Math& fmax(double v);
    Math& fmin(double v);
    Math& square();
    Math& cube();
    Math& reciprocal();
    Math& negate();
    Math& positive();
    Math& mod(double v);
    Math& addInt(int v);
    Math& subtractInt(int v);
    Math& multiplyInt(int v);
    Math& divideInt(int v);
    Math& percent(double p);
    Math& percentageOf(double total);
    Math& percentChange(double oldV);
    Math& increase(double p);

    // ---- 51-100  Clamping, interpolation, angle/unit conversion, gamma & error fns ----
    Math& decrease(double p);
    Math& clamp(double min, double max);
    Math& min(double v);
    Math& max(double v);
    Math& lerp(double target, double t);
    Math& inverseLerp(double a, double b);
    Math& map(double inMin, double inMax, double outMin, double outMax);
    Math& remap(double inMin, double inMax, double outMin, double outMax);
    Math& smoothstep(double edge0, double edge1);
    Math& normalize(double min, double max);
    Math& sign();
    Math& signum();
    Math& isPositive();
    Math& isNegative();
    Math& isZero();
    Math& isEven();
    Math& isOdd();
    Math& isInteger();
    Math& toRadians();
    Math& toDegrees();
    Math& deg2rad();
    Math& rad2deg();
    Math& factorial();
    Math& gamma();
    Math& tgamma();
    Math& lgamma();
    Math& erf();
    Math& erfc();
    Math& exp2();
    Math& exp10();
    Math& expm1();
    Math& log1p();
    Math& logb();
    Math& cbrtRoot();
    Math& root(double n);
    Math& nthRoot(double n);
    Math& pow10(double exp);
    Math& pow2();
    Math& pow3();
    Math& powN(int n);
    Math& sqrtAbs();
    Math& ln();
    Math& logBase(double base);
    Math& antilog(double base);
    Math& gcd(double v);
    Math& lcm(double v);
    Math& average(double v);
    Math& sum(double v);
    Math& product(double v);
    Math& diff(double v);

    // ---- 101-150  Percent helpers, rounding to places, inverses, constants, C99 extras ----
    Math& addPercent(double p);
    Math& subPercent(double p);
    Math& mulPercent(double p);
    Math& divPercent(double p);
    Math& roundTo(int places);
    Math& ceilTo(int places);
    Math& floorTo(int places);
    Math& truncTo(int places);
    Math& snap(double step);
    Math& wrap(double min, double max);
    Math& angleWrap();
    Math& distanceTo(double v);
    Math& absDiff(double v);
    Math& squared();
    Math& cubed();
    Math& inv();
    Math& invSquare();
    Math& invCube();
    Math& expNeg();
    Math& logNeg();
    Math& sinDeg();
    Math& cosDeg();
    Math& tanDeg();
    Math& asinDeg();
    Math& acosDeg();
    Math& atanDeg();
    Math& sinhDeg();
    Math& coshDeg();
    Math& degrees();
    Math& radians();
    Math& pi();
    Math& e();
    Math& tau();
    Math& phi();
    Math& ln2();
    Math& log10e();
    Math& ln10();
    Math& hypot3(double y, double z);
    Math& hypotN(double y, double z, double w);
    Math& fdim(double v);
    Math& fma(double y, double z);
    Math& scalb(double n);
    Math& scalbn(int n);
    Math& nextafter(double v);
    Math& copysign(double v);
    Math& isnanCheck();
    Math& isinfCheck();
    Math& isfiniteCheck();
    Math& finite();
    Math& ceilDiv(double v);

    // ---- 151-200  Division/mod helpers, statistics, distributions, primes, easing, misc ----
    Math& floorDiv(double v);
    Math& modPositive(double v);
    Math& euclideanMod(double v);
    Math& harmonic(double v);
    Math& geometric(double v);
    Math& quadratic(double a, double b);
    Math& cubic(double a, double b, double c);
    Math& sigmoid();
    Math& softplus();
    Math& softsign();
    Math& tanhInv();
    Math& logistic(double k);
    Math& gaussian(double mu, double sigma);
    Math& bellCurve(double mu, double sigma);
    Math& poisson(double lambda);
    Math& binomial(double n, double k);
    Math& permute(double n, double r);
    Math& combine(double n, double r);
    Math& fib();
    Math& fibonacci(int n);
    Math& primeCheck();
    Math& isPrime();
    Math& nextPrime();
    Math& prevPrime();
    Math& random(double min, double max);
    Math& rand();
    Math& srand(unsigned int seed);
    Math& noise();
    Math& perlin(double x);
    // (double t) wale overloads pure evaluators hain: stored value ignore
    // karke t se result nikalte hain (chain ke liye inhe use na karein).
    Math& smooth(double t);
    Math& smootherstep(double e0, double e1);
    Math& easeIn(double t);
    Math& easeOut(double t);
    Math& easeInOut(double t);
    Math& bounce(double t);
    Math& elastic(double t);
    Math& back(double t);

    // Parameterless forms: stored `value` par apply hote hain, isliye
    // Math(x).clamp01().easeIn() jaisi fluent chain ka matlab banta hai.
    Math& smooth();
    Math& easeIn();
    Math& easeOut();
    Math& easeInOut();
    Math& bounce();
    Math& elastic();
    Math& back();
    Math& clamp01();
    Math& saturate();
    Math& fract();
    Math& integerPart();
    Math& fractionalPart();
    Math& toInt();
    Math& toFloat();
    Math& toPercent();
    Math& toBasisPoints();
    Math& chainAdd(double v);
    Math& chainSub(double v);
    Math& chainMul(double v);
    Math& chainDiv(double v);

    // ---- End of 200 Methods ----
};

} // namespace nova
