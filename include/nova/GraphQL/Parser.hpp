#pragma once

#include <string>
#include <utility>
#include <vector>

#include <nova/GraphQL/Types.hpp>

namespace nova {
namespace GraphQL {

// ============================================================
//  nova::GraphQL — query parser (AST)
//
//  Document = operations (query / mutation) + fragment definitions.
//  Syntax galat ho to nova::GraphQL::Error throw hota hai.
// ============================================================

// Ek literal value ya variable ($id).
struct Value {
    enum class Kind { Variable, Int, Float, String, Boolean, Null, Enum, List, Object };

    Kind kind = Kind::Null;
    std::string text;        // variable ka naam / string / enum ka naam / number ka text
    bool boolValue = false;
    std::vector<Value> list;
    std::vector<std::pair<std::string, Value>> object;
};

struct Argument {
    std::string name;
    Value value;
};

struct Directive {
    std::string name;                        // "include" / "skip"
    std::vector<Argument> args;
};

struct Selection {
    enum class Kind { Field, FragmentSpread, InlineFragment };

    Kind kind = Kind::Field;
    std::string name;                        // field ka naam / fragment ka naam
    std::string alias;                       // "u: user" -> alias = "u"
    std::string typeCondition;               // "... on User" -> "User"
    std::vector<Argument> args;
    std::vector<Directive> directives;
    std::vector<Selection> selections;
};

struct FragmentDef {
    std::string name;
    std::string typeCondition;
    std::vector<Directive> directives;
    std::vector<Selection> selections;
};

struct VariableDef {
    std::string name;                        // "$id" -> "id"
    TypeRef type;
    bool hasDefault = false;
    Value defaultValue;
};

struct Operation {
    std::string type = "query";              // "query" / "mutation" / "subscription"
    std::string name;
    std::vector<VariableDef> variables;
    std::vector<Directive> directives;
    std::vector<Selection> selections;
};

struct Document {
    std::vector<Operation> operations;
    std::vector<FragmentDef> fragments;

    const FragmentDef* findFragment(const std::string& name) const;
    const Operation* findOperation(const std::string& name) const;
};

// Document parse karo; syntax error par Error throw.
Document parse(const std::string& source);

// Parse karo, par throw mat karo (false = syntax error, errorMessage me baat)
bool tryParse(const std::string& source, Document& out, std::string* errorMessage = nullptr);

} // namespace GraphQL
} // namespace nova
