#pragma once

#include <string>
#include <vector>

#include <nova/Http/Router.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Api {

// ============================================================
//  nova::Api::openApi — router ke routes se OpenAPI 3.0 JSON
//
//  Usage:
//      nova::Json doc = nova::Api::openApi(router, "Nova API", "1.0.0");
//      router.get("/openapi.json", [&](const nova::Http::Request&, nova::Http::Response& res) {
//          res = nova::Api::openApiResponse(router, "Nova API", "1.0.0");
//      });
//
//  Kya nikalta hai:
//      - paths: har route ka pattern ({id} waisa hi, {id?} -> {id}, {path*} -> {path})
//      - methods: GET/POST/... ; "*" route har method par
//      - path params: pattern ke {..} se
//      - tags: path ka pehla segment
//      - responses: 200 (aur POST/PUT/PATCH par 422)
// ============================================================
Json openApi(const Router& router, const std::string& title, const std::string& version,
             const std::string& description = "");

std::string openApiJson(const Router& router, const std::string& title, const std::string& version,
                        int indent = 2, const std::string& description = "");

Http::Response openApiResponse(const Router& router, const std::string& title,
                               const std::string& version, const std::string& description = "");

} // namespace Api
} // namespace nova
