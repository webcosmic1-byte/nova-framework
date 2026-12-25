#pragma once

#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::JsonSchema — check a Json value against a JSON Schema
//
//  Supported keywords:
//    type (string or list), enum, required, properties,
//    additionalProperties (bool or schema), items (schema or list),
//    minimum, maximum, exclusiveMinimum, exclusiveMaximum,
//    minLength, maxLength, pattern, minItems, maxItems, uniqueItems,
//    minProperties, maxProperties
//
//  Usage:
//      Json schema = Json::parse(R"({"type":"object","required":["name"]})");
//      nova::JsonSchema(schema).validate(j);     // true / false
//      nova::JsonSchema(schema).errors(j);       // list of problems
// ============================================================
class JsonSchema {
private:
    Json schema_;

public:
    JsonSchema() : schema_(Json::object()) {}          // empty schema: everything passes
    explicit JsonSchema(const Json& schema) : schema_(schema) {}

    bool validate(const Json& value) const;
    std::vector<std::string> errors(const Json& value) const;
    std::string firstError(const Json& value) const;

    const Json& get() const { return schema_; }

    // one-shot helper
    static bool check(const Json& value, const Json& schema);
};

} // namespace nova
