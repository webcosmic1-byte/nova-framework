#include <nova/GraphQL/Http.hpp>

#include <string>

namespace nova {
namespace GraphQL {

namespace {

Http::Response badBody(const std::string& message)
{
    Json err = Json::object();
    err["message"] = message;
    Json arr = Json::array();
    arr.pushBack(err);
    Json body = Json::object();
    body["errors"] = arr;
    return Http::Response::json(body, 400);
}

} // namespace

bool handle(const Schema& schema, const Http::Request& req, Http::Response& res,
            const Json& context)
{
    std::string raw = req.body();
    if (raw.empty() && req.hasQuery("query")) {
        // GET /graphql?query=...&variables=... bhi chalta hai
        Json body = Json::object();
        body["query"] = req.queryParam("query");
        const std::string varsText = req.queryParam("variables");
        if (!varsText.empty()) {
            Json parsedVars;
            if (Json::tryParse(varsText, parsedVars) && parsedVars.isObject()) body["variables"] = parsedVars;
        }
        const std::string opName = req.queryParam("operationName");
        if (!opName.empty()) body["operationName"] = opName;
        raw = body.dump();
    }
    if (raw.empty()) {
        res = badBody("Request body is empty; expected {\"query\": \"...\"}.");
        return false;
    }

    Json body;
    if (!Json::tryParse(raw, body)) {
        res = badBody("Request body is not valid JSON.");
        return false;
    }
    if (!body.isObject()) {
        res = badBody("Request body must be a JSON object.");
        return false;
    }
    if (!body.contains("query") || !body["query"].isString()) {
        res = badBody("Request body must have a string \"query\" field.");
        return false;
    }

    Request gql;
    gql.query = body["query"].asString();
    if (body.contains("variables") && body["variables"].isObject()) gql.variables = body["variables"];
    if (body.contains("operationName") && body["operationName"].isString()) {
        gql.operationName = body["operationName"].asString();
    }

    res = Http::Response::json(execute(schema, gql, context), 200);
    return true;
}

} // namespace GraphQL
} // namespace nova
