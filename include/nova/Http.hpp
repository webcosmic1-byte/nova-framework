#pragma once

// ============================================================
//  nova::Http — HTTP umbrella header
//
//  Abhi HTTP/2 (RFC 7540) + HPACK (RFC 7541) ke headers yahan se aate hain:
//      #include <nova/Http.hpp>
//      nova::Http::Hpack::Encoder enc;
//      nova::Http::Http2::Client client;
//
//  HTTP/1.1 server/client ke liye alag headers:
//      #include <nova/Http/Server.hpp>
//      #include <nova/Http/Client.hpp>
// ============================================================

#include <nova/Http/Hpack.hpp>
#include <nova/Http/Http2.hpp>
