// ============================================================
//  nova::Api::openApi — router routes se OpenAPI 3.0 JSON (implementation)
// ============================================================

#include <nova/Api/OpenApi.hpp>

#include <algorithm>
#include <cctype>
#include <set>

namespace nova {
namespace Api {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::vector<std::string> splitPath(const std::string& pattern)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= pattern.size()) {
        const std::size_t pos = pattern.find('/', start);
        const std::string part = (pos == std::string::npos) ? pattern.substr(start)
                                                            : pattern.substr(start, pos - start);
        if (!part.empty()) out.push_back(part);
        if (pos == std::string::npos) break;
        start = pos + 1;
    }
    return out;
}

bool isParamSegment(const std::string& segment)
{
    return segment.size() > 2 && segment.front() == '{' && segment.back() == '}';
}

// "/user/{id}" -> "/user/{id}", "/files/{path*}" -> "/files/{path}",
// "/static/*" -> "/static/{wildcard}"
std::string openApiPath(const std::string& pattern, std::vector<std::string>& params)
{
    const std::vector<std::string> segments = splitPath(pattern);
    if (segments.empty()) return "/";

    std::string out;
    for (const std::string& segment : segments) {
        if (isParamSegment(segment)) {
            std::string name = segment.substr(1, segment.size() - 2);
            while (!name.empty() && (name.back() == '?' || name.back() == '*')) name.pop_back();
            if (name.empty()) name = "param";
            params.push_back(name);
            out += "/{" + name + "}";
        } else if (segment.find('*') != std::string::npos) {
            std::string name = segment;
            std::replace(name.begin(), name.end(), '*', ' ');
            // "*" wale segment ko path param bana do
            if (name.find_first_not_of(" .") == std::string::npos) name = "wildcard";
            else name = "wildcard";
            params.push_back(name);
            out += "/{" + name + "}";
        } else {
            out += "/" + segment;
        }
    }
    return out.empty() ? "/" : out;
}

std::string tagFor(const std::string& pattern)
{
    const std::vector<std::string> segments = splitPath(pattern);
    for (const std::string& segment : segments) {
        if (!isParamSegment(segment) && segment.find('*') == std::string::npos) return segment;
    }
    return "default";
}

std::string operationIdFor(const Route& route, const std::string& method, const std::string& path,
                           std::set<std::string>& used)
{
    std::string base = route.name;
    if (base.empty()) {
        base = method + "_" + path;
        for (char& c : base) {
            if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
        }
        while (base.find("__") != std::string::npos) base.replace(base.find("__"), 2, "_");
    }
    std::string id = base;
    int counter = 2;
    while (used.count(id) != 0) id = base + "_" + std::to_string(counter++);
    used.insert(id);
    return id;
}

Json successSchema()
{
    Json schema = Json::object();
    schema["$ref"] = "#/components/schemas/SuccessResponse";
    return schema;
}

Json errorSchema(const std::string& name)
{
    Json schema = Json::object();
    schema["$ref"] = "#/components/schemas/" + name;
    return schema;
}

Json responseEntry(const std::string& description, const Json& schema)
{
    Json content = Json::object();
    Json media = Json::object();
    media["schema"] = schema;
    content["application/json"] = media;

    Json entry = Json::object();
    entry["description"] = description;
    entry["content"] = content;
    return entry;
}

std::vector<std::string> methodsFor(const std::string& method)
{
    const std::string m = lowerCopy(method);
    if (m == "*" || m.empty()) {
        return {"get", "post", "put", "patch", "delete"};
    }
    return {m};
}

} // namespace

Json openApi(const Router& router, const std::string& title, const std::string& version,
             const std::string& description)
{
    Json doc = Json::object();
    doc["openapi"] = "3.0.3";

    Json info = Json::object();
    info["title"] = title;
    info["version"] = version;
    if (!description.empty()) info["description"] = description;
    doc["info"] = info;

    Json servers = Json::array();
    Json server = Json::object();
    server["url"] = "/";
    servers.pushBack(server);
    doc["servers"] = servers;

    Json paths = Json::object();
    std::set<std::string> usedIds;
    std::vector<std::string> tagNames;

    for (const Route& route : router.routes()) {
        std::vector<std::string> params;
        const std::string path = openApiPath(route.pattern, params);
        const std::string tag = tagFor(route.pattern);
        if (std::find(tagNames.begin(), tagNames.end(), tag) == tagNames.end()) {
            tagNames.push_back(tag);
        }

        if (!paths.contains(path)) paths[path] = Json::object();

        for (const std::string& method : methodsFor(route.method)) {
            Json operation = Json::object();

            Json tags = Json::array();
            tags.pushBack(tag);
            operation["tags"] = tags;
            operation["summary"] = route.name.empty() ? (method + " " + path) : route.name;
            operation["operationId"] = operationIdFor(route, method, path, usedIds);

            if (!params.empty()) {
                Json parameters = Json::array();
                for (const std::string& name : params) {
                    Json schema = Json::object();
                    schema["type"] = "string";
                    Json param = Json::object();
                    param["name"] = name;
                    param["in"] = "path";
                    param["required"] = true;
                    param["schema"] = schema;
                    parameters.pushBack(param);
                }
                operation["parameters"] = parameters;
            }

            Json responses = Json::object();
            responses["200"] = responseEntry("OK", successSchema());
            if (method == "post" || method == "put" || method == "patch") {
                responses["422"] = responseEntry("Validation failed", errorSchema("ValidationErrorResponse"));
            }
            if (!route.middleware.empty()) {
                for (const std::string& mw : route.middleware) {
                    if (mw == "auth" || mw == "apiKey" || mw == "key") {
                        responses["401"] = responseEntry("Unauthorized", errorSchema("ErrorResponse"));
                        break;
                    }
                }
            }
            operation["responses"] = responses;

            if (!route.middleware.empty()) {
                Json mw = Json::array();
                for (const std::string& name : route.middleware) mw.pushBack(name);
                operation["x-nova-middleware"] = mw;
            }

            paths[path][method] = operation;
        }
    }

    doc["paths"] = paths;

    Json tags = Json::array();
    for (const std::string& name : tagNames) {
        Json tag = Json::object();
        tag["name"] = name;
        tags.pushBack(tag);
    }
    doc["tags"] = tags;

    // ---- components ----
    Json components = Json::object();
    Json schemas = Json::object();

    Json success = Json::object();
    success["type"] = "object";
    Json successProps = Json::object();
    successProps["success"] = Json::object();
    successProps["success"]["type"] = "boolean";
    successProps["message"] = Json::object();
    successProps["message"]["type"] = "string";
    successProps["code"] = Json::object();
    successProps["code"]["type"] = "string";
    successProps["data"] = Json::object();
    successProps["data"]["type"] = "object";
    success["properties"] = successProps;
    schemas["SuccessResponse"] = success;

    Json failure = Json::object();
    failure["type"] = "object";
    Json failureProps = Json::object();
    failureProps["success"] = Json::object();
    failureProps["success"]["type"] = "boolean";
    failureProps["message"] = Json::object();
    failureProps["message"]["type"] = "string";
    failureProps["code"] = Json::object();
    failureProps["code"]["type"] = "string";
    failureProps["errors"] = Json::object();
    failureProps["errors"]["type"] = "object";
    failure["properties"] = failureProps;
    schemas["ErrorResponse"] = failure;

    Json validation = Json::object();
    validation["type"] = "object";
    Json validationProps = Json::object();
    validationProps["success"] = Json::object();
    validationProps["success"]["type"] = "boolean";
    validationProps["message"] = Json::object();
    validationProps["message"]["type"] = "string";
    validationProps["code"] = Json::object();
    validationProps["code"]["type"] = "string";
    Json errorsProp = Json::object();
    errorsProp["type"] = "object";
    errorsProp["additionalProperties"] = Json::object();
    errorsProp["additionalProperties"]["type"] = "array";
    errorsProp["additionalProperties"]["items"] = Json::object();
    errorsProp["additionalProperties"]["items"]["type"] = "string";
    validationProps["errors"] = errorsProp;
    validation["properties"] = validationProps;
    schemas["ValidationErrorResponse"] = validation;

    components["schemas"] = schemas;
    doc["components"] = components;

    return doc;
}

std::string openApiJson(const Router& router, const std::string& title, const std::string& version,
                        int indent, const std::string& description)
{
    return openApi(router, title, version, description).dump(indent);
}

Http::Response openApiResponse(const Router& router, const std::string& title,
                               const std::string& version, const std::string& description)
{
    return Http::Response::json(openApi(router, title, version, description), Http::Status::OK);
}

} // namespace Api
} // namespace nova
