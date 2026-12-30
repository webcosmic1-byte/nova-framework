#pragma once

#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace GraphQL {

// ============================================================
//  nova::GraphQL — chhota GraphQL engine (schema + parser + executor)
//
//  Usage:
//      nova::GraphQL::Schema schema;
//      schema.query().field("hello", nova::GraphQL::TypeRef::named("String"),
//                           [](const Json&, const Json&, const Json&) { return Json("world"); });
//      Json result = nova::GraphQL::execute(schema, "{ hello }");
//      // {"data":{"hello":"world"}}
//
//  Sab kuch ek hi dependency par: nova::Json. Koi naya dependency nahi.
// ============================================================

// GraphQL ka error: syntax error, validation error, resolver exception.
// Sab isi ek type me aate hai (std::runtime_error se bana hai).
class Error : public std::runtime_error {
public:
    explicit Error(const std::string& message) : std::runtime_error(message) {}
};

// ---- TypeRef: String, Int, [User!]! jaisa type expression ----
//  Kind::Named  -> name = "String"
//  Kind::List   -> ofType = element type
//  Kind::NonNull-> ofType = andar wala type
struct TypeRef {
    enum class Kind { Named, List, NonNull };

    Kind kind = Kind::Named;
    std::string name;                      // sirf Named me
    std::shared_ptr<TypeRef> ofType;       // List / NonNull me

    TypeRef() = default;
    explicit TypeRef(const std::string& n) : kind(Kind::Named), name(n) {}

    static TypeRef named(const std::string& n) { return TypeRef(n); }
    static TypeRef list(const TypeRef& inner)
    {
        TypeRef t;
        t.kind = Kind::List;
        t.ofType = std::make_shared<TypeRef>(inner);
        return t;
    }
    static TypeRef nonNull(const TypeRef& inner)
    {
        TypeRef t;
        t.kind = Kind::NonNull;
        t.ofType = std::make_shared<TypeRef>(inner);
        return t;
    }

    bool isNamed() const { return kind == Kind::Named; }
    bool isList() const { return kind == Kind::List; }
    bool isNonNull() const { return kind == Kind::NonNull; }

    // NonNull hata do (baaki same)
    TypeRef nullable() const { return kind == Kind::NonNull && ofType ? *ofType : *this; }
    // andar wala type (Named par khud)
    const TypeRef& inner() const;
    // sabse andar ka naam ("[User!]!" -> "User")
    const std::string& namedType() const;
    // "[User!]!"
    std::string toString() const;
};

// ---- resolver: (args, parent, ctx) -> Json ----
//  args   = field ke arguments (default bhare hue, variables substitute ho chuke)
//  parent = jis object par ye field hai (root par null)
//  ctx    = execute() ko diya gaya context (request scope)
using Resolver = std::function<Json(const Json& args, const Json& parent, const Json& ctx)>;

struct ArgumentDef {
    std::string name;
    TypeRef type;
    bool hasDefault = false;
    Json defaultValue;
};

struct FieldDef {
    std::string name;
    std::string description;
    TypeRef type;
    std::vector<ArgumentDef> args;
    Resolver resolver;

    const ArgumentDef* findArg(const std::string& n) const;

    // argument add karne ke helpers (chain kar sakte ho)
    FieldDef& arg(const std::string& n, const TypeRef& t);
    FieldDef& arg(const std::string& n, const TypeRef& t, const Json& defaultValue);
    FieldDef& describe(const std::string& text)
    {
        description = text;
        return *this;
    }
};

struct ObjectType {
    std::string name;
    std::string description;
    std::map<std::string, FieldDef> fields;

    FieldDef& field(const std::string& n, const TypeRef& t, Resolver r = Resolver());
    const FieldDef* findField(const std::string& n) const;
};

struct EnumType {
    std::string name;
    std::vector<std::string> values;
    bool has(const std::string& v) const;
};

struct InputObjectType {
    std::string name;
    std::vector<std::pair<std::string, TypeRef>> fields;
    bool hasField(const std::string& n) const;
    const TypeRef* fieldType(const std::string& n) const;
};

// ---- Schema: types ka collection + root types ----
class Schema {
private:
    std::map<std::string, ObjectType> objects_;
    std::map<std::string, EnumType> enums_;
    std::map<std::string, InputObjectType> inputs_;
    std::vector<std::string> scalars_;
    std::string queryType_ = "Query";
    std::string mutationType_ = "Mutation";

public:
    Schema();

    // ---- type declare karo ----
    ObjectType& object(const std::string& name);            // get ya create
    ObjectType& query();                                    // root query type
    ObjectType& mutation();                                 // root mutation type
    Schema& queryType(const std::string& name);
    Schema& mutationType(const std::string& name);
    Schema& enumType(const std::string& name, const std::vector<std::string>& values);
    Schema& inputType(const std::string& name,
                      const std::vector<std::pair<std::string, TypeRef>>& fields);
    Schema& scalar(const std::string& name);                // custom scalar

    // ---- lookup (null = nahi mila) ----
    const ObjectType* findObject(const std::string& name) const;
    const EnumType* findEnum(const std::string& name) const;
    const InputObjectType* findInput(const std::string& name) const;
    const ObjectType* queryRoot() const;
    const ObjectType* mutationRoot() const;

    bool isScalar(const std::string& name) const;
    bool isEnum(const std::string& name) const;
    bool isInput(const std::string& name) const;
    bool isObject(const std::string& name) const;
    bool isKnownType(const std::string& name) const;

    const std::string& queryTypeName() const { return queryType_; }
    const std::string& mutationTypeName() const { return mutationType_; }
    const std::map<std::string, ObjectType>& objects() const { return objects_; }
    std::vector<std::string> objectNames() const;
    std::vector<std::string> enumNames() const;

    // built-in scalars: String, Int, Float, Boolean, ID
    static bool isBuiltinScalar(const std::string& name);
};

} // namespace GraphQL
} // namespace nova
