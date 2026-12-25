#include <nova/Json/JsonSchema.hpp>

#include <cmath>
#include <regex>

namespace nova {
namespace {

bool typeMatches(const Json& value, const std::string& type)
{
    if (type == "null") return value.isNull();
    if (type == "boolean") return value.isBoolean();
    if (type == "number") return value.isNumber();
    if (type == "integer") {
        if (value.isNumberInteger()) return true;
        if (value.isNumberFloat()) {
            const double d = value.toDouble();
            return std::floor(d) == d;
        }
        return false;
    }
    if (type == "string") return value.isString();
    if (type == "array") return value.isArray();
    if (type == "object") return value.isObject();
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

void validateNode(const Json& value, const Json& schema, const std::string& path,
                  std::vector<std::string>& errs)
{
    if (schema.isBoolean()) {
        if (!schema.toBool()) errs.push_back((path.empty() ? "/" : path) + ": schema is false, nothing is allowed");
        return;
    }
    if (!schema.isObject()) return;    // not a schema object: ignore

    const std::string where = path.empty() ? "/" : path;   // "/" for the root value

    // ---- type ----
    if (schema.contains("type")) {
        const Json t = schema["type"];
        bool ok = false;
        if (t.isString()) {
            ok = typeMatches(value, t.asString());
        } else if (t.isArray()) {
            for (const Json& v : t.getArray()) {
                if (v.isString() && typeMatches(value, v.asString())) {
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
        const Json e = schema["enum"];
        if (e.isArray()) {
            bool found = false;
            for (const Json& v : e.getArray()) {
                if (v == value) {
                    found = true;
                    break;
                }
            }
            if (!found) errs.push_back(where + ": value is not one of " + e.dump());
        }
    }

    // ---- numbers ----
    if (value.isNumber()) {
        const double d = value.toDouble();
        if (schema.contains("minimum")) {
            const Json m = schema["minimum"];
            if (m.isNumber() && d < m.toDouble()) errs.push_back(where + ": less than minimum " + m.dump());
        }
        if (schema.contains("maximum")) {
            const Json m = schema["maximum"];
            if (m.isNumber() && d > m.toDouble()) errs.push_back(where + ": greater than maximum " + m.dump());
        }
        if (schema.contains("exclusiveMinimum")) {
            const Json m = schema["exclusiveMinimum"];
            if (m.isNumber() && d <= m.toDouble()) errs.push_back(where + ": must be greater than " + m.dump());
        }
        if (schema.contains("exclusiveMaximum")) {
            const Json m = schema["exclusiveMaximum"];
            if (m.isNumber() && d >= m.toDouble()) errs.push_back(where + ": must be less than " + m.dump());
        }
    }

    // ---- strings ----
    if (value.isString()) {
        const std::string s = value.asString();
        if (schema.contains("minLength")) {
            const Json m = schema["minLength"];
            if (m.isNumber() && static_cast<long long>(utf8Length(s)) < m.toLong())
                errs.push_back(where + ": shorter than minLength " + m.dump());
        }
        if (schema.contains("maxLength")) {
            const Json m = schema["maxLength"];
            if (m.isNumber() && static_cast<long long>(utf8Length(s)) > m.toLong())
                errs.push_back(where + ": longer than maxLength " + m.dump());
        }
        if (schema.contains("pattern")) {
            const Json p = schema["pattern"];
            if (p.isString()) {
                try {
                    if (!std::regex_search(s, std::regex(p.asString())))
                        errs.push_back(where + ": does not match pattern " + p.asString());
                } catch (const std::regex_error&) {
                    // bad pattern in the schema: ignore it
                }
            }
        }
    }

    // ---- arrays ----
    if (value.isArray()) {
        const std::vector<Json> items = value.getArray();

        if (schema.contains("minItems")) {
            const Json m = schema["minItems"];
            if (m.isNumber() && static_cast<long long>(items.size()) < m.toLong())
                errs.push_back(where + ": fewer items than minItems " + m.dump());
        }
        if (schema.contains("maxItems")) {
            const Json m = schema["maxItems"];
            if (m.isNumber() && static_cast<long long>(items.size()) > m.toLong())
                errs.push_back(where + ": more items than maxItems " + m.dump());
        }
        if (schema.contains("uniqueItems")) {
            const Json u = schema["uniqueItems"];
            if (u.isBoolean() && u.toBool()) {
                bool dup = false;
                for (std::size_t i = 0; i < items.size() && !dup; ++i) {
                    for (std::size_t k = i + 1; k < items.size(); ++k) {
                        if (items[i] == items[k]) {
                            dup = true;
                            break;
                        }
                    }
                }
                if (dup) errs.push_back(where + ": items are not unique");
            }
        }
        if (schema.contains("items")) {
            const Json it = schema["items"];
            if (it.isArray()) {
                const std::vector<Json> subs = it.getArray();
                for (std::size_t i = 0; i < items.size() && i < subs.size(); ++i)
                    validateNode(items[i], subs[i], childPath(path, std::to_string(i)), errs);
            } else {
                for (std::size_t i = 0; i < items.size(); ++i)
                    validateNode(items[i], it, childPath(path, std::to_string(i)), errs);
            }
        }
    }

    // ---- objects ----
    if (value.isObject()) {
        const std::map<std::string, Json> obj = value.getObject();

        if (schema.contains("minProperties")) {
            const Json m = schema["minProperties"];
            if (m.isNumber() && static_cast<long long>(obj.size()) < m.toLong())
                errs.push_back(where + ": fewer keys than minProperties " + m.dump());
        }
        if (schema.contains("maxProperties")) {
            const Json m = schema["maxProperties"];
            if (m.isNumber() && static_cast<long long>(obj.size()) > m.toLong())
                errs.push_back(where + ": more keys than maxProperties " + m.dump());
        }
        if (schema.contains("required")) {
            const Json req = schema["required"];
            if (req.isArray()) {
                for (const Json& r : req.getArray()) {
                    if (r.isString() && !value.contains(r.asString()))
                        errs.push_back(where + ": missing required key \"" + r.asString() + "\"");
                }
            }
        }
        if (schema.contains("properties")) {
            const Json props = schema["properties"];
            if (props.isObject()) {
                for (const auto& kv : obj) {
                    if (props.contains(kv.first))
                        validateNode(kv.second, props[kv.first], childPath(path, kv.first), errs);
                }
            }
        }
        if (schema.contains("additionalProperties")) {
            const Json ap = schema["additionalProperties"];
            const bool hasProps = schema.contains("properties");
            const Json props = hasProps ? schema["properties"] : Json();

            for (const auto& kv : obj) {
                if (hasProps && props.isObject() && props.contains(kv.first)) continue;

                if (ap.isBoolean()) {
                    if (!ap.toBool())
                        errs.push_back(where + ": additional property \"" + kv.first + "\" is not allowed");
                } else {
                    validateNode(kv.second, ap, childPath(path, kv.first), errs);
                }
            }
        }
    }
}

} // namespace

bool JsonSchema::validate(const Json& value) const
{
    std::vector<std::string> errs;
    validateNode(value, schema_, "", errs);
    return errs.empty();
}

std::vector<std::string> JsonSchema::errors(const Json& value) const
{
    std::vector<std::string> errs;
    validateNode(value, schema_, "", errs);
    return errs;
}

std::string JsonSchema::firstError(const Json& value) const
{
    const std::vector<std::string> errs = errors(value);
    return errs.empty() ? std::string() : errs.front();
}

bool JsonSchema::check(const Json& value, const Json& schema)
{
    return JsonSchema(schema).validate(value);
}

} // namespace nova
