#pragma once

#include <memory>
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
    struct Impl;
    std::shared_ptr<Impl> impl;     // the schema kept once, read without copying

public:
    JsonSchema();                                   // empty schema: everything passes
    explicit JsonSchema(const Json& schema);

    bool validate(const Json& value) const;
    std::vector<std::string> errors(const Json& value) const;
    std::string firstError(const Json& value) const;

    const Json& get() const;

    // one-shot helper
    static bool check(const Json& value, const Json& schema);
};

} // namespace nova
