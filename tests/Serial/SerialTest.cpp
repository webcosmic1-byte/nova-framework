// ============================================================
//  nova::Serial self-check (Binary, MessagePack, CBOR, BSON)
// ============================================================

#include <nova/Serial.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Serial")

    // ---- BinaryWriter / BinaryReader ----
    {
        BinaryWriter w;
        w.writeBool(true);
        w.writeInt8(-5);
        w.writeUInt16(1234);
        w.writeInt32(-123456);
        w.writeUInt64(9000000000ULL);
        w.writeFloat(1.5f);
        w.writeDouble(2.25);
        w.writeString("Nova");
        w.writeCString("hi");
        w.writeVarInt(300);

        const std::string bytes = w.data();
        BinaryReader r(bytes);
        NOVA_CHECK_TRUE(r.readBool());
        NOVA_CHECK_EQ(r.readInt8(), -5);
        NOVA_CHECK_EQ(r.readUInt16(), 1234);
        NOVA_CHECK_EQ(r.readInt32(), -123456);
        NOVA_CHECK_EQ(r.readUInt64(), 9000000000ULL);
        NOVA_CHECK_NEAR(r.readFloat(), 1.5, 1e-6);
        NOVA_CHECK_NEAR(r.readDouble(), 2.25, 1e-9);
        NOVA_CHECK_STR_EQ(r.readString(), "Nova");
        NOVA_CHECK_STR_EQ(r.readCString(), "hi");
        NOVA_CHECK_EQ(r.readVarInt(), 300u);
        NOVA_CHECK_TRUE(r.eof());
    }
    {
        BinaryReader r("ab");
        NOVA_CHECK_THROWS(r.readInt32());
        NOVA_CHECK_THROWS(r.readString());
    }

    // ---- MessagePack ----
    {
        const Json value = Json::parse(R"({"name":"Nova","count":3,"ok":true,"list":[1,2,3],"empty":null})");
        const std::string bytes = MessagePack::encode(value);
        const Json back = MessagePack::decode(bytes);
        NOVA_CHECK_STR_EQ(back["name"].asString(), "Nova");
        NOVA_CHECK_EQ(back["count"].toInt(), 3);
        NOVA_CHECK_TRUE(back["ok"].toBool());
        NOVA_CHECK_EQ(back["list"].size(), 3u);
        NOVA_CHECK_TRUE(back["empty"].isNull());
    }
    {
        // primitives
        NOVA_CHECK_EQ(MessagePack::decode(MessagePack::encode(Json(42))).toInt(), 42);
        NOVA_CHECK_EQ(MessagePack::decode(MessagePack::encode(Json(-100000))).toInt(), -100000);
        NOVA_CHECK_NEAR(MessagePack::decode(MessagePack::encode(Json(1.5))).toDouble(), 1.5, 1e-9);
        NOVA_CHECK_STR_EQ(MessagePack::decode(MessagePack::encode(Json("hello"))).asString(), "hello");
        NOVA_CHECK_THROWS(MessagePack::decode(std::string("\xc1", 1)));
    }

    // ---- CBOR ----
    {
        const Json value = Json::parse(R"({"name":"Nova","count":3,"ok":true,"list":[1,2,3],"empty":null})");
        const std::string bytes = Cbor::encode(value);
        const Json back = Cbor::decode(bytes);
        NOVA_CHECK_STR_EQ(back["name"].asString(), "Nova");
        NOVA_CHECK_EQ(back["count"].toInt(), 3);
        NOVA_CHECK_TRUE(back["ok"].toBool());
        NOVA_CHECK_EQ(back["list"].size(), 3u);
        NOVA_CHECK_TRUE(back["empty"].isNull());
    }
    {
        NOVA_CHECK_EQ(Cbor::decode(Cbor::encode(Json(42))).toInt(), 42);
        NOVA_CHECK_EQ(Cbor::decode(Cbor::encode(Json(-7))).toInt(), -7);
        NOVA_CHECK_NEAR(Cbor::decode(Cbor::encode(Json(1.5))).toDouble(), 1.5, 1e-9);
        NOVA_CHECK_STR_EQ(Cbor::decode(Cbor::encode(Json("hello"))).asString(), "hello");
        NOVA_CHECK_THROWS(Cbor::decode(std::string("\x1c", 1)));
    }

    // ---- BSON ----
    {
        const Json value = Json::parse(R"({"name":"Nova","count":3,"big":9000000000,"ok":true,"list":[1,2],"nested":{"x":1},"empty":null})");
        const std::string bytes = Bson::encode(value);
        const Json back = Bson::decode(bytes);
        NOVA_CHECK_STR_EQ(back["name"].asString(), "Nova");
        NOVA_CHECK_EQ(back["count"].toInt(), 3);
        NOVA_CHECK_EQ(back["big"].toLong(), 9000000000LL);
        NOVA_CHECK_TRUE(back["ok"].toBool());
        NOVA_CHECK_EQ(back["list"].size(), 2u);
        NOVA_CHECK_EQ(back["nested"]["x"].toInt(), 1);
        NOVA_CHECK_TRUE(back["empty"].isNull());
    }
    NOVA_CHECK_THROWS(Bson::encode(Json::parse("[1,2]")));
    NOVA_CHECK_THROWS(Bson::decode("xx"));

NOVA_TEST_END()
