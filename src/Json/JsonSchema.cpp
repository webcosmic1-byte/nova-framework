#include <nova/Json/JsonSchema.hpp>

#include <climits>
#include <cmath>
#include <regex>

#include <nlohmann/json.hpp>

#include "JsonImpl.hpp"

namespace nova {

// the schema is kept once as a nlohmann tree and read without copying
struct JsonSchema::Impl {
    Json schema;            // kept for get()
    nlohmann::json raw;     // same content, used by validate()
};

namespace {

using json = nlohmann::json;

bool typeMatches(const json& value, const std::string& type)
{
    if (type == "null") return value.is_null();
    if (type == "boolean") return value.is_boolean();
    if (type == "number") return value.is_number();
    if (type == "integer") {
        if (value.is_number_integer()) return true;
        if (value.is_number_float()) {
            const double d = value.get<double>();
            return std::floor(d) == d;
        }
        return false;
    }
    if (type == "string") return value.is_string();
    if (type == "array") return value.is_array();
    if (type == "object") return value.is_object();
    return true;   // unknown type name: ignore it
}

std::string childPath(const std::string& path, const std::string& token)
{
    std::string esc;
    esc.reserve(token.size());
    for (char c : token) {
        if (c == '~') esc += "~0";
        else if (c == '/') esc += "~1";
        else esc += c;
    }
    return path + "/" + esc;
}

// number of UTF-8 code points (JSON Schema counts characters, not bytes)
std::size_t utf8Length(const std::string& s)
{
    std::size_t n = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0) != 0x80) ++n;      // skip continuation bytes
    }
    return n;
}

// Schema ke length/items/properties limit ko long long me safely padho.
// Pehle get<long long>() tha: bada unsigned (> LLONG_MAX) -1 ban jata tha
// aur out-of-range float pe UB hota tha.
long long schemaLimit(const json& m)
{
    if (m.is_number_unsigned()) {
        const unsigned long long u = m.get<unsigned long long>();
        return u > static_cast<unsigned long long>(LLONG_MAX) ? LLONG_MAX : static_cast<long long>(u);
    }
    if (m.is_number_integer()) return m.get<long long>();
    if (m.is_number_float()) {
        const double d = m.get<double>();
        if (d >= 9.2233720368547758e18) return LLONG_MAX;
        if (d <= -9.2233720368547758e18) return LLONG_MIN;
        return static_cast<long long>(d);
    }
    return 0;
}

// Bahut gehri schema/value se stack overflow se bachao
constexpr int kMaxSchemaDepth = 512;

// key schema ke patternProperties me se kisi ek regex se match karti hai?
bool keyMatchesPatterns(const json& schema, const std::string& key)
{
    if (!schema.contains("patternProperties")) return false;
    const json& patterns = schema["patternProperties"];
    if (!patterns.is_object()) return false;
    for (auto it = patterns.begin(); it != patterns.end(); ++it) {
        try {
            if (std::regex_search(key, std::regex(it.key()))) return true;
        } catch (const std::regex_error&) {
            // schema me galat regex: ignore (pattern validation me bhi wahi hota hai)
        }
    }
    return false;
}

void validateNode(const json& value, const json& schema, const std::string& path,
                  std::vector<std::string>& errs, int depth = 0)
{
    if (depth > kMaxSchemaDepth) {
        errs.push_back((path.empty() ? "/" : path) + ": schema/value bahut gehra (depth limit "
                       + std::to_string(kMaxSchemaDepth) + ")");
        return;
    }
    if (schema.is_boolean()) {
        if (!schema.get<bool>())
            errs.push_back((path.empty() ? "/" : path) + ": schema is false, nothing is allowed");
        return;
    }
    if (!schema.is_object()) return;    // not a schema object: ignore

    const std::string where = path.empty() ? "/" : path;   // "/" for the root value

    // ---- type ----
    if (schema.contains("type")) {
        const json& t = schema["type"];
        bool ok = false;
        if (t.is_string()) {
            ok = typeMatches(value, t.get<std::string>());
        } else if (t.is_array()) {
            for (const auto& v : t) {
                if (v.is_string() && typeMatches(value, v.get<std::string>())) {
                    ok = true;
                    break;
                }
            }
        } else {
            ok = true;
        }
        if (!ok) errs.push_back(where + ": wrong type, expected " + t.dump());
    }

    // ---- enum ----
    if (schema.contains("enum")) {
        const json& e = schema["enum"];
        if (e.is_array()) {
            bool found = false;
            for (const auto& v : e) {
                if (v == value) {
                    found = true;
                    break;
                }
            }
            if (!found) errs.push_back(where + ": value is not one of " + e.dump());
        }
    }

    // ---- numbers ----
    if (value.is_number()) {
        // double me convert karke compare karne se 2^53 se bade integers
        // round ho jate the (9007199254740992 < 9007199254740993 galat)
        // -> nlohmann ka exact number comparison use karo.
        if (schema.contains("minimum")) {
            const json& m = schema["minimum"];
            if (m.is_number() && value < m) errs.push_back(where + ": less than minimum " + m.dump());
        }
        if (schema.contains("maximum")) {
            const json& m = schema["maximum"];
            if (m.is_number() && value > m) errs.push_back(where + ": greater than maximum " + m.dump());
        }
        if (schema.contains("exclusiveMinimum")) {
            const json& m = schema["exclusiveMinimum"];
            if (m.is_number()) {
                if (!(value > m)) errs.push_back(where + ": must be greater than " + m.dump());
            } else if (m.is_boolean() && m.get<bool>() && schema.contains("minimum")) {
                // draft-04: "minimum": 5, "exclusiveMinimum": true
                const json& mn = schema["minimum"];
                if (mn.is_number() && !(value > mn)) {
                    errs.push_back(where + ": must be greater than " + mn.dump());
                }
            }
        }
        if (schema.contains("exclusiveMaximum")) {
            const json& m = schema["exclusiveMaximum"];
            if (m.is_number()) {
                if (!(value < m)) errs.push_back(where + ": must be less than " + m.dump());
            } else if (m.is_boolean() && m.get<bool>() && schema.contains("maximum")) {
                // draft-04: "maximum": 5, "exclusiveMaximum": true
                const json& mx = schema["maximum"];
                if (mx.is_number() && !(value < mx)) {
                    errs.push_back(where + ": must be less than " + mx.dump());
                }
            }
        }
    }

    // ---- strings ----
    if (value.is_string()) {
        const std::string s = value.get<std::string>();
        if (schema.contains("minLength")) {
            const json& m = schema["minLength"];
            if (m.is_number() && static_cast<long long>(utf8Length(s)) < schemaLimit(m))
                errs.push_back(where + ": shorter than minLength " + m.dump());
        }
        if (schema.contains("maxLength")) {
            const json& m = schema["maxLength"];
            if (m.is_number() && static_cast<long long>(utf8Length(s)) > schemaLimit(m))
                errs.push_back(where + ": longer than maxLength " + m.dump());
        }
        if (schema.contains("pattern")) {
            const json& p = schema["pattern"];
            if (p.is_string()) {
                try {
                    if (!std::regex_search(s, std::regex(p.get<std::string>())))
                        errs.push_back(where + ": does not match pattern " + p.get<std::string>());
                } catch (const std::regex_error&) {
                    // bad pattern in the schema: ignore it
                }
            }
        }
    }

    // ---- arrays ----
    if (value.is_array()) {
        const std::size_t n = value.size();

        if (schema.contains("minItems")) {
            const json& m = schema["minItems"];
            if (m.is_number() && static_cast<long long>(n) < schemaLimit(m))
                errs.push_back(where + ": fewer items than minItems " + m.dump());
        }
        if (schema.contains("maxItems")) {
            const json& m = schema["maxItems"];
            if (m.is_number() && static_cast<long long>(n) > schemaLimit(m))
                errs.push_back(where + ": more items than maxItems " + m.dump());
        }
        if (schema.contains("uniqueItems")) {
            const json& u = schema["uniqueItems"];
            if (u.is_boolean() && u.get<bool>()) {
                bool dup = false;
                for (std::size_t i = 0; i < n && !dup; ++i) {
                    for (std::size_t k = i + 1; k < n; ++k) {
                        if (value[i] == value[k]) {
                            dup = true;
                            break;
                        }
                    }
                }
                if (dup) errs.push_back(where + ": items are not unique");
            }
        }
        if (schema.contains("items")) {
            const json& it = schema["items"];
            if (it.is_array()) {
                const std::size_t tupleSize = it.size();
                for (std::size_t i = 0; i < n && i < tupleSize; ++i)
                    validateNode(value[i], it[i], childPath(path, std::to_string(i)), errs, depth + 1);
                // tuple ke baad wale items: pehle kuch bhi check nahi hota tha,
                // isliye "additionalItems": false ka koi asar nahi tha
                if (n > tupleSize && schema.contains("additionalItems")) {
                    const json& ai = schema["additionalItems"];
                    if (ai.is_boolean()) {
                        if (!ai.get<bool>())
                            errs.push_back(where + ": additional items are not allowed");
                    } else if (ai.is_object()) {
                        for (std::size_t i = tupleSize; i < n; ++i)
                            validateNode(value[i], ai, childPath(path, std::to_string(i)), errs, depth + 1);
                    }
                }
            } else {
                for (std::size_t i = 0; i < n; ++i)
                    validateNode(value[i], it, childPath(path, std::to_string(i)), errs, depth + 1);
            }
        }
    }

    // ---- objects ----
    if (value.is_object()) {
        const std::size_t n = value.size();

        if (schema.contains("minProperties")) {
            const json& m = schema["minProperties"];
            if (m.is_number() && static_cast<long long>(n) < schemaLimit(m))
                errs.push_back(where + ": fewer keys than minProperties " + m.dump());
        }
        if (schema.contains("maxProperties")) {
            const json& m = schema["maxProperties"];
            if (m.is_number() && static_cast<long long>(n) > schemaLimit(m))
                errs.push_back(where + ": more keys than maxProperties " + m.dump());
        }
        if (schema.contains("required")) {
            const json& req = schema["required"];
            if (req.is_array()) {
                for (const auto& r : req) {
                    if (r.is_string() && !value.contains(r.get<std::string>()))
                        errs.push_back(where + ": missing required key \"" + r.get<std::string>() + "\"");
                }
            }
        }
        if (schema.contains("properties")) {
            const json& props = schema["properties"];
            if (props.is_object()) {
                for (auto it = value.begin(); it != value.end(); ++it) {
                    if (props.contains(it.key()))
                        validateNode(it.value(), props[it.key()], childPath(path, it.key()), errs, depth + 1);
                }
            }
        }
        // patternProperties: jo key pattern se match karti hai use us subschema se check karo
        if (schema.contains("patternProperties") && schema["patternProperties"].is_object()) {
            const json& patterns = schema["patternProperties"];
            for (auto it = value.begin(); it != value.end(); ++it) {
                for (auto p = patterns.begin(); p != patterns.end(); ++p) {
                    bool match = false;
                    try {
                        match = std::regex_search(it.key(), std::regex(p.key()));
                    } catch (const std::regex_error&) {
                        match = false;
                    }
                    if (match)
                        validateNode(it.value(), p.value(), childPath(path, it.key()), errs, depth + 1);
                }
            }
        }
        if (schema.contains("additionalProperties")) {
            const json& ap = schema["additionalProperties"];
            const bool hasProps = schema.contains("properties") && schema["properties"].is_object();

            for (auto it = value.begin(); it != value.end(); ++it) {
                if (hasProps && schema["properties"].contains(it.key())) continue;
                // patternProperties se match hone wali key "additional" nahi hai
                if (keyMatchesPatterns(schema, it.key())) continue;

                if (ap.is_boolean()) {
                    if (!ap.get<bool>())
                        errs.push_back(where + ": additional property \"" + it.key() + "\" is not allowed");
                } else {
                    validateNode(it.value(), ap, childPath(path, it.key()), errs, depth + 1);
                }
            }
        }
    }
}

} // namespace

JsonSchema::JsonSchema() : impl(std::make_shared<Impl>())
{
    impl->schema = Json::object();
    impl->raw = json::object();
}

JsonSchema::JsonSchema(const Json& schema) : impl(std::make_shared<Impl>())
{
    impl->schema = schema;
    impl->raw = schema.impl->j;      // JsonSchema is a friend of Json: one copy, then no more
}

bool JsonSchema::validate(const Json& value) const
{
    std::vector<std::string> errs;
    validateNode(value.impl->j, impl->raw, "", errs);
    return errs.empty();
}

std::vector<std::string> JsonSchema::errors(const Json& value) const
{
    std::vector<std::string> errs;
    validateNode(value.impl->j, impl->raw, "", errs);
    return errs;
}

std::string JsonSchema::firstError(const Json& value) const
{
    const std::vector<std::string> errs = errors(value);
    return errs.empty() ? std::string() : errs.front();
}

const Json& JsonSchema::get() const
{
    return impl->schema;
}

bool JsonSchema::check(const Json& value, const Json& schema)
{
    return JsonSchema(schema).validate(value);
}

} // namespace nova
