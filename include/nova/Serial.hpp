#pragma once

// ============================================================
//  <nova/Serial.hpp> — ek hi include me poora Serialization module
//
//      #include <nova/Serial.hpp>
//      nova::BinaryWriter w; w.writeInt32(42);
//      nova::MessagePack::encode(json);
//      nova::Cbor::decode(bytes);
//      nova::Bson::encode(json);
// ============================================================

#include <nova/Serial/Binary.hpp>
#include <nova/Serial/Bson.hpp>
#include <nova/Serial/Cbor.hpp>
#include <nova/Serial/MessagePack.hpp>
