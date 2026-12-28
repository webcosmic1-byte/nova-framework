#pragma once

#include <cmath>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Easing — tween / animation ke easing functions
//
//  Har function t (0..1) leta hai aur 0..1 ke aas-paas value deta hai.
//  back / elastic thoda bahar ja sakte hain (0 se kam ya 1 se zyada).
//
//  Usage:
//      nova::Easing::cubicInOut(0.5f);          // 0.5
//      nova::Easing::bounceOut(0.25f);
//      auto fn = nova::Easing::byName("sineOut");   // nullptr = nahi mila
//      for (const auto& name : nova::Easing::names()) { ... }
// ============================================================
namespace Easing {

using Function = float (*)(float);

inline float linear(float t) { return t; }

inline float quadIn(float t) { return t * t; }
inline float quadOut(float t) { return 1.0f - (1.0f - t) * (1.0f - t); }
inline float quadInOut(float t)
{
    return t < 0.5f ? 2.0f * t * t : 1.0f - 2.0f * (1.0f - t) * (1.0f - t);
}

inline float cubicIn(float t) { return t * t * t; }
inline float cubicOut(float t)
{
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}
inline float cubicInOut(float t)
{
    if (t < 0.5f) { return 4.0f * t * t * t; }
    const float u = 1.0f - t;
    return 1.0f - 4.0f * u * u * u;
}

inline float sineIn(float t) { return 1.0f - std::cos(t * 1.5707963f); }
inline float sineOut(float t) { return std::sin(t * 1.5707963f); }
inline float sineInOut(float t) { return -(std::cos(3.14159265f * t) - 1.0f) * 0.5f; }

inline float expoIn(float t) { return t <= 0.0f ? 0.0f : std::pow(2.0f, 10.0f * t - 10.0f); }
inline float expoOut(float t) { return t >= 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -10.0f * t); }
inline float expoInOut(float t)
{
    if (t <= 0.0f) { return 0.0f; }
    if (t >= 1.0f) { return 1.0f; }
    if (t < 0.5f) { return 0.5f * std::pow(2.0f, 20.0f * t - 10.0f); }
    return 1.0f - 0.5f * std::pow(2.0f, -20.0f * t + 10.0f);
}

inline float backIn(float t)
{
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    return c3 * t * t * t - c1 * t * t;
}
inline float backOut(float t)
{
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    const float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}
inline float backInOut(float t)
{
    const float c1 = 1.70158f;
    const float c2 = c1 * 1.525f;
    if (t < 0.5f) {
        const float u = 2.0f * t;
        return 0.5f * (u * u * ((c2 + 1.0f) * u - c2));
    }
    const float u = 2.0f * t - 2.0f;
    return 0.5f * (u * u * ((c2 + 1.0f) * u + c2) + 2.0f);
}

inline float elasticOut(float t)
{
    if (t <= 0.0f) { return 0.0f; }
    if (t >= 1.0f) { return 1.0f; }
    const float c4 = 6.2831853f / 3.0f;
    return std::pow(2.0f, -10.0f * t) * std::sin((t * 10.0f - 0.75f) * c4) + 1.0f;
}
inline float elasticIn(float t)
{
    if (t <= 0.0f) { return 0.0f; }
    if (t >= 1.0f) { return 1.0f; }
    const float c4 = 6.2831853f / 3.0f;
    return -std::pow(2.0f, 10.0f * t - 10.0f) * std::sin((t * 10.0f - 10.75f) * c4);
}

inline float bounceOut(float t)
{
    const float n1 = 7.5625f;
    const float d1 = 2.75f;
    if (t < 1.0f / d1) { return n1 * t * t; }
    if (t < 2.0f / d1) {
        const float u = t - 1.5f / d1;
        return n1 * u * u + 0.75f;
    }
    if (t < 2.5f / d1) {
        const float u = t - 2.25f / d1;
        return n1 * u * u + 0.9375f;
    }
    const float u = t - 2.625f / d1;
    return n1 * u * u + 0.984375f;
}
inline float bounceIn(float t) { return 1.0f - bounceOut(1.0f - t); }
inline float bounceInOut(float t)
{
    if (t < 0.5f) { return 0.5f * bounceIn(t * 2.0f); }
    return 0.5f * bounceOut(t * 2.0f - 1.0f) + 0.5f;
}

inline float smoothstep(float t) { return t * t * (3.0f - 2.0f * t); }
inline float smootherstep(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

// naam se function ("linear", "quadIn", "cubicInOut", "bounceOut", ...)
Function byName(const std::string& name);       // nullptr = nahi mila
std::vector<std::string> names();

} // namespace Easing

} // namespace nova
