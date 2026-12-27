// ============================================================
//  nova::Serial — chhota example (Binary, MessagePack, CBOR, BSON)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_serial_example
// ============================================================

#include <nova/Serial.hpp>

#include <iostream>

int main()
{
    // ---- BinaryWriter / BinaryReader ----
    nova::BinaryWriter writer;
    writer.writeInt32(42);
    writer.writeString("Nova");
    writer.writeDouble(1.5);

    nova::BinaryReader reader(writer.data());
    std::cout << "Binary        : " << reader.readInt32() << ", " << reader.readString() << ", "
              << reader.readDouble() << "\n";

    // ---- JSON value sab formats me ----
    const nova::Json value = nova::Json::parse(R"({"name":"Nova","count":3,"ok":true})");

    const std::string mp = nova::MessagePack::encode(value);
    std::cout << "MessagePack   : " << mp.size() << " bytes -> " << nova::MessagePack::decode(mp).dump() << "\n";

    const std::string cbor = nova::Cbor::encode(value);
    std::cout << "CBOR          : " << cbor.size() << " bytes -> " << nova::Cbor::decode(cbor).dump() << "\n";

    const std::string bson = nova::Bson::encode(value);
    std::cout << "BSON          : " << bson.size() << " bytes -> " << nova::Bson::decode(bson).dump() << "\n";

    return 0;
}
