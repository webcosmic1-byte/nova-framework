#include <nova/GraphQL/Types.hpp>

#include <algorithm>

namespace nova {
namespace GraphQL {

// ============================================================
//  TypeRef
// ============================================================

const TypeRef& TypeRef::inner() const
{
    if (ofType) return *ofType;
    return *this;
}

const std::string& TypeRef::namedType() const
{
    static const std::string kEmpty;
    if (kind == Kind::Named) return name;
    if (ofType) return ofType->namedType();
    return kEmpty;
}

std::string TypeRef::toString() const
{
    if (kind == Kind::Named) return name;
    if (kind == Kind::List) return "[" + (ofType ? ofType->toString() : std::string("?")) + "]";
    return (ofType ? ofType->toString() : std::string("?")) + "!";
}

// ============================================================
//  FieldDef / ObjectType / EnumType / InputObjectType
// ============================================================

const ArgumentDef* FieldDef::findArg(const std::string& n) const
{
    for (const ArgumentDef& a : args) {
        if (a.name == n) return &a;
    }
    return nullptr;
}

FieldDef& FieldDef::arg(const std::string& n, const TypeRef& t)
{
    ArgumentDef a;
    a.name = n;
    a.type = t;
    args.push_back(a);
    return *this;
}

FieldDef& FieldDef::arg(const std::string& n, const TypeRef& t, const Json& defaultValue)
{
    ArgumentDef a;
    a.name = n;
    a.type = t;
    a.hasDefault = true;
    a.defaultValue = defaultValue;
    args.push_back(a);
    return *this;
}

FieldDef& ObjectType::field(const std::string& n, const TypeRef& t, Resolver r)
{
    FieldDef f;
    f.name = n;
    f.type = t;
    f.resolver = std::move(r);
    FieldDef& slot = fields[n];
    slot = std::move(f);
    return slot;
}

const FieldDef* ObjectType::findField(const std::string& n) const
{
    auto it = fields.find(n);
    if (it == fields.end()) return nullptr;
    return &it->second;
}

bool EnumType::has(const std::string& v) const
{
    return std::find(values.begin(), values.end(), v) != values.end();
}

bool InputObjectType::hasField(const std::string& n) const
{
    for (const auto& f : fields) {
        if (f.first == n) return true;
    }
    return false;
}

const TypeRef* InputObjectType::fieldType(const std::string& n) const
{
    for (const auto& f : fields) {
        if (f.first == n) return &f.second;
    }
    return nullptr;
}

// ============================================================
//  Schema
// ============================================================

Schema::Schema()
{
    scalars_ = {"String", "Int", "Float", "Boolean", "ID"};
}

ObjectType& Schema::object(const std::string& name)
{
    ObjectType& t = objects_[name];
    t.name = name;
    return t;
}

ObjectType& Schema::query()
{
    return object(queryType_);
}

ObjectType& Schema::mutation()
{
    return object(mutationType_);
}

Schema& Schema::queryType(const std::string& name)
{
    queryType_ = name;
    return *this;
}

Schema& Schema::mutationType(const std::string& name)
{
    mutationType_ = name;
    return *this;
}

Schema& Schema::enumType(const std::string& name, const std::vector<std::string>& values)
{
    EnumType e;
    e.name = name;
    e.values = values;
    enums_[name] = e;
    return *this;
}

Schema& Schema::inputType(const std::string& name,
                          const std::vector<std::pair<std::string, TypeRef>>& fields)
{
    InputObjectType t;
    t.name = name;
    t.fields = fields;
    inputs_[name] = t;
    return *this;
}

Schema& Schema::scalar(const std::string& name)
{
    if (!isScalar(name)) scalars_.push_back(name);
    return *this;
}

const ObjectType* Schema::findObject(const std::string& name) const
{
    auto it = objects_.find(name);
    if (it == objects_.end()) return nullptr;
    return &it->second;
}

const EnumType* Schema::findEnum(const std::string& name) const
{
    auto it = enums_.find(name);
    if (it == enums_.end()) return nullptr;
    return &it->second;
}

const InputObjectType* Schema::findInput(const std::string& name) const
{
    auto it = inputs_.find(name);
    if (it == inputs_.end()) return nullptr;
    return &it->second;
}

const ObjectType* Schema::queryRoot() const
{
    return findObject(queryType_);
}

const ObjectType* Schema::mutationRoot() const
{
    return findObject(mutationType_);
}

bool Schema::isBuiltinScalar(const std::string& name)
{
    return name == "String" || name == "Int" || name == "Float" || name == "Boolean" ||
           name == "ID";
}

bool Schema::isScalar(const std::string& name) const
{
    if (isBuiltinScalar(name)) return true;
    return std::find(scalars_.begin(), scalars_.end(), name) != scalars_.end();
}

bool Schema::isEnum(const std::string& name) const
{
    return enums_.find(name) != enums_.end();
}

bool Schema::isInput(const std::string& name) const
{
    return inputs_.find(name) != inputs_.end();
}

bool Schema::isObject(const std::string& name) const
{
    return objects_.find(name) != objects_.end();
}

bool Schema::isKnownType(const std::string& name) const
{
    return isScalar(name) || isEnum(name) || isInput(name) || isObject(name);
}

std::vector<std::string> Schema::objectNames() const
{
    std::vector<std::string> out;
    for (const auto& kv : objects_) out.push_back(kv.first);
    return out;
}

std::vector<std::string> Schema::enumNames() const
{
    std::vector<std::string> out;
    for (const auto& kv : enums_) out.push_back(kv.first);
    return out;
}

} // namespace GraphQL
} // namespace nova
