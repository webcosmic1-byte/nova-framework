#pragma once

#include <nlohmann/json.hpp>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  Json::Impl — the hidden engine.
//  nlohmann::json lives here and nowhere in the public headers.
//  Internal header: only the Json module's .cpp files include it.
// ============================================================
struct Json::Impl {
    nlohmann::json j;

    Impl() = default;
    explicit Impl(nlohmann::json v) : j(std::move(v)) {}
};

} // namespace nova
