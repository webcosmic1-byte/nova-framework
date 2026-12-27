// ============================================================
//  nova::Protobuf self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Protobuf")

    {
        Protobuf::Schema schema;
        schema.fields.push_back({"id", 1, Protobuf::Type::Int64});
        schema.fields.push_back({"name", 2, Protobuf::Type::String});
        schema.fields.push_back({"active", 3, Protobuf::Type::Bool});
        schema.fields.push_back({"score", 4, Protobuf::Type::Double});
        schema.fields.push_back({"tags", 5, Protobuf::Type::String, true});
        schema.fields.push_back({"delta", 6, Protobuf::Type::SInt32});

        Json message = Json::object();
        message["id"] = 42;
        message["name"] = "Nova";
        message["active"] = true;
        message["score"] = 1.5;
        message["tags"].pushBack("web");
        message["tags"].pushBack("cpp");
        message["delta"] = -7;

        const std::string bytes = Protobuf::encode(schema, message);
        const Json back = Protobuf::decode(schema, bytes);

        NOVA_CHECK_EQ(back["id"].toInt(), 42);
        NOVA_CHECK_STR_EQ(back["name"].asString(), "Nova");
        NOVA_CHECK_TRUE(back["active"].toBool());
        NOVA_CHECK_NEAR(back["score"].toDouble(), 1.5, 1e-9);
        NOVA_CHECK_EQ(back["tags"].size(), 2u);
        NOVA_CHECK_STR_EQ(back["tags"][1].asString(), "cpp");
        NOVA_CHECK_EQ(back["delta"].toInt(), -7);
    }

    // ---- missing fields skip ----
    {
        Protobuf::Schema schema;
        schema.fields.push_back({"a", 1, Protobuf::Type::Int32});
        schema.fields.push_back({"b", 2, Protobuf::Type::String});

        Json message = Json::object();
        message["a"] = 5;

        const Json back = Protobuf::decode(schema, Protobuf::encode(schema, message));
        NOVA_CHECK_EQ(back["a"].toInt(), 5);
        NOVA_CHECK_TRUE(back["b"].isNull());
    }

    // ---- unknown field skip ----
    {
        Protobuf::Schema schema1;
        schema1.fields.push_back({"a", 1, Protobuf::Type::Int32});
        schema1.fields.push_back({"b", 2, Protobuf::Type::String});

        Json message = Json::object();
        message["a"] = 1;
        message["b"] = "x";
        const std::string bytes = Protobuf::encode(schema1, message);

        Protobuf::Schema schema2;
        schema2.fields.push_back({"a", 1, Protobuf::Type::Int32});
        const Json back = Protobuf::decode(schema2, bytes);
        NOVA_CHECK_EQ(back["a"].toInt(), 1);
        NOVA_CHECK_TRUE(back["b"].isNull());
    }

    // ---- galat bytes ----
    NOVA_CHECK_THROWS(Protobuf::decode(Protobuf::Schema{}, std::string("\x80", 1)));   // adhura varint
    NOVA_CHECK_THROWS(Protobuf::encode(Protobuf::Schema{}, Json::parse("123")));       // object chahiye

NOVA_TEST_END()
