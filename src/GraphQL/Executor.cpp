#include <nova/GraphQL/Executor.hpp>

#include <exception>
#include <string>
#include <vector>

namespace nova {
namespace GraphQL {

namespace {

// ---- ek execution ka poora state ----
struct ExecCtx {
    const Schema& schema;
    const Document& doc;
    Json vars = Json::object();
    Json context = Json::object();
    Json errors = Json::array();

    ExecCtx(const Schema& s, const Document& d) : schema(s), doc(d) {}

    void addError(const std::string& message, const std::vector<Json>& path)
    {
        Json e = Json::object();
        e["message"] = message;
        if (!path.empty()) {
            Json p = Json::array();
            for (const Json& seg : path) p.pushBack(seg);
            e["path"] = p;
        }
        errors.pushBack(e);
    }
};

std::string pathToString(const std::vector<Json>& path)
{
    std::string out;
    for (const Json& seg : path) {
        if (!out.empty()) out += ".";
        out += seg.isString() ? seg.asString() : seg.dump();
    }
    return out;
}

Json errorResult(const std::string& message)
{
    Json err = Json::object();
    err["message"] = message;
    Json arr = Json::array();
    arr.pushBack(err);
    Json result = Json::object();
    result["errors"] = arr;
    return result;
}

// ---- literal / variable value -> Json ----
bool literalToJson(ExecCtx& ec, const Value& v, Json& out, std::string& err)
{
    switch (v.kind) {
        case Value::Kind::Variable: {
            if (!ec.vars.isObject() || !ec.vars.contains(v.text)) {
                err = "Variable \"$" + v.text + "\" is not defined.";
                return false;
            }
            out = ec.vars[v.text];
            return true;
        }
        case Value::Kind::Int: {
            try {
                out = Json(static_cast<long long>(std::stoll(v.text)));
            } catch (const std::exception&) {
                err = "Invalid integer literal \"" + v.text + "\".";
                return false;
            }
            return true;
        }
        case Value::Kind::Float: {
            try {
                out = Json(std::stod(v.text));
            } catch (const std::exception&) {
                err = "Invalid float literal \"" + v.text + "\".";
                return false;
            }
            return true;
        }
        case Value::Kind::String:
        case Value::Kind::Enum: {
            out = Json(v.text);
            return true;
        }
        case Value::Kind::Boolean: {
            out = Json(v.boolValue);
            return true;
        }
        case Value::Kind::Null: {
            out = Json();
            return true;
        }
        case Value::Kind::List: {
            Json arr = Json::array();
            for (const Value& item : v.list) {
                Json j;
                if (!literalToJson(ec, item, j, err)) return false;
                arr.pushBack(j);
            }
            out = arr;
            return true;
        }
        case Value::Kind::Object: {
            Json obj = Json::object();
            for (const auto& kv : v.object) {
                Json j;
                if (!literalToJson(ec, kv.second, j, err)) return false;
                obj[kv.first] = j;
            }
            out = obj;
            return true;
        }
    }
    err = "Unsupported value.";
    return false;
}

// ---- kya ye Json is type ke liye theek hai? ----
bool valueMatchesType(const Schema& schema, const TypeRef& type, const Json& v)
{
    if (type.isNonNull()) {
        if (v.isNull()) return false;
        return valueMatchesType(schema, type.inner(), v);
    }
    if (v.isNull()) return true;                    // nullable: null allowed
    if (type.isList()) {
        if (v.isArray()) {
            for (const Json& item : v.getArray()) {
                if (!valueMatchesType(schema, type.inner(), item)) return false;
            }
            return true;
        }
        return valueMatchesType(schema, type.inner(), v);   // single value -> list
    }
    const std::string& name = type.name;
    if (name == "String") return v.isString();
    if (name == "Int") return v.isNumberInteger();
    if (name == "Float") return v.isNumber();
    if (name == "Boolean") return v.isBoolean();
    if (name == "ID") return v.isString() || v.isNumberInteger();
    if (const EnumType* en = schema.findEnum(name)) return v.isString() && en->has(v.asString());
    if (const InputObjectType* in = schema.findInput(name)) {
        if (!v.isObject()) return false;
        for (const auto& kv : v.items()) {
            const TypeRef* ft = in->fieldType(kv.first);
            if (!ft) return false;
            if (!valueMatchesType(schema, *ft, kv.second)) return false;
        }
        for (const auto& f : in->fields) {
            if (f.second.isNonNull() && !v.contains(f.first)) return false;
        }
        return true;
    }
    if (schema.isObject(name)) return v.isObject();
    return true;                                    // unknown custom scalar: kuch bhi chalega
}

// ID type Int bhi leta hai (spec), par resolver ko hamesha string milta hai
Json coerceId(const TypeRef& type, const Json& value)
{
    if (type.namedType() == "ID" && value.isNumberInteger()) {
        return Json(std::to_string(value.toLong()));
    }
    return value;
}

// ---- field ke arguments bharo (literal + variable + default + validation) ----
bool coerceArgs(ExecCtx& ec, const ObjectType& owner, const FieldDef& field,
                const Selection& sel, Json& out, std::string& err)
{
    out = Json::object();
    for (const Argument& a : sel.args) {
        if (!field.findArg(a.name)) {
            err = "Unknown argument \"" + a.name + "\" on field \"" + owner.name + "." +
                  field.name + "\".";
            return false;
        }
    }
    for (const ArgumentDef& def : field.args) {
        const Argument* given = nullptr;
        for (const Argument& a : sel.args) {
            if (a.name == def.name) {
                given = &a;
                break;
            }
        }
        if (given) {
            Json value;
            if (!literalToJson(ec, given->value, value, err)) {
                err = "Argument \"" + def.name + "\" on field \"" + owner.name + "." + field.name +
                      "\": " + err;
                return false;
            }
            if (!valueMatchesType(ec.schema, def.type, value)) {
                err = "Argument \"" + def.name + "\" on field \"" + owner.name + "." + field.name +
                      "\" has invalid value for type \"" + def.type.toString() + "\".";
                return false;
            }
            out[def.name] = coerceId(def.type, value);
        } else if (def.hasDefault) {
            out[def.name] = def.defaultValue;
        } else if (def.type.isNonNull()) {
            err = "Argument \"" + def.name + "\" of required type \"" + def.type.toString() +
                  "\" on field \"" + owner.name + "." + field.name + "\" was not provided.";
            return false;
        }
    }
    return true;
}

// ---- @include / @skip ----
bool directivesPass(ExecCtx& ec, const std::vector<Directive>& dirs, bool& ok, std::string& err)
{
    ok = true;
    for (const Directive& d : dirs) {
        if (d.name != "include" && d.name != "skip") continue;
        const Argument* cond = nullptr;
        for (const Argument& a : d.args) {
            if (a.name == "if") {
                cond = &a;
                break;
            }
        }
        if (!cond) {
            err = "Directive \"@" + d.name + "\" requires an \"if\" argument.";
            return false;
        }
        Json value;
        if (!literalToJson(ec, cond->value, value, err)) {
            err = "Directive \"@" + d.name + "\": " + err;
            return false;
        }
        if (!value.isBoolean()) {
            err = "Directive \"@" + d.name + "\" ka \"if\" argument Boolean hona chahiye.";
            return false;
        }
        const bool flag = value.toBool();
        if (d.name == "include" && !flag) ok = false;
        if (d.name == "skip" && flag) ok = false;
    }
    return true;
}

// forward
Json execSelectionSet(ExecCtx& ec, const ObjectType& type, const std::vector<Selection>& sels,
                      const Json& parent, const std::vector<Json>& path, bool& nulled);

// ---- fragments + directives ko flatten karke sirf fields nikalo ----
void collectFields(ExecCtx& ec, const ObjectType& type, const std::vector<Selection>& sels,
                   const std::vector<Json>& path, std::vector<const Selection*>& out, int depth)
{
    if (depth > 32) {
        ec.addError("Fragment spread nesting is too deep.", path);
        return;
    }
    for (const Selection& s : sels) {
        if (!s.directives.empty()) {
            bool ok = true;
            std::string err;
            if (!directivesPass(ec, s.directives, ok, err)) {
                ec.addError(err, path);
                continue;
            }
            if (!ok) continue;
        }
        if (s.kind == Selection::Kind::Field) {
            out.push_back(&s);
        } else if (s.kind == Selection::Kind::FragmentSpread) {
            const FragmentDef* frag = ec.doc.findFragment(s.name);
            if (!frag) {
                ec.addError("Unknown fragment \"" + s.name + "\".", path);
                continue;
            }
            if (!frag->typeCondition.empty() && frag->typeCondition != type.name) continue;
            collectFields(ec, type, frag->selections, path, out, depth + 1);
        } else {
            if (!s.typeCondition.empty() && s.typeCondition != type.name) continue;
            collectFields(ec, type, s.selections, path, out, depth + 1);
        }
    }
}

// ---- value ko field ke type ke hisaab se poora karo ----
Json completeValue(ExecCtx& ec, const TypeRef& type, const Json& value,
                   const std::vector<Selection>& sels, const std::vector<Json>& path, bool& failed)
{
    if (type.isNonNull()) {
        if (value.isNull()) {
            ec.addError("Cannot return null for non-nullable position \"" + pathToString(path) + "\".",
                        path);
            failed = true;
            return Json();
        }
        Json v = completeValue(ec, type.inner(), value, sels, path, failed);
        if (v.isNull()) failed = true;
        return v;
    }
    if (value.isNull()) return Json();

    if (type.isList()) {
        if (!value.isArray()) {
            ec.addError("Expected a list value at \"" + pathToString(path) + "\".", path);
            failed = true;
            return Json();
        }
        Json arr = Json::array();
        const std::vector<Json> elems = value.getArray();
        for (std::size_t idx = 0; idx < elems.size(); ++idx) {
            std::vector<Json> elemPath = path;
            elemPath.push_back(Json(static_cast<long long>(idx)));
            bool elemFailed = false;
            Json v = completeValue(ec, type.inner(), elems[idx], sels, elemPath, elemFailed);
            if (elemFailed) {
                failed = true;          // non-null element null -> poora list null
                return Json();
            }
            arr.pushBack(v);
        }
        return arr;
    }

    const std::string& name = type.name;
    if (ec.schema.isScalar(name)) return value;
    if (const EnumType* en = ec.schema.findEnum(name)) {
        if (!value.isString() || !en->has(value.asString())) {
            ec.addError("Value \"" + (value.isString() ? value.asString() : value.dump()) +
                            "\" does not exist in \"" + name + "\" enum.",
                        path);
            failed = true;
            return Json();
        }
        return value;
    }
    if (const ObjectType* ot = ec.schema.findObject(name)) {
        if (!value.isObject()) {
            ec.addError("Expected an object value of type \"" + name + "\" at \"" +
                            pathToString(path) + "\".",
                        path);
            failed = true;
            return Json();
        }
        if (sels.empty()) {
            ec.addError("Field of type \"" + name + "\" must have a selection of subfields.", path);
            failed = true;
            return Json();
        }
        bool nulled = false;
        Json obj = execSelectionSet(ec, *ot, sels, value, path, nulled);
        if (nulled) {
            failed = true;
            return Json();
        }
        return obj;
    }

    ec.addError("Unknown type \"" + name + "\".", path);
    failed = true;
    return Json();
}

// ---- ek field resolve karo ----
Json resolveField(ExecCtx& ec, const ObjectType& owner, const Selection& sel, const Json& parent,
                  const std::vector<Json>& path, bool& nulled)
{
    nulled = false;
    if (sel.name == "__typename") return Json(owner.name);

    const FieldDef* field = owner.findField(sel.name);
    if (!field) {
        ec.addError("Cannot query field \"" + sel.name + "\" on type \"" + owner.name + "\".", path);
        return Json();
    }

    std::string err;
    Json args;
    if (!coerceArgs(ec, owner, *field, sel, args, err)) {
        ec.addError(err, path);
        if (field->type.isNonNull()) nulled = true;
        return Json();
    }

    Json value;
    try {
        if (field->resolver) {
            value = field->resolver(args, parent, ec.context);
        } else if (parent.isObject()) {
            value = parent[sel.name];               // default resolver: parent se padho
        } else {
            value = Json();
        }
    } catch (const std::exception& e) {
        ec.addError(e.what(), path);
        nulled = field->type.isNonNull();
        return Json();
    } catch (...) {
        ec.addError("Resolver threw an unknown error.", path);
        nulled = field->type.isNonNull();
        return Json();
    }

    bool failed = false;
    Json out = completeValue(ec, field->type, value, sel.selections, path, failed);
    if (failed || out.isNull()) {
        if (!failed && field->type.isNonNull()) {
            ec.addError("Cannot return null for non-nullable field \"" + owner.name + "." +
                            sel.name + "\".",
                        path);
        }
        if (field->type.isNonNull()) nulled = true;
        return Json();
    }
    return out;
}

// ---- selection set chalao ----
Json execSelectionSet(ExecCtx& ec, const ObjectType& type, const std::vector<Selection>& sels,
                      const Json& parent, const std::vector<Json>& path, bool& nulled)
{
    std::vector<const Selection*> fields;
    collectFields(ec, type, sels, path, fields, 0);

    Json out = Json::object();
    bool nonNullFailed = false;
    for (const Selection* sel : fields) {
        std::vector<Json> fpath = path;
        fpath.push_back(Json(sel->name));
        bool fieldNulled = false;
        Json v = resolveField(ec, type, *sel, parent, fpath, fieldNulled);
        if (fieldNulled) {
            nonNullFailed = true;
            continue;
        }
        const std::string key = sel->alias.empty() ? sel->name : sel->alias;
        if (!out.contains(key)) out[key] = v;       // pehla response key jeetta hai
    }
    nulled = nonNullFailed;
    if (nonNullFailed) return Json();
    return out;
}

} // namespace

// ============================================================
//  execute
// ============================================================

Json execute(const Schema& schema, const std::string& query, const Json& variables,
             const std::string& operationName, const Json& context)
{
    Document doc;
    try {
        doc = parse(query);
    } catch (const Error& e) {
        return errorResult(e.what());
    }

    const Operation* op = nullptr;
    if (!operationName.empty()) {
        op = doc.findOperation(operationName);
        if (!op) return errorResult("Unknown operation named \"" + operationName + "\".");
    } else if (doc.operations.size() == 1) {
        op = &doc.operations[0];
    } else {
        return errorResult("Must provide operation name if query contains multiple operations.");
    }

    const ObjectType* root = nullptr;
    if (op->type == "query") {
        root = schema.queryRoot();
    } else if (op->type == "mutation") {
        root = schema.mutationRoot();
    } else {
        return errorResult("Unsupported operation type \"" + op->type + "\".");
    }
    if (!root) {
        return errorResult("Schema does not define a \"" + op->type + "\" root type.");
    }

    ExecCtx ec(schema, doc);
    ec.context = context;
    if (variables.isObject()) ec.vars = variables;

    for (const VariableDef& vd : op->variables) {
        if (ec.vars.isObject() && ec.vars.contains(vd.name)) continue;
        if (vd.hasDefault) {
            Json dv;
            std::string err;
            if (!literalToJson(ec, vd.defaultValue, dv, err)) return errorResult(err);
            if (ec.vars.isObject()) ec.vars[vd.name] = dv;
        } else if (vd.type.isNonNull()) {
            return errorResult("Variable \"$" + vd.name + "\" of required type \"" +
                               vd.type.toString() + "\" was not provided.");
        }
    }

    bool nulled = false;
    const std::vector<Json> rootPath;
    Json data = execSelectionSet(ec, *root, op->selections, Json(), rootPath, nulled);

    Json result = Json::object();
    result["data"] = nulled ? Json() : data;
    if (!ec.errors.empty()) result["errors"] = ec.errors;
    return result;
}

Json execute(const Schema& schema, const Request& request, const Json& context)
{
    return execute(schema, request.query, request.variables, request.operationName, context);
}

} // namespace GraphQL
} // namespace nova
