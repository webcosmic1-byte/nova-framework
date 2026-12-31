#pragma once

// ============================================================
//  nova::Ai::AiError — AI/ML layer ki har galti
//
//  Ye class ab Types.hpp me define hoti hai (client layer ke saath:
//  message + HTTP status + retryable). Ye header sirf purane includes
//  ke liye alias hai — dono ek hi class hain, dobara define nahi hoti
//  (warna Types.hpp aur AiError.hpp ek saath include karne par
//  redefinition error aata).
// ============================================================

#include <nova/Ai/Types.hpp>
