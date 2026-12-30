#pragma once

#include <string>
#include <string_view>

#include <nova/Format/Protobuf.hpp>
#include <nova/Grpc/Message.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Grpc {
namespace Codec {

// ============================================================
//  nova::Grpc::Codec — payload ke liye protobuf helper
//
//  gRPC ka payload by definition protobuf bytes hota hai (kuch bhi ho sakta
//  hai, par nova me protobuf hai). Yaha nova::Protobuf ke upar do chhote
//  wrapper hain taaki handler me schema se seedha kaam ho:
//
//      nova::Protobuf::Schema schema = {
//          {"id",   1, nova::Protobuf::Type::Int64},
//          {"name", 2, nova::Protobuf::Type::String},
//      };
//      nova::Json msg = nova::Json::object();
//      msg["id"] = 7;
//      msg["name"] = "Nova";
//
//      // handler ke andar: bytes -> Json, Json -> bytes
//      nova::Json in = nova::Grpc::Codec::decode(schema, requestBytes);
//      nova::Json out = nova::Json::object();
//      out["id"] = in["id"];
//      std::string responseBytes = nova::Grpc::Codec::encode(schema, out);
//
//  Galat bytes par nova::FormatError aata hai (nova::Protobuf jaisa hi).
// ============================================================

// Json -> protobuf bytes (nova::Protobuf::encode ka alias)
std::string encode(const Protobuf::Schema& schema, const Json& message);

// protobuf bytes -> Json (nova::Protobuf::decode ka alias)
Json decode(const Protobuf::Schema& schema, std::string_view bytes);

// Json -> framed gRPC message (encode + 5-byte framing)
std::string encodeMessage(const Protobuf::Schema& schema, const Json& message);

// framed gRPC message -> Json (framing hatao, phir decode)
Json decodeMessage(const Protobuf::Schema& schema, const std::string& framed);

} // namespace Codec
} // namespace Grpc
} // namespace nova
