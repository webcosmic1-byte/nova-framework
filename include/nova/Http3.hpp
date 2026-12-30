#pragma once

// ============================================================
//  nova::Http3 — HTTP/3 (RFC 9114) protocol layer, ek hi include se
//
//  Kya-kya andar hai:
//      Varint.hpp     QUIC variable-length integers (RFC 9000 §16)
//      Frame.hpp      HTTP/3 frames + SETTINGS (RFC 9114 §7)
//      Qpack.hpp      QPACK header compression (RFC 9204)
//      Message.hpp    Http::Request/Response <-> pseudo headers, Alt-Svc
//      Transport.hpp  abstract transport + loopback + Client/Server
//      QuicTransport.hpp  ASLI QUIC transport (picoquic + picotls):
//                         QuicServer / QuicClient (NOVA_ENABLE_HTTP3)
//
//  Usage:
//      #include <nova/Http3.hpp>
//
//      nova::Http3::Loopback loop;
//      nova::Http3::Server server(loop.serverSide(),
//                                 [](const nova::Http::Request& req, nova::Http::Response& res) {
//                                     res.setStatus(200).setBody("hello " + req.path());
//                                 });
//      nova::Http3::Client client(loop.clientSide());
//      client.send(nova::Http::Request::create("GET", "/hello"));
//      server.poll();
//      nova::Http::Response res;
//      client.receive(res);       // 200, body "hello /hello"
//
//  Ye layer pure C++ hai — koi UDP socket nahi. Asli network ke liye
//  QuicTransport.hpp use karo (picoquic + picotls, CMake option
//  NOVA_ENABLE_HTTP3):
//
//      nova::Http3::QuicServer server;
//      server.listen("127.0.0.1", 0, certPem, keyPem, handler);
//      server.start();
//      nova::Http3::QuicClient client;
//      client.request("127.0.0.1", server.port(), req, res);
//
//  Details docs/http3.md me.
// ============================================================

#include <nova/Http3/Varint.hpp>
#include <nova/Http3/Frame.hpp>
#include <nova/Http3/Qpack.hpp>
#include <nova/Http3/Message.hpp>
#include <nova/Http3/Transport.hpp>
#include <nova/Http3/QuicTransport.hpp>
