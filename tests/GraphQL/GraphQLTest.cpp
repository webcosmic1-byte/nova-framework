// ============================================================
//  tests/GraphQL/GraphQLTest.cpp — nova::GraphQL tests
//  parser + schema + executor + HTTP handler
// ============================================================

#include <nova/GraphQL.hpp>
#include <nova/Test.hpp>

#include <stdexcept>
#include <string>
#include <vector>

using namespace nova;
using nova::GraphQL::Document;
using nova::GraphQL::Error;
using nova::GraphQL::FieldDef;
using nova::GraphQL::ObjectType;
using nova::GraphQL::Operation;
using nova::GraphQL::Schema;
using nova::GraphQL::Selection;
using nova::GraphQL::TypeRef;
using nova::GraphQL::Value;

namespace {

Json obj(std::initializer_list<std::pair<const std::string, Json>> init)
{
    return Json::object(init);
}

// ---- test schema ----
Schema buildSchema()
{
    Schema s;
    s.enumType("Role", {"ADMIN", "USER"});
    s.inputType("UserFilter", {{"name", TypeRef::named("String")},
                               {"limit", TypeRef::named("Int")}});

    ObjectType& q = s.query();

    q.field("hello", TypeRef::named("String"),
            [](const Json&, const Json&, const Json&) { return Json("world"); });

    q.field("greet", TypeRef::named("String"),
            [](const Json& a, const Json&, const Json&) {
                return Json("hello " + a["name"].asString());
            })
        .arg("name", TypeRef::named("String"), Json("nova"));

    q.field("user", TypeRef::named("User"),
            [](const Json& a, const Json&, const Json&) {
                Json u = obj({{"id", Json(a["id"].asString())},
                              {"name", Json("User " + a["id"].asString())}});
                return u;
            })
        .arg("id", TypeRef::nonNull(TypeRef::named("ID")));

    q.field("users", TypeRef::nonNull(TypeRef::list(TypeRef::nonNull(TypeRef::named("User")))),
            [](const Json&, const Json&, const Json&) {
                Json arr = Json::array();
                arr.pushBack(obj({{"id", Json("1")}, {"name", Json("A")}}));
                arr.pushBack(obj({{"id", Json("2")}, {"name", Json("B")}}));
                return arr;
            });

    q.field("echo", TypeRef::named("Int"),
            [](const Json& a, const Json&, const Json&) { return Json(a["value"]); })
        .arg("value", TypeRef::named("Int"));

    q.field("ratio", TypeRef::named("Float"),
            [](const Json& a, const Json&, const Json&) { return Json(a["value"]); })
        .arg("value", TypeRef::named("Float"), Json(1.5));

    q.field("role", TypeRef::named("Role"),
            [](const Json& a, const Json&, const Json&) { return Json(a["role"]); })
        .arg("role", TypeRef::named("Role"));

    q.field("search", TypeRef::named("String"),
            [](const Json& a, const Json&, const Json&) {
                return Json("name=" + a["filter"]["name"].asString() + " limit=" +
                            std::to_string(a["filter"]["limit"].toInt()));
            })
        .arg("filter", TypeRef::named("UserFilter"));

    q.field("boom", TypeRef::named("String"),
            [](const Json&, const Json&, const Json&) -> Json {
                throw std::runtime_error("boom!");
            });

    q.field("whoami", TypeRef::named("String"),
            [](const Json&, const Json&, const Json& ctx) { return Json(ctx["user"]); });

    q.field("settings", TypeRef::named("Settings"),
            [](const Json&, const Json&, const Json&) {
                return obj({{"theme", Json("dark")}, {"lang", Json("en")}});
            });

    q.field("strict", TypeRef::named("Strict"),
            [](const Json&, const Json&, const Json&) { return obj({{"id", Json("9")}}); });

    q.field("strictHard", TypeRef::nonNull(TypeRef::named("Strict")),
            [](const Json&, const Json&, const Json&) { return obj({{"id", Json("9")}}); });

    q.field("listWithNull", TypeRef::list(TypeRef::nonNull(TypeRef::named("User"))),
            [](const Json&, const Json&, const Json&) {
                Json arr = Json::array();
                arr.pushBack(obj({{"id", Json("1")}, {"name", Json("A")}}));
                arr.pushBack(Json());
                return arr;
            });

    ObjectType& u = s.object("User");
    u.field("id", TypeRef::nonNull(TypeRef::named("ID")),
            [](const Json&, const Json& parent, const Json&) { return parent["id"]; });
    u.field("name", TypeRef::named("String"),
            [](const Json&, const Json& parent, const Json&) { return parent["name"]; });
    u.field("friend", TypeRef::named("User"),
            [](const Json&, const Json& parent, const Json&) {
                return obj({{"id", Json("99")},
                            {"name", Json("Friend of " + parent["id"].asString())}});
            });
    u.field("label", TypeRef::named("String"),
            [](const Json& a, const Json& parent, const Json&) {
                return Json(a["prefix"].asString() + parent["name"].asString());
            })
        .arg("prefix", TypeRef::named("String"), Json("#"));

    ObjectType& settings = s.object("Settings");
    // default resolver: parent["theme"] se padhta hai (koi resolver nahi)
    settings.field("theme", TypeRef::named("String"));
    settings.field("lang", TypeRef::named("String"));

    ObjectType& strict = s.object("Strict");
    strict.field("id", TypeRef::named("ID"),
                 [](const Json&, const Json& parent, const Json&) { return parent["id"]; });
    strict.field("label", TypeRef::nonNull(TypeRef::named("String")),
                 [](const Json&, const Json&, const Json&) -> Json { return Json(); });

    ObjectType& m = s.mutation();
    m.field("createUser", TypeRef::named("User"),
            [](const Json& a, const Json&, const Json&) {
                return obj({{"id", Json("3")}, {"name", Json(a["name"].asString())}});
            })
        .arg("name", TypeRef::nonNull(TypeRef::named("String")));
    m.field("ping", TypeRef::named("String"),
            [](const Json&, const Json&, const Json&) { return Json("pong"); });
    return s;
}

} // namespace

NOVA_TEST_MAIN("nova::GraphQL")
{
    // ========================================================
    //  1. Parser
    // ========================================================
    {
        const Document doc = nova::GraphQL::parse("{ hello }");
        NOVA_CHECK_EQ(doc.operations.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(doc.operations[0].type, "query");
        NOVA_CHECK_STR_EQ(doc.operations[0].name, "");
        NOVA_CHECK_EQ(doc.operations[0].selections.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(doc.operations[0].selections[0].name, "hello");
        NOVA_CHECK_TRUE(doc.operations[0].selections[0].kind == Selection::Kind::Field);
        NOVA_CHECK_TRUE(doc.operations[0].selections[0].alias.empty());
    }
    {
        // alias + nested selection + args of every kind
        const Document doc = nova::GraphQL::parse(R"(
            query GetUser($id: ID!, $withFriends: Boolean = true) {
                u: user(id: $id) {
                    id
                    ... on User { name }
                    friend @include(if: $withFriends) { id }
                }
            }
        )");
        const Operation& op = doc.operations[0];
        NOVA_CHECK_STR_EQ(op.name, "GetUser");
        NOVA_CHECK_EQ(op.variables.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(op.variables[0].name, "id");
        NOVA_CHECK_STR_EQ(op.variables[0].type.toString(), "ID!");
        NOVA_CHECK_TRUE(op.variables[0].type.isNonNull());
        NOVA_CHECK_FALSE(op.variables[0].hasDefault);
        NOVA_CHECK_STR_EQ(op.variables[1].name, "withFriends");
        NOVA_CHECK_STR_EQ(op.variables[1].type.toString(), "Boolean");
        NOVA_CHECK_TRUE(op.variables[1].hasDefault);
        NOVA_CHECK_TRUE(op.variables[1].defaultValue.kind == Value::Kind::Boolean);
        NOVA_CHECK_TRUE(op.variables[1].defaultValue.boolValue);

        const Selection& f = op.selections[0];
        NOVA_CHECK_STR_EQ(f.alias, "u");
        NOVA_CHECK_STR_EQ(f.name, "user");
        NOVA_CHECK_EQ(f.args.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(f.args[0].name, "id");
        NOVA_CHECK_TRUE(f.args[0].value.kind == Value::Kind::Variable);
        NOVA_CHECK_STR_EQ(f.args[0].value.text, "id");
        NOVA_CHECK_EQ(f.selections.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(f.selections[1].kind == Selection::Kind::InlineFragment ? "inline" : "other",
                          "inline");
        NOVA_CHECK_STR_EQ(f.selections[1].typeCondition, "User");
        NOVA_CHECK_STR_EQ(f.selections[2].name, "friend");
        NOVA_CHECK_EQ(f.selections[2].directives.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(f.selections[2].directives[0].name, "include");
        NOVA_CHECK_EQ(f.selections[2].directives[0].args.size(), static_cast<std::size_t>(1));
    }
    {
        // literals: int, float, string, bool, null, enum, list, object
        const Document doc = nova::GraphQL::parse(R"(
            {
              a(i: 42, f: -1.5, s: "hi \"there\"", b: true, n: null, e: ADMIN)
              c(l: [1, 2, 3], o: {x: 1, y: "z"})
            }
        )");
        const std::vector<nova::GraphQL::Argument>& args = doc.operations[0].selections[0].args;
        NOVA_CHECK_EQ(args.size(), static_cast<std::size_t>(6));
        NOVA_CHECK_TRUE(args[0].value.kind == Value::Kind::Int);
        NOVA_CHECK_STR_EQ(args[0].value.text, "42");
        NOVA_CHECK_TRUE(args[1].value.kind == Value::Kind::Float);
        NOVA_CHECK_STR_EQ(args[1].value.text, "-1.5");
        NOVA_CHECK_TRUE(args[2].value.kind == Value::Kind::String);
        NOVA_CHECK_STR_EQ(args[2].value.text, "hi \"there\"");
        NOVA_CHECK_TRUE(args[3].value.kind == Value::Kind::Boolean);
        NOVA_CHECK_TRUE(args[4].value.kind == Value::Kind::Null);
        NOVA_CHECK_TRUE(args[5].value.kind == Value::Kind::Enum);
        NOVA_CHECK_STR_EQ(args[5].value.text, "ADMIN");

        const std::vector<nova::GraphQL::Argument>& cargs = doc.operations[0].selections[1].args;
        NOVA_CHECK_TRUE(cargs[0].value.kind == Value::Kind::List);
        NOVA_CHECK_EQ(cargs[0].value.list.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_TRUE(cargs[1].value.kind == Value::Kind::Object);
        NOVA_CHECK_EQ(cargs[1].value.object.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(cargs[1].value.object[1].first, "y");
    }
    {
        // fragment definition + spread
        const Document doc = nova::GraphQL::parse(R"(
            query {
              user(id: 1) { ...UserBits }
            }
            fragment UserBits on User { id name }
        )");
        NOVA_CHECK_EQ(doc.fragments.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(doc.fragments[0].name, "UserBits");
        NOVA_CHECK_STR_EQ(doc.fragments[0].typeCondition, "User");
        NOVA_CHECK_EQ(doc.fragments[0].selections.size(), static_cast<std::size_t>(2));
        const Selection& spread = doc.operations[0].selections[0].selections[0];
        NOVA_CHECK_TRUE(spread.kind == Selection::Kind::FragmentSpread);
        NOVA_CHECK_STR_EQ(spread.name, "UserBits");
        NOVA_CHECK_TRUE(doc.findFragment("UserBits") != nullptr);
        NOVA_CHECK_TRUE(doc.findFragment("Nope") == nullptr);
    }
    {
        // mutation + comments + commas ignored
        const Document doc = nova::GraphQL::parse(R"(
            # ek comment
            mutation Create($name: String!) {
              createUser(name: $name) { id, name }
            }
        )");
        NOVA_CHECK_STR_EQ(doc.operations[0].type, "mutation");
        NOVA_CHECK_STR_EQ(doc.operations[0].name, "Create");
        NOVA_CHECK_EQ(doc.operations[0].selections[0].selections.size(),
                      static_cast<std::size_t>(2));
    }
    {
        // @skip + inline fragment without type condition
        const Document doc = nova::GraphQL::parse(
            "{ hello @skip(if: true) ... { a } ...Frag @include(if: false) }");
        NOVA_CHECK_EQ(doc.operations[0].selections.size(), static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(doc.operations[0].selections[0].directives[0].name, "skip");
        NOVA_CHECK_TRUE(doc.operations[0].selections[1].kind == Selection::Kind::InlineFragment);
        NOVA_CHECK_STR_EQ(doc.operations[0].selections[1].typeCondition, "");
        NOVA_CHECK_TRUE(doc.operations[0].selections[2].kind == Selection::Kind::FragmentSpread);
    }
    {
        // syntax errors -> Error (message hoti hai)
        NOVA_CHECK_THROWS(nova::GraphQL::parse("{"));
        NOVA_CHECK_THROWS(nova::GraphQL::parse("query {"));
        NOVA_CHECK_THROWS(nova::GraphQL::parse("{ hello"));
        NOVA_CHECK_THROWS(nova::GraphQL::parse("{ a(b: ) }"));
        NOVA_CHECK_THROWS(nova::GraphQL::parse("{ a } garbage"));
        NOVA_CHECK_THROWS(nova::GraphQL::parse("{ a(s: \"unterminated) }"));
        NOVA_CHECK_THROWS(nova::GraphQL::parse("{ }"));
        NOVA_CHECK_THROWS(nova::GraphQL::parse("fragment on User { id }"));
        NOVA_CHECK_THROWS(nova::GraphQL::parse("{ a % }"));

        bool caught = false;
        std::string message;
        try {
            nova::GraphQL::parse("{ a(b: ) }");
        } catch (const Error& e) {
            caught = true;
            message = e.what();
        }
        NOVA_CHECK_TRUE(caught);
        NOVA_CHECK_TRUE(message.find("GraphQL syntax error") != std::string::npos);

        Document out;
        std::string err;
        NOVA_CHECK_FALSE(nova::GraphQL::tryParse("{ a(b: ) }", out, &err));
        NOVA_CHECK_TRUE(err.find("syntax error") != std::string::npos);
        NOVA_CHECK_TRUE(nova::GraphQL::tryParse("{ a }", out, &err));
        NOVA_CHECK_TRUE(err.empty());
    }

    // ========================================================
    //  2. Schema + execution
    // ========================================================
    Schema schema = buildSchema();
    {
        NOVA_CHECK_TRUE(schema.queryRoot() != nullptr);
        NOVA_CHECK_TRUE(schema.mutationRoot() != nullptr);
        NOVA_CHECK_TRUE(schema.isObject("User"));
        NOVA_CHECK_TRUE(schema.isScalar("String"));
        NOVA_CHECK_TRUE(schema.isScalar("ID"));
        NOVA_CHECK_TRUE(schema.isEnum("Role"));
        NOVA_CHECK_TRUE(schema.isInput("UserFilter"));
        NOVA_CHECK_TRUE(schema.findEnum("Role")->has("ADMIN"));
        NOVA_CHECK_FALSE(schema.findEnum("Role")->has("NOPE"));
        NOVA_CHECK_TRUE(schema.findObject("User")->findField("id") != nullptr);
        NOVA_CHECK_TRUE(schema.findObject("User")->findField("zzz") == nullptr);
        NOVA_CHECK_TRUE(schema.findObject("User")->findField("label")->findArg("prefix") != nullptr);
        NOVA_CHECK_TRUE(schema.findObject("Query")->findField("hello")->findArg("nope") == nullptr);
        NOVA_CHECK_STR_EQ(TypeRef::list(TypeRef::nonNull(TypeRef::named("User"))).toString(),
                          "[User!]");
        NOVA_CHECK_STR_EQ(TypeRef::named("Int").toString(), "Int");
        NOVA_CHECK_STR_EQ(TypeRef::nonNull(TypeRef::named("ID")).namedType(), "ID");
    }
    {
        // simple field
        const Json r = nova::GraphQL::execute(schema, "{ hello }");
        NOVA_CHECK_STR_EQ(r["data"]["hello"].asString(), "world");
        NOVA_CHECK_FALSE(r.contains("errors"));
    }
    {
        // __typename
        const Json r = nova::GraphQL::execute(schema, "{ __typename hello }");
        NOVA_CHECK_STR_EQ(r["data"]["__typename"].asString(), "Query");
        NOVA_CHECK_STR_EQ(r["data"]["hello"].asString(), "world");
    }
    {
        // argument default vs provided
        const Json r1 = nova::GraphQL::execute(schema, "{ greet }");
        NOVA_CHECK_STR_EQ(r1["data"]["greet"].asString(), "hello nova");
        const Json r2 = nova::GraphQL::execute(schema, R"({ greet(name: "raj") })");
        NOVA_CHECK_STR_EQ(r2["data"]["greet"].asString(), "hello raj");
    }
    {
        // nested resolvers + parent + args + alias
        const Json r = nova::GraphQL::execute(schema, R"({
            u: user(id: 7) { id name label(prefix: "@") friend { id name } }
        })");
        NOVA_CHECK_STR_EQ(r["data"]["u"]["id"].asString(), "7");
        NOVA_CHECK_STR_EQ(r["data"]["u"]["name"].asString(), "User 7");
        NOVA_CHECK_STR_EQ(r["data"]["u"]["label"].asString(), "@User 7");
        NOVA_CHECK_STR_EQ(r["data"]["u"]["friend"]["id"].asString(), "99");
        NOVA_CHECK_STR_EQ(r["data"]["u"]["friend"]["name"].asString(), "Friend of 7");
        NOVA_CHECK_FALSE(r.contains("errors"));
    }
    {
        // variables: provided + default + required missing
        const Json r = nova::GraphQL::execute(schema, R"(
            query Q($id: ID!, $n: String = "dflt") { user(id: $id) { id name } greet(name: $n) }
        )", obj({{"id", Json("5")}}));
        NOVA_CHECK_STR_EQ(r["data"]["user"]["id"].asString(), "5");
        NOVA_CHECK_STR_EQ(r["data"]["greet"].asString(), "hello dflt");

        const Json missing = nova::GraphQL::execute(schema, "query Q($id: ID!) { user(id: $id) { id } }");
        NOVA_CHECK_TRUE(missing.contains("errors"));
        NOVA_CHECK_FALSE(missing.contains("data"));
        NOVA_CHECK_TRUE(missing["errors"][0]["message"].asString().find("$id") != std::string::npos);

        const Json badVar = nova::GraphQL::execute(schema, "{ echo(value: $nope) }");
        NOVA_CHECK_TRUE(badVar.contains("errors"));
        NOVA_CHECK_TRUE(badVar["errors"][0]["message"].asString().find("nope") != std::string::npos);
    }
    {
        // fragments + inline fragments
        const Json r = nova::GraphQL::execute(schema, R"(
            query {
              user(id: 1) { ...Bits ... on User { name } ... on Nope { name } }
            }
            fragment Bits on User { id }
        )");
        NOVA_CHECK_STR_EQ(r["data"]["user"]["id"].asString(), "1");
        NOVA_CHECK_STR_EQ(r["data"]["user"]["name"].asString(), "User 1");
        NOVA_CHECK_FALSE(r.contains("errors"));

        // unknown fragment -> error
        const Json bad = nova::GraphQL::execute(schema, "{ user(id: 1) { ...Missing } }");
        NOVA_CHECK_TRUE(bad.contains("errors"));
        NOVA_CHECK_TRUE(bad["errors"][0]["message"].asString().find("Missing") != std::string::npos);
    }
    {
        // @include / @skip with literal and variable
        const Json a = nova::GraphQL::execute(schema, "{ hello greet @skip(if: true) }");
        NOVA_CHECK_TRUE(a["data"].contains("hello"));
        NOVA_CHECK_FALSE(a["data"].contains("greet"));

        const Json b = nova::GraphQL::execute(schema,
            "query Q($show: Boolean!) { hello greet @include(if: $show) }",
            obj({{"show", Json(true)}}));
        NOVA_CHECK_TRUE(b["data"].contains("greet"));

        const Json c = nova::GraphQL::execute(schema,
            "query Q($show: Boolean!) { hello greet @include(if: $show) }",
            obj({{"show", Json(false)}}));
        NOVA_CHECK_FALSE(c["data"].contains("greet"));

        const Json d = nova::GraphQL::execute(schema, "{ hello @include(if: false) }");
        NOVA_CHECK_FALSE(d["data"].contains("hello"));
        NOVA_CHECK_TRUE(d["data"].isObject());
    }
    {
        // lists
        const Json r = nova::GraphQL::execute(schema, "{ users { id name } }");
        NOVA_CHECK_TRUE(r["data"]["users"].isArray());
        NOVA_CHECK_EQ(r["data"]["users"].size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(r["data"]["users"][1]["name"].asString(), "B");
        NOVA_CHECK_STR_EQ(r["data"]["users"][0]["id"].asString(), "1");
    }
    {
        // int / float / enum / input object arguments
        const Json i = nova::GraphQL::execute(schema, "{ echo(value: 42) }");
        NOVA_CHECK_EQ(i["data"]["echo"].toInt(), 42);
        const Json f = nova::GraphQL::execute(schema, "{ ratio }");
        NOVA_CHECK_NEAR(f["data"]["ratio"].toDouble(), 1.5, 1e-9);
        const Json f2 = nova::GraphQL::execute(schema, "{ ratio(value: 2.25) }");
        NOVA_CHECK_NEAR(f2["data"]["ratio"].toDouble(), 2.25, 1e-9);
        const Json e = nova::GraphQL::execute(schema, "{ role(role: ADMIN) }");
        NOVA_CHECK_STR_EQ(e["data"]["role"].asString(), "ADMIN");
        const Json bad = nova::GraphQL::execute(schema, "{ role(role: BOSS) }");
        NOVA_CHECK_TRUE(bad.contains("errors"));
        const Json in = nova::GraphQL::execute(schema,
            R"({ search(filter: {name: "raj", limit: 5}) })");
        NOVA_CHECK_STR_EQ(in["data"]["search"].asString(), "name=raj limit=5");
        const Json badIn = nova::GraphQL::execute(schema,
            R"({ search(filter: {name: "raj", zzz: 1}) })");
        NOVA_CHECK_TRUE(badIn.contains("errors"));
    }
    {
        // default resolver: parent object se value
        const Json r = nova::GraphQL::execute(schema, "{ settings { theme lang } }");
        NOVA_CHECK_STR_EQ(r["data"]["settings"]["theme"].asString(), "dark");
        NOVA_CHECK_STR_EQ(r["data"]["settings"]["lang"].asString(), "en");
    }
    {
        // context resolver ke paas pahunchta hai
        const Json r = nova::GraphQL::execute(schema, "{ whoami }", Json::object(), "",
                                              obj({{"user", Json("raj")}}));
        NOVA_CHECK_STR_EQ(r["data"]["whoami"].asString(), "raj");
    }
    {
        // validation errors: unknown field, unknown argument, missing required arg, bad value
        const Json uf = nova::GraphQL::execute(schema, "{ nope }");
        NOVA_CHECK_TRUE(uf.contains("errors"));
        NOVA_CHECK_TRUE(uf["errors"][0]["message"].asString().find("nope") != std::string::npos);
        NOVA_CHECK_TRUE(uf["errors"][0]["path"].isArray());
        NOVA_CHECK_STR_EQ(uf["errors"][0]["path"][0].asString(), "nope");

        const Json ua = nova::GraphQL::execute(schema, "{ user(id: 1, zzz: 2) { id } }");
        NOVA_CHECK_TRUE(ua.contains("errors"));
        NOVA_CHECK_TRUE(ua["errors"][0]["message"].asString().find("zzz") != std::string::npos);

        const Json mr = nova::GraphQL::execute(schema, "{ user { id } }");
        NOVA_CHECK_TRUE(mr.contains("errors"));
        NOVA_CHECK_TRUE(mr["errors"][0]["message"].asString().find("id") != std::string::npos);

        const Json bv = nova::GraphQL::execute(schema, R"({ echo(value: "text") })");
        NOVA_CHECK_TRUE(bv.contains("errors"));
        NOVA_CHECK_TRUE(bv["errors"][0]["message"].asString().find("invalid value") !=
                        std::string::npos);

        // unknown nested field
        const Json nf = nova::GraphQL::execute(schema, "{ user(id: 1) { id nope } }");
        NOVA_CHECK_TRUE(nf.contains("errors"));
        NOVA_CHECK_STR_EQ(nf["errors"][0]["path"][1].asString(), "nope");
        NOVA_CHECK_STR_EQ(nf["data"]["user"]["id"].asString(), "1");

        // object type field without subselection
        const Json ns = nova::GraphQL::execute(schema, "{ user(id: 1) }");
        NOVA_CHECK_TRUE(ns.contains("errors"));
        NOVA_CHECK_TRUE(ns["errors"][0]["message"].asString().find("subfields") != std::string::npos);
    }
    {
        // resolver exception -> error, field null, baaki data zinda
        const Json r = nova::GraphQL::execute(schema, "{ hello boom }");
        NOVA_CHECK_STR_EQ(r["data"]["hello"].asString(), "world");
        NOVA_CHECK_TRUE(r["data"]["boom"].isNull());
        NOVA_CHECK_TRUE(r.contains("errors"));
        NOVA_CHECK_STR_EQ(r["errors"][0]["message"].asString(), "boom!");
        NOVA_CHECK_STR_EQ(r["errors"][0]["path"][0].asString(), "boom");
    }
    {
        // NonNull propagation: nullable parent -> null parent, data bacha rehta hai
        const Json r = nova::GraphQL::execute(schema, "{ hello strict { id label } }");
        NOVA_CHECK_STR_EQ(r["data"]["hello"].asString(), "world");
        NOVA_CHECK_TRUE(r["data"]["strict"].isNull());
        NOVA_CHECK_TRUE(r.contains("errors"));

        // NonNull chain -> poora data null
        const Json h = nova::GraphQL::execute(schema, "{ hello strictHard { id label } }");
        NOVA_CHECK_TRUE(h["data"].isNull());
        NOVA_CHECK_TRUE(h.contains("errors"));

        // non-null list element null -> list null
        const Json l = nova::GraphQL::execute(schema, "{ hello listWithNull { id } }");
        NOVA_CHECK_TRUE(l["data"]["listWithNull"].isNull());
        NOVA_CHECK_STR_EQ(l["data"]["hello"].asString(), "world");
        NOVA_CHECK_TRUE(l.contains("errors"));
    }
    {
        // mutation
        const Json r = nova::GraphQL::execute(schema, R"(
            mutation { createUser(name: "raj") { id name } ping }
        )");
        NOVA_CHECK_STR_EQ(r["data"]["createUser"]["id"].asString(), "3");
        NOVA_CHECK_STR_EQ(r["data"]["createUser"]["name"].asString(), "raj");
        NOVA_CHECK_STR_EQ(r["data"]["ping"].asString(), "pong");

        // named mutation with variable
        const Json v = nova::GraphQL::execute(schema,
            "mutation NewUser($n: String!) { createUser(name: $n) { name } }",
            obj({{"n", Json("siya")}}), "NewUser");
        NOVA_CHECK_STR_EQ(v["data"]["createUser"]["name"].asString(), "siya");
    }
    {
        // operationName
        const std::string multi = "query A { hello } query B { __typename }";
        const Json a = nova::GraphQL::execute(schema, multi, Json::object(), "A");
        NOVA_CHECK_TRUE(a["data"].contains("hello"));
        const Json b = nova::GraphQL::execute(schema, multi, Json::object(), "B");
        NOVA_CHECK_STR_EQ(b["data"]["__typename"].asString(), "Query");
        const Json none = nova::GraphQL::execute(schema, multi);
        NOVA_CHECK_TRUE(none.contains("errors"));
        NOVA_CHECK_TRUE(none["errors"][0]["message"].asString().find("operation name") !=
                        std::string::npos);
        const Json unknown = nova::GraphQL::execute(schema, multi, Json::object(), "ZZZ");
        NOVA_CHECK_TRUE(unknown.contains("errors"));
    }
    {
        // syntax error in execute -> errors (throw nahi)
        const Json r = nova::GraphQL::execute(schema, "{ hello");
        NOVA_CHECK_TRUE(r.contains("errors"));
        NOVA_CHECK_FALSE(r.contains("data"));
        NOVA_CHECK_TRUE(r["errors"][0]["message"].asString().find("syntax error") !=
                        std::string::npos);
    }
    {
        // Request struct + empty schema
        nova::GraphQL::Request req;
        req.query = "{ hello }";
        const Json r = nova::GraphQL::execute(schema, req);
        NOVA_CHECK_STR_EQ(r["data"]["hello"].asString(), "world");

        Schema empty;
        const Json e = nova::GraphQL::execute(empty, "{ hello }");
        NOVA_CHECK_TRUE(e.contains("errors"));
        NOVA_CHECK_TRUE(e["errors"][0]["message"].asString().find("root type") != std::string::npos);
    }

    // ========================================================
    //  3. HTTP handler
    // ========================================================
    {
        Http::Request req = Http::Request::create("POST", "/graphql");
        req.setHeader("Content-Type", "application/json");
        req.setBody(R"({"query": "{ hello }"})");
        Http::Response res;
        NOVA_CHECK_TRUE(nova::GraphQL::handle(schema, req, res));
        NOVA_CHECK_EQ(res.status(), 200);
        NOVA_CHECK_TRUE(res.isJson());
        const Json body = Json::parse(res.body());
        NOVA_CHECK_STR_EQ(body["data"]["hello"].asString(), "world");
        NOVA_CHECK_FALSE(body.contains("errors"));
    }
    {
        // variables + operationName body me
        Http::Request req = Http::Request::create("POST", "/graphql");
        req.setBody(R"({"query":"query Get($id: ID!) { user(id: $id) { id name } }",
                        "variables":{"id":"11"},"operationName":"Get"})");
        Http::Response res;
        NOVA_CHECK_TRUE(nova::GraphQL::handle(schema, req, res));
        NOVA_CHECK_EQ(res.status(), 200);
        const Json body = Json::parse(res.body());
        NOVA_CHECK_STR_EQ(body["data"]["user"]["id"].asString(), "11");
        NOVA_CHECK_STR_EQ(body["data"]["user"]["name"].asString(), "User 11");
    }
    {
        // GraphQL error bhi 200 me aata hai (data null + errors)
        Http::Request req = Http::Request::create("POST", "/graphql");
        req.setBody(R"({"query":"{ nope }"})");
        Http::Response res;
        NOVA_CHECK_TRUE(nova::GraphQL::handle(schema, req, res));
        NOVA_CHECK_EQ(res.status(), 200);
        const Json body = Json::parse(res.body());
        NOVA_CHECK_TRUE(body.contains("errors"));
    }
    {
        // galat body -> 400
        Http::Request req = Http::Request::create("POST", "/graphql");
        req.setBody("{ not json");
        Http::Response res;
        NOVA_CHECK_FALSE(nova::GraphQL::handle(schema, req, res));
        NOVA_CHECK_EQ(res.status(), 400);
        const Json body = Json::parse(res.body());
        NOVA_CHECK_TRUE(body.contains("errors"));
        NOVA_CHECK_TRUE(body["errors"][0]["message"].asString().find("not valid JSON") !=
                        std::string::npos);

        Http::Request req2 = Http::Request::create("POST", "/graphql");
        req2.setBody(R"({"nope": 1})");
        Http::Response res2;
        NOVA_CHECK_FALSE(nova::GraphQL::handle(schema, req2, res2));
        NOVA_CHECK_EQ(res2.status(), 400);

        Http::Request req3 = Http::Request::create("POST", "/graphql");
        Http::Response res3;
        NOVA_CHECK_FALSE(nova::GraphQL::handle(schema, req3, res3));
        NOVA_CHECK_EQ(res3.status(), 400);
    }
    {
        // GET ?query=... bhi chalta hai
        Http::Request req = Http::Request::create("GET", "/graphql");
        req.setQueryParam("query", "{ hello }");
        Http::Response res;
        NOVA_CHECK_TRUE(nova::GraphQL::handle(schema, req, res));
        NOVA_CHECK_EQ(res.status(), 200);
        const Json body = Json::parse(res.body());
        NOVA_CHECK_STR_EQ(body["data"]["hello"].asString(), "world");
    }
    {
        // context HTTP handler se aage jaata hai
        Http::Request req = Http::Request::create("POST", "/graphql");
        req.setBody(R"({"query":"{ whoami }"})");
        Http::Response res;
        NOVA_CHECK_TRUE(nova::GraphQL::handle(schema, req, res, obj({{"user", Json("http-raj")}})));
        const Json body = Json::parse(res.body());
        NOVA_CHECK_STR_EQ(body["data"]["whoami"].asString(), "http-raj");
    }
}
NOVA_TEST_END()
