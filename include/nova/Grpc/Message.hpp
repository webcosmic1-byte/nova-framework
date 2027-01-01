#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {
namespace Grpc {

// ============================================================
//  nova::Grpc — message framing (gRPC over HTTP/2)
//
//  Ek gRPC message wire par aise jata hai:
//
//      +--------+--------------------+------------------+
//      | flag 1 | length 4 (BE)      | payload (N byte) |
//      +--------+--------------------+------------------+
//       0x00     uint32 big-endian    protobuf bytes
//
//  flag = 0 -> payload uncompressed
//  flag = 1 -> compressed (nova ise support NAHI karta — decode par
//              FrameStatus::Compressed milta hai, aur server INTERNAL
//              status bhejta hai). Documented limitation hai.
//  flag = 2..255 -> wire spec me invalid (protocol error) — decode par
//              FrameStatus::InvalidFlag milta hai.
//
//  Ek HTTP/2 stream me ek se zyada message aa sakte hain (streaming);
//  isliye decodeMessages() poore buffer ko tod kar vector deta hai.
//
//  Usage:
//      std::string wire = nova::Grpc::encodeMessage("hello");   // 5 + 5 byte
//      std::string payload;
//      std::size_t consumed = 0;
//      auto st = nova::Grpc::decodeMessage(wire, payload, consumed);
//      // st == FrameStatus::Ok, payload == "hello", consumed == 10
// ============================================================

constexpr std::size_t kMessageHeaderSize = 5;                     // 1 + 4
constexpr std::size_t kDefaultMaxMessageSize = 4u * 1024u * 1024u; // 4 MiB

enum class FrameStatus {
    Ok,          // poora message mil gaya
    Incomplete,  // aur bytes chahiye (buffer chhota hai)
    Compressed,  // flag 1 — compression supported nahi
    TooLarge,    // declared length maxSize se bada
    InvalidFlag  // flag 2-255 — gRPC wire spec me sirf 0 aur 1 valid hain
};

// payload ko frame karo (flag 0 + 4 byte big-endian length + payload)
std::string encodeMessage(const std::string& payload);

// ek hi stream me kai messages (back-to-back frames)
std::string encodeMessages(const std::vector<std::string>& payloads);

// buffer ke shuru se ek message nikalo.
//   consumed = kitne bytes khaye (sirf Ok par set hota hai)
FrameStatus decodeMessage(const std::string& buffer, std::string& payloadOut, std::size_t& consumed,
                          std::size_t maxSize = kDefaultMaxMessageSize);

// buffer ke saare messages. false = koi frame kharab (errorOut me wajah).
bool decodeMessages(const std::string& buffer, std::vector<std::string>& out,
                    std::string* errorOut = nullptr, std::size_t maxSize = kDefaultMaxMessageSize);

// frame ka compressed flag (buffer me 5 byte se kam ho to false)
bool isCompressedFrame(const std::string& buffer);

// FrameStatus ko readable text (test/debug ke liye)
const char* frameStatusName(FrameStatus status);

} // namespace Grpc
} // namespace nova
