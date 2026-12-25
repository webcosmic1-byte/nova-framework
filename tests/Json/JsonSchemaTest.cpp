// ============================================================
//  nova::JsonSchema self-check
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonSchema.hpp>

#include <cstdio>
#include <string>

using nova::Json;
using nova::JsonSchema;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-28s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-28s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-28s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-28s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-28s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-28s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

} // namespace

int main()
{
    std::printf("nova::JsonSchema self-check\n");
    std::printf("===========================\n\n");

    // ---- empty schema accepts everything ----
    checkBool("empty schema/null", JsonSchema().validate(Json()), true);
    checkBool("empty schema/number", JsonSchema().validate(Json(1)), true);
    checkBool("empty schema/array", JsonSchema().validate(Json{1, 2}), true);

    // ---- type ----
    checkBool("type/string ok", JsonSchema::check(Json("abc"), Json{{"type", "string"}}), true);
    checkBool("type/string bad", JsonSchema::check(Json(5), Json{{"type", "string"}}), false);
    checkBool("type/number int", JsonSchema::check(Json(5), Json{{"type", "number"}}), true);
    checkBool("type/number float", JsonSchema::check(Json(1.5), Json{{"type", "number"}}), true);
    checkBool("type/integer ok", JsonSchema::check(Json(5), Json{{"type", "integer"}}), true);
    checkBool("type/integer float", JsonSchema::check(Json(1.5), Json{{"type", "integer"}}), false);
    checkBool("type/integer 1.0", JsonSchema::check(Json(1.0), Json{{"type", "integer"}}), true);
    checkBool("type/boolean", JsonSchema::check(Json(true), Json{{"type", "boolean"}}), true);
    checkBool("type/null", JsonSchema::check(Json(), Json{{"type", "null"}}), true);
    checkBool("type/array", JsonSchema::check(Json{1}, Json{{"type", "array"}}), true);
    checkBool("type/object", JsonSchema::check(Json::object(), Json{{"type", "object"}}), true);
    checkBool("type/list ok", JsonSchema::check(Json(5), Json{{"type", Json::array({"string", "number"})}}), true);
    checkBool("type/list bad", JsonSchema::check(Json(true), Json{{"type", Json::array({"string", "number"})}}), false);

    // ---- enum ----
    checkBool("enum ok", JsonSchema::check(Json("red"), Json{{"enum", Json{"red", "green"}}}), true);
    checkBool("enum bad", JsonSchema::check(Json("blue"), Json{{"enum", Json{"red", "green"}}}), false);

    // ---- numbers ----
    checkBool("minimum ok", JsonSchema::check(Json(5), Json{{"minimum", 3}}), true);
    checkBool("minimum bad", JsonSchema::check(Json(2), Json{{"minimum", 3}}), false);
    checkBool("maximum bad", JsonSchema::check(Json(9), Json{{"maximum", 5}}), false);
    checkBool("exclusiveMinimum", JsonSchema::check(Json(3), Json{{"exclusiveMinimum", 3}}), false);
    checkBool("exclusiveMaximum", JsonSchema::check(Json(5), Json{{"exclusiveMaximum", 5}}), false);

    // ---- strings ----
    checkBool("minLength ok", JsonSchema::check(Json("abc"), Json{{"minLength", 3}}), true);
    checkBool("minLength bad", JsonSchema::check(Json("ab"), Json{{"minLength", 3}}), false);
    checkBool("maxLength bad", JsonSchema::check(Json("abcd"), Json{{"maxLength", 3}}), false);
    checkBool("pattern ok", JsonSchema::check(Json("abc123"), Json{{"pattern", "^[a-z]+[0-9]+$"}}), true);
    checkBool("pattern bad", JsonSchema::check(Json("123abc"), Json{{"pattern", "^[a-z]+[0-9]+$"}}), false);

    // ---- arrays ----
    checkBool("items ok", JsonSchema::check(Json{1, 2, 3}, Json{{"items", Json{{"type", "number"}}}}), true);
    checkBool("items bad", JsonSchema::check(Json{1, "x"}, Json{{"items", Json{{"type", "number"}}}}), false);
    checkBool("minItems bad", JsonSchema::check(Json{1}, Json{{"minItems", 2}}), false);
    checkBool("maxItems bad", JsonSchema::check(Json{1, 2, 3}, Json{{"maxItems", 2}}), false);
    checkBool("uniqueItems ok", JsonSchema::check(Json{1, 2}, Json{{"uniqueItems", true}}), true);
    checkBool("uniqueItems bad", JsonSchema::check(Json{1, 1}, Json{{"uniqueItems", true}}), false);
    checkBool("items/tuple ok", JsonSchema::check(Json{"a", 1},
             Json{{"items", Json::array({Json{{"type", "string"}}, Json{{"type", "number"}}})}}), true);
    checkBool("items/tuple bad", JsonSchema::check(Json{1, "a"},
             Json{{"items", Json::array({Json{{"type", "string"}}, Json{{"type", "number"}}})}}), false);

    // ---- objects ----
    {
        const Json schema = Json::parse(R"({
            "type": "object",
            "required": ["name"],
            "properties": {
                "name": {"type": "string"},
                "age":  {"type": "integer", "minimum": 0}
            }
        })");

        checkBool("object ok", JsonSchema::check(Json{{"name", "nova"}, {"age", 3}}, schema), true);
        checkBool("object missing required", JsonSchema::check(Json{{"age", 3}}, schema), false);
        checkBool("object wrong property type", JsonSchema::check(Json{{"name", 5}}, schema), false);
        checkBool("object nested minimum", JsonSchema::check(Json{{"name", "n"}, {"age", -1}}, schema), false);

        JsonSchema s(schema);
        checkInt("errors count (missing name)", static_cast<long long>(s.errors(Json{{"age", 3}}).size()), 1);
        checkStr("firstError", s.firstError(Json{{"age", 3}}), "/: missing required key \"name\"");
        checkStr("firstError empty on ok", s.firstError(Json{{"name", "nova"}}), "");
        checkBool("errors empty on ok", s.errors(Json{{"name", "nova"}}).empty(), true);
    }
    {
        const Json schema = Json::parse(R"({"type":"object","properties":{"a":{"type":"number"}},"additionalProperties":false})");
        checkBool("additionalProperties false bad", JsonSchema::check(Json{{"a", 1}, {"b", 2}}, schema), false);
        checkBool("additionalProperties false ok", JsonSchema::check(Json{{"a", 1}}, schema), true);
    }
    {
        const Json schema = Json::parse(R"({"type":"object","additionalProperties":{"type":"number"}})");
        checkBool("additionalProperties schema ok", JsonSchema::check(Json{{"x", 1}}, schema), true);
        checkBool("additionalProperties schema bad", JsonSchema::check(Json{{"x", "s"}}, schema), false);
    }
    checkBool("minProperties bad", JsonSchema::check(Json::object(), Json{{"minProperties", 1}}), false);
    checkBool("maxProperties bad", JsonSchema::check(Json{{"a", 1}, {"b", 2}}, Json{{"maxProperties", 1}}), false);

    // ---- boolean schema ----
    checkBool("schema true", JsonSchema::check(Json(1), Json(true)), true);
    checkBool("schema false", JsonSchema::check(Json(1), Json(false)), false);

    // ---- nested path in error text ----
    {
        const Json schema = Json::parse(R"({"type":"object","properties":{"user":{"type":"object","properties":{"age":{"type":"integer"}}}}})");
        const Json value = Json::parse(R"({"user":{"age":"old"}})");
        JsonSchema s(schema);
        checkBool("nested bad", s.validate(value), false);
        checkStr("nested error path", s.firstError(value).substr(0, 11), "/user/age: ");
    }

    // ---- regression: lengths count code points, error paths are escaped ----
    checkBool("minLength/utf8 1 char", JsonSchema::check(Json("\xC3\xA9"), Json{{"minLength", 1}}), true);
    checkBool("minLength/utf8 2 bytes is 1 char", JsonSchema::check(Json("\xC3\xA9"), Json{{"minLength", 2}}), false);
    checkBool("maxLength/utf8", JsonSchema::check(Json("\xC3\xA9"), Json{{"maxLength", 1}}), true);
    {
        const Json schema = Json::parse(R"({"type":"object","properties":{"a/b":{"type":"number"},"a~b":{"type":"number"}}})");
        const Json bad = Json{{"a/b", "x"}, {"a~b", "x"}};
        const auto errs = JsonSchema(schema).errors(bad);
        checkBool("escaped path a/b", !errs.empty() && errs[0].rfind("/a~1b: ", 0) == 0, true);
        checkBool("escaped path a~b", errs.size() > 1 && errs[1].rfind("/a~0b: ", 0) == 0, true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
