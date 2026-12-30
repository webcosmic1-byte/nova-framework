#pragma once

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>

#include <nova/GraphQL/Executor.hpp>

namespace nova {
namespace GraphQL {

// ============================================================
//  nova::GraphQL::handle — HTTP helper
//
//  Request body (JSON):
//      {"query": "{ user(id: 1) { name } }", "variables": {"id": 1},
//       "operationName": "GetUser"}
//
//  Response: 200 + result JSON (errors bhi 200 me, GraphQL convention),
//  body galat ho (JSON nahi, ya "query" nahi) to 400 + errors JSON.
//
//  Usage (Router):
//      router.post("/graphql", [&schema](const Http::Request& req, Http::Response& res) {
//          nova::GraphQL::handle(schema, req, res);
//      });
// ============================================================

// true = body theek tha (res me GraphQL result), false = 400 (res me error JSON)
bool handle(const Schema& schema, const Http::Request& req, Http::Response& res,
            const Json& context = Json::object());

} // namespace GraphQL
} // namespace nova
