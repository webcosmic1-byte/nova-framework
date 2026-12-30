#pragma once

// nova::GraphQL — poora engine ek include se
//   Types.hpp    : Schema, ObjectType, FieldDef, TypeRef, Enum, input object, Error
//   Parser.hpp   : GraphQL document parser (AST)
//   Executor.hpp : validate + execute, {"data":..., "errors":[...]}
//   Http.hpp     : nova::GraphQL::handle(schema, req, res)

#include <nova/GraphQL/Executor.hpp>
#include <nova/GraphQL/Http.hpp>
#include <nova/GraphQL/Parser.hpp>
#include <nova/GraphQL/Types.hpp>
