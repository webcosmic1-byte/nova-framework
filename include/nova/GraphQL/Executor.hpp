#pragma once

#include <string>

#include <nova/GraphQL/Parser.hpp>
#include <nova/GraphQL/Types.hpp>

namespace nova {
namespace GraphQL {

// ============================================================
//  nova::GraphQL — executor
//
//  execute(schema, "{ hello }") ->
//      {"data": {"hello": "world"}}
//  galti hone par ->
//      {"data": {...}, "errors": [{"message": "...", "path": ["user", "name"]}]}
//
//  Schema ke against validate hota hai: unknown field, unknown argument,
//  missing required argument, galat value type — sab error deta hai.
// ============================================================

struct Request {
    std::string query;
    Json variables = Json::object();
    std::string operationName;
};

// query = GraphQL document text. variables = {"id": "42"} jaisa object.
// context = har resolver ke teesre argument me jata hai (request scope).
Json execute(const Schema& schema, const std::string& query,
             const Json& variables = Json::object(), const std::string& operationName = "",
             const Json& context = Json::object());

// Same, par ek Request struct se.
Json execute(const Schema& schema, const Request& request,
             const Json& context = Json::object());

} // namespace GraphQL
} // namespace nova
