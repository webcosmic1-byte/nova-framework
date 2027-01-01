# GraphQL — `nova::GraphQL`

`nova-framework` me ek chhota par poora GraphQL engine hai: schema (type system),
query parser, validator + executor aur ek HTTP helper. Koi naya dependency nahi —
sab kuch `nova::Json` par bana hai.

Include:

```cpp
#include <nova/GraphQL.hpp>      // Types + Parser + Executor + Http, sab ek saath
// ya alag-alag:
#include <nova/GraphQL/Types.hpp>
#include <nova/GraphQL/Parser.hpp>
#include <nova/GraphQL/Executor.hpp>
#include <nova/GraphQL/Http.hpp>
```

---

## 1. Schema — type system

Schema me ye cheezein hain:

| Cheez | Kaise |
|---|---|
| Object type | `schema.object("User")` / `schema.query()` / `schema.mutation()` |
| Field | `ObjectType::field(name, TypeRef, resolver)` |
| Argument | `FieldDef::arg(name, TypeRef)` ya `FieldDef::arg(name, TypeRef, default)` |
| Scalar | `String`, `Int`, `Float`, `Boolean`, `ID` (built-in) + `schema.scalar("Date")` |
| List | `TypeRef::list(inner)` → `[User]` |
| NonNull | `TypeRef::nonNull(inner)` → `User!` |
| Enum | `schema.enumType("Role", {"ADMIN", "USER"})` |
| Input object | `schema.inputType("UserFilter", {{"name", TypeRef::named("String")}})` |
| Error | `nova::GraphQL::Error` (syntax / validation / resolver error) |

Resolver ka signature:

```cpp
using Resolver = std::function<nova::Json(const nova::Json& args,
                                          const nova::Json& parent,
                                          const nova::Json& ctx)>;
```

* `args` — field ke arguments (default bhare hue, variables substitute ho chuke, `ID` hamesha string)
* `parent` — jis object par ye field hai (root par `null`)
* `ctx` — `execute()` ko diya gaya context (request scope: user, db handle, kuch bhi)

### Schema banane ka example

```cpp
#include <nova/GraphQL.hpp>

using namespace nova;
using nova::GraphQL::Schema;
using nova::GraphQL::TypeRef;

Schema buildSchema()
{
    Schema s;
    s.enumType("Role", {"ADMIN", "USER"});
    s.inputType("UserFilter", {{"name", TypeRef::named("String")},
                               {"limit", TypeRef::named("Int")}});

    // ---- Query root ----
    s.query()
        .field("hello", TypeRef::named("String"),
               [](const Json&, const Json&, const Json&) { return Json("world"); })
        .field("greet", TypeRef::named("String"),
               [](const Json& a, const Json&, const Json&) {
                   return Json("hello " + a["name"].asString());
               })
        .arg("name", TypeRef::named("String"), Json("nova"))     // default value
        .field("user", TypeRef::named("User"),
               [](const Json& a, const Json&, const Json&) {
                   // a["id"] hamesha string (ID coercion)
                   return Json::object({{"id", Json(a["id"].asString())},
                                        {"name", Json("User " + a["id"].asString())}});
               })
        .arg("id", TypeRef::nonNull(TypeRef::named("ID")))
        .field("users", TypeRef::nonNull(TypeRef::list(TypeRef::nonNull(TypeRef::named("User")))),
               [](const Json&, const Json&, const Json&) { /* Json array lautao */ });

    // ---- Object type ----
    s.object("User")
        .field("id", TypeRef::nonNull(TypeRef::named("ID")),
               [](const Json&, const Json& parent, const Json&) { return parent["id"]; })
        .field("name", TypeRef::named("String"),
               [](const Json&, const Json& parent, const Json&) { return parent["name"]; })
        .field("label", TypeRef::named("String"),
               [](const Json& a, const Json& parent, const Json&) {
                   return Json(a["prefix"].asString() + parent["name"].asString());
               })
        .arg("prefix", TypeRef::named("String"), Json("#"));

    // ---- Mutation root ----
    s.mutation()
        .field("createUser", TypeRef::named("User"),
               [](const Json& a, const Json&, const Json&) {
                   return Json::object({{"id", Json("3")}, {"name", Json(a["name"].asString())}});
               })
        .arg("name", TypeRef::nonNull(TypeRef::named("String")));

    return s;
}
```

**Default resolver:** agar kisi field par koi resolver nahi diya (jaise `settings.field("theme", ...)`),
to executor `parent["theme"]` padh leta hai. Isse plain data objects seedhe expose kar sakte ho.

**Root type ke naam** default `Query` / `Mutation` hain; badalna ho to
`schema.queryType("RootQuery").mutationType("RootMutation")`.

---

## 2. Query chalana

```cpp
Schema schema = buildSchema();

Json r = nova::GraphQL::execute(schema, "{ hello }");
// {"data":{"hello":"world"}}

Json r2 = nova::GraphQL::execute(schema,
    "query GetUser($id: ID!) { user(id: $id) { id name label(prefix: \"@\") } }",
    Json::object({{"id", Json("7")}}),          // variables
    "GetUser",                                   // operationName (optional)
    Json::object({{"user", Json("raj")}}));      // context (optional)

// result -> {"data":{"user":{"id":"7","name":"User 7","label":"@User 7"}}}
```

`execute()` kabhi throw nahi karta — galti hone par `errors` array me message aata hai:

```json
{
  "data": { "hello": "world", "boom": null },
  "errors": [ { "message": "boom!", "path": ["boom"] } ]
}
```

Ek `Request` struct se bhi chal sakte ho:

```cpp
nova::GraphQL::Request req;
req.query = "{ hello }";
req.variables = Json::object({{"id", Json("1")}});
req.operationName = "";                 // optional
Json r = nova::GraphQL::execute(schema, req);
```

---

## 3. Parser — kya-kya chalta hai

```graphql
query GetUser($id: ID!, $show: Boolean = true) {
  u: user(id: $id) {          # alias
    id
    name @include(if: $show)  # directive
    friend @skip(if: false) { id }
    ...UserBits               # fragment spread
    ... on User { name }      # inline fragment
  }
}

fragment UserBits on User { id name }
```

* Operations: `query`, `mutation`, shorthand `{ ... }`, optional operation name, variable
  definitions with defaults (`$id: ID!`, `$n: Int = 5`).
* Selection sets, **field aliases** (`u: user`), nested selections.
* **Arguments**: literal values — string (`"x"`, `\"`, `\n`, `\uXXXX`), int, float, bool, null,
  enum, list (`[1, 2]`), object (`{name: "raj"}`) — aur variables (`$id`).
* **Fragments**: `fragment X on User { ... }` + `...X`; **inline fragments** `... on User { ... }`
  aur bina condition wala `... { ... }`.
* **Directives**: `@include(if: ...)` / `@skip(if: ...)` (literal ya variable ke saath).
* Comments (`# ...`), commas aur extra whitespace ignore hote hain.
* **Nesting cap 64** — parser me selection set / value (list, object) / type ki
  recursion depth 64 par ruk jati hai aur `nova::GraphQL::Error` throw hota hai
  (`"GraphQL syntax error: nesting bahut gehra hai (max 64) ..."`). Query
  attacker-controlled body hota hai, isliye `{{{{...` / `[[[[...` parser ka stack
  overflow nahi kara sakta. (Executor ka apna `depth > 32` check parse ke *baad* chalta
  hai, wo alag hai.)
* Syntax error par `nova::GraphQL::Error` throw hota hai
  (`"GraphQL syntax error: ... (at position N)"`). Throw na chahiye to:

```cpp
nova::GraphQL::Document doc;
std::string err;
if (!nova::GraphQL::tryParse("{ hello", doc, &err)) { /* err me message */ }
```

AST types: `Document`, `Operation`, `Selection` (`Kind::Field` / `FragmentSpread` /
`InlineFragment`), `FragmentDef`, `VariableDef`, `Argument`, `Directive`, `Value`.

---

## 4. Executor — validation aur behaviour

`execute()` schema ke against validate karta hai. Ye sab **error** deta hai (message + `path`):

| Case | Message ka roop |
|---|---|
| Unknown field | `Cannot query field "nope" on type "Query".` |
| Unknown argument | `Unknown argument "zzz" on field "Query.user".` |
| Required argument missing | `Argument "id" of required type "ID!" on field "Query.user" was not provided.` |
| Argument value galat | `Argument "value" ... has invalid value for type "Int".` |
| Enum me na ho | `Value "BOSS" does not exist in "Role" enum.` |
| Required variable missing | `Variable "$id" of required type "ID!" was not provided.` |
| Variable define nahi | `Variable "$nope" is not defined.` |
| Unknown fragment | `Unknown fragment "Missing".` |
| Object field bina subselection | `Field of type "User" must have a selection of subfields.` |
| Resolver ne throw kiya | resolver ka message |

Baaki behaviour:

* **Resolvers recursively** chalte hain — har field ka `parent` uska enclosing object hota hai.
* **Variable substitution** — variables `args` me substitute hote hain; default values bhi.
* **Lists** — `[User!]!` me har element par selection set apply hota hai; path me index aata hai
  (`["users", 0, "name"]`).
* **NonNull null propagation** — non-null field `null` lauta de (ya uske andar koi non-null
  fail ho) to poora parent object `null` ho jata hai; agar wo parent khud non-null tha to
  upar tak fail hota hai aur `"data": null` ho sakta hai. Error list me rehti hai.
* **`__typename`** har object par milta hai (root par `"Query"`).
* **Mutations** selections ke order me hi chalti hain.
* **Multiple operations** — `operationName` do; na do to
  `Must provide operation name if query contains multiple operations.`
* **Context** har resolver ke teesre argument me pahunchta hai.
* Ek field ka error baaki data ko nahi maarta — bacha hua data normally aata hai.

---

## 5. HTTP helper

```cpp
#include <nova/GraphQL.hpp>

Schema schema = buildSchema();

router.post("/graphql", [&schema](const Http::Request& req, Http::Response& res) {
    nova::GraphQL::handle(schema, req, res);          // body padho, result likho
    // context chahiye to: handle(schema, req, res, Json::object({{"user", Json("raj")}}))
});
```

Request body (JSON):

```json
{
  "query": "query GetUser($id: ID!) { user(id: $id) { id name } }",
  "variables": { "id": "7" },
  "operationName": "GetUser"
}
```

Response:

* theek body → **200** + result JSON (`{"data": ...}` / `{"data": ..., "errors": [...]}`).
  GraphQL convention ke hisaab se field-level errors bhi 200 me aate hain.
* body JSON nahi hai / khaali hai / `"query"` string nahi hai → **400** + `{"errors":[{"message": "..."}]}`.
* `handle()` `bool` lauta deta hai — `true` = body theek tha, `false` = 400 wala case.

`GET /graphql?query=...` (aur optional `&variables=<url-encoded JSON>&operationName=...`) bhi chalta hai.

---

## 6. Errors — `nova::GraphQL::Error`

```cpp
class Error : public std::runtime_error { ... };
```

Parser isi ko throw karta hai; `execute()` usse pakad kar `errors` array me daal deta hai.
Apne code me bhi isi type ka use kar sakte ho.

---

## 7. Tests

`tests/GraphQL/GraphQLTest.cpp` — parser ke saare constructs, execution (nested resolvers,
args, variables, aliases, fragments, `@include`/`@skip`, lists, errors + null propagation,
mutation, operationName, context) aur HTTP handler ke checks (200+).

```sh
cmake --build build --target GraphQLTest && ./build/GraphQLTest
```
