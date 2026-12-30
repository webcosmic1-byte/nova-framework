#pragma once

// ============================================================
//  nova::Grpc — gRPC over HTTP/2 (nova ka apna, chhota implementation)
//
//  Ek hi include:
//      #include <nova/Grpc.hpp>
//
//  Isme kya hai:
//      Message.hpp   — 5-byte framed message (1 flag + 4 length BE + payload)
//      Status.hpp    — gRPC status codes + grpc-status/grpc-message trailers
//      Service.hpp   — Service + Registry (/pkg.Service/Method -> handler)
//      Server.hpp    — ServerConnection (frames) + Server (TCP, h2c)
//      Client.hpp    — unary call over Http2::Client
//      Codec.hpp     — nova::Protobuf ke upar payload helpers
//
//  Jo NAHI hai (documented limitations):
//      - compression (grpc-encoding: gzip etc.) — flag 1 aane par error
//      - streaming RPC (client/server/bidi) — abhi unary call hi
//      - deadlines / cancellation propagation
//      - TLS (h2c prior knowledge, wahi jo nova::Http::Http2 karta hai)
// ============================================================

#include <nova/Grpc/Client.hpp>
#include <nova/Grpc/Codec.hpp>
#include <nova/Grpc/Message.hpp>
#include <nova/Grpc/Metadata.hpp>
#include <nova/Grpc/Server.hpp>
#include <nova/Grpc/Service.hpp>
#include <nova/Grpc/Status.hpp>
