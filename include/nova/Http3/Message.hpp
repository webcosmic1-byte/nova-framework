#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http3/Qpack.hpp>

namespace nova {
namespace Http3 {

// ============================================================
//  nova::Http3::Message — nova ke Http::Request/Response <-> HTTP/3
//
//  HTTP/3 me request ka "start line" nahi hota. Sab kuch pseudo headers
//  me jata hai (RFC 9114 §4.3.1):
//      :method     GET
//      :scheme     https
//      :path       /user/42?page=2
//      :authority  example.com
//  Uske baad normal headers — naam hamesha lowercase (RFC 9114 §4.2).
//  Response me :status hota hai (jaise :status 200).
//
//  Usage:
//      auto fields = nova::Http3::Message::requestToFields(req);
//      nova::Http3::Qpack::Encoder enc;
//      std::string block = enc.encode(fields);          // HEADERS frame ka payload
//
//      nova::Http::Request req2;
//      nova::Http3::Message::fieldsToRequest(fields, req2);
// ============================================================

namespace Message {

// ---- request ----
// :method, :scheme, :path, :authority + regular headers (lowercase).
std::vector<Qpack::Field> requestToFields(const nova::Http::Request& request);
// Wapas nova::Http::Request. false = pseudo header missing / galat.
bool fieldsToRequest(const std::vector<Qpack::Field>& fields, nova::Http::Request& out);

// ---- response ----
// :status + regular headers (lowercase). Body alag DATA frame me jata hai.
std::vector<Qpack::Field> responseToFields(const nova::Http::Response& response);
bool fieldsToResponse(const std::vector<Qpack::Field>& fields, nova::Http::Response& out);

// Header name ko lowercase karo (HTTP/3 me header names lowercase hote hain).
std::string lowerName(const std::string& name);

// Ye header HTTP/3 me allowed nahi (connection-specific) — hata diya jata hai.
bool isForbiddenHeader(const std::string& lowerName);

// Pseudo header hai? (naam ':' se shuru)
inline bool isPseudo(const std::string& name)
{
    return !name.empty() && name[0] == ':';
}

} // namespace Message

// ---- Alt-Svc (RFC 7838) ----

// Alt-Svc header ki value jo HTTP/3 (h3) ka elaan karti hai:
//      h3=":port"; ma=maxAge
// Example: altSvc(443, 86400) -> h3=":443"; ma=86400
std::string altSvc(std::uint16_t port, std::uint32_t maxAge = 86400);

// Wahi cheez ek ready header ke roop me: res.setHeader("Alt-Svc", ...)
// (nova::Http::Response ko return karta hai taaki chain kar sako).
nova::Http::Response& setAltSvc(nova::Http::Response& response, std::uint16_t port,
                                std::uint32_t maxAge = 86400);

// Alt-Svc value ko parse karo — h3 ka port aur ma nikalta hai.
// false = h3 entry nahi mili.
bool parseAltSvc(const std::string& value, std::uint16_t& port, std::uint32_t& maxAge);

} // namespace Http3
} // namespace nova
