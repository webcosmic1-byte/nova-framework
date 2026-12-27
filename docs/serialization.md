# Serialization

Header: `#include <nova/Serial.hpp>` (ya alag-alag: `nova/Serial/Binary.hpp`, `MessagePack.hpp`, `Cbor.hpp`, `Bson.hpp`)

Binary format, MessagePack, CBOR, BSON — sab `nova::Json` ke saath kaam karte hain.
Galat / adhura data -> `nova::FormatError`.

## BinaryWriter / BinaryReader

```cpp
#include <nova/Serial/Binary.hpp>

nova::BinaryWriter w;
w.writeBool(true);
w.writeInt8(-5);
w.writeUInt16(1234);
w.writeInt32(42);
w.writeUInt64(9000000000ULL);
w.writeFloat(1.5f);
w.writeDouble(2.25);
w.writeString("Nova");      // uint32 length + bytes
w.writeCString("hi");       // NUL-terminated
w.writeVarInt(300);         // 7-bit chunks (protobuf style)
std::string bytes = w.data();

nova::BinaryReader r(bytes);
r.readBool(); r.readInt8(); r.readUInt16(); r.readInt32();
r.readUInt64(); r.readFloat(); r.readDouble();
r.readString(); r.readCString(); r.readVarInt();

r.eof(); r.remaining(); r.position(); r.seek(0);
```

Sab little-endian hai (jo common hai). Adhura data padhne par `FormatError`.

## MessagePack

```cpp
#include <nova/Serial/MessagePack.hpp>

nova::Json value = nova::Json::parse(R"({"name":"Nova","count":3})");
std::string bytes = nova::MessagePack::encode(value);
nova::Json back = nova::MessagePack::decode(bytes);
```

Support: nil, bool, int (sab sizes), float/double, string, bin, array, map.

## CBOR

```cpp
#include <nova/Serial/Cbor.hpp>

std::string bytes = nova::Cbor::encode(value);
nova::Json back = nova::Cbor::decode(bytes);
```

Support: uint/neg int, byte string, text string, array, map, bool, null, float64.

## BSON

```cpp
#include <nova/Serial/Bson.hpp>

std::string bytes = nova::Bson::encode(value);    // object chahiye
nova::Json back = nova::Bson::decode(bytes);
```

Support: double, string, document, array, bool, null, int32, int64, binary.
