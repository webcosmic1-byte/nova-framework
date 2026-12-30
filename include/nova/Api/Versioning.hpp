#pragma once

#include <functional>
#include <initializer_list>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>

namespace nova {
namespace Api {

// ============================================================
//  nova::Api — versioning (v1 / v2)
//
//  Usage:
//      nova::Api::versioned(router, "v1", [](nova::Router& r) {
//          r.get("/users", listUsersV1);            // -> GET /v1/users
//      });
//      nova::Api::versioned(router, {"v1", "v2"}, [](nova::Router& r) {
//          r.get("/health", health);               // -> GET /v1/health, GET /v2/health
//      });
//
//      // request ka version:
//      //   X-API-Version: 2                       -> "v2"
//      //   Accept: application/vnd.api+json;version=2  -> "v2"
//      //   kuch nahi                              -> default ("v1")
//      std::string v = nova::Api::versionFromRequest(req);
//
//      router.use("version", nova::Api::apiVersion({"v1", "v2"}));   // 406 agar unsupported
//
//      // prefix ke bina aaya request bhi chal jaye (/users + X-API-Version: 2 -> /v2/users)
//      nova::Api::dispatchVersioned(router, req, res);
// ============================================================

// "2" / "V2" / "v2" -> "v2" ; khali / galat -> "" (default version)
std::string normalizeVersion(const std::string& raw);

// request se version nikaalo (header -> Accept -> default)
std::string versionFromRequest(const Http::Request& request,
                               const std::string& defaultVersion = "v1");

// "/v1" prefix ke group me routes
Router& versioned(Router& router, const std::string& version,
                  const std::function<void(Router&)>& callback);
Router& versioned(Router& router, const std::vector<std::string>& versions,
                  const std::function<void(Router&)>& callback);
// versioned(router, {"v1", "v2"}, ...)
Router& versioned(Router& router, std::initializer_list<std::string> versions,
                  const std::function<void(Router&)>& callback);

// version check middleware: supported list me nahi to 406 JSON, warna X-API-Version header
RouteMiddleware apiVersion(const std::vector<std::string>& supported,
                           const std::string& defaultVersion = "v1");

// path me /vN nahi hai to request ke version se prefix laga kar dispatch karo
bool dispatchVersioned(const Router& router, Http::Request& request, Http::Response& response);

} // namespace Api
} // namespace nova
