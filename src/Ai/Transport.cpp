// ============================================================
//  src/Ai/Transport.cpp — network layer
//
//  HttpTransport nova::Http::Client (cpp-httplib) ke upar baitha hai.
//  cpp-httplib ka koi header yahan se bahar nahi jaata (PRIVATE rehta hai).
// ============================================================

#include <nova/Ai/Transport.hpp>

#include <algorithm>
#include <cctype>

#include <nova/Http/Client.hpp>

namespace nova {
namespace Ai {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return out;
}

} // namespace

std::string TransportRequest::header(const std::string& name, const std::string& defaultValue) const
{
    const std::string wanted = lowerCopy(name);
    for (const auto& item : headers) {
        if (lowerCopy(item.first) == wanted) return item.second;
    }
    return defaultValue;
}

std::string TransportResponse::header(const std::string& name, const std::string& defaultValue) const
{
    const std::string wanted = lowerCopy(name);
    for (const auto& item : headers) {
        if (lowerCopy(item.first) == wanted) return item.second;
    }
    return defaultValue;
}

// ============================================================
//  Transport::sendStream — default: poora body ek hi tukde ki tarah
//
//  Ye sirf un transports ke liye hai jinke paas asli streaming nahi hai.
//  HttpTransport POST ke liye apna sendStream() use karta hai (Http::
//  Client::postStream) — wahan deltas aate-aate hi milte hain.
//  SSE parser ke liye ek hi chunk bhi theek hai — events tab bhi ek-ek
//  karke nikalte hain, bas der se.
// ============================================================

TransportResponse Transport::sendStream(const TransportRequest& request, const ChunkSink& sink)
{
    TransportResponse response = send(request);
    if (response.ok() && sink && !response.body.empty()) {
        sink(response.body.data(), response.body.size());
    }
    return response;
}

// ============================================================
//  HttpTransport
// ============================================================

namespace {

// send() aur sendStream() dono ke liye ek hi tarah ka client setup
void configureClient(Http::Client& client, const TransportRequest& request, bool verifyTls)
{
    const int timeout = request.timeoutSeconds > 0 ? request.timeoutSeconds : 60;
    client.timeout(timeout);
    client.connectTimeout(std::min(timeout, 10));
    client.verifyTls(verifyTls);
    client.retry(0);                     // retry AiClient karta hai (backoff ke saath)
    client.keepAlive(false);
}

} // namespace

TransportResponse HttpTransport::send(const TransportRequest& request)
{
    TransportResponse out;
    if (request.url.empty()) {
        out.error = "empty url";
        return out;
    }

    Http::Client client("");             // full URL khud dete hain
    configureClient(client, request, verifyTls_);

    std::string contentType = "application/json";
    for (const auto& item : request.headers) {
        if (lowerCopy(item.first) == "content-type") {
            contentType = item.second;
            continue;                    // Client ise khud bhejta hai
        }
        client.withHeader(item.first, item.second);
    }

    const Http::ClientResponse response =
        client.request(request.method, request.url, request.body, contentType);

    out.status = response.status();
    out.body = response.body();
    out.error = response.error();
    out.headers = response.headers();
    return out;
}

// ============================================================
//  HttpTransport::sendStream — POST par asli streaming
//
//  Pehle ye bhi Transport ke default par girta tha (poora body ek hi
//  tukde me), isliye SSE ke deltas jawab poora aane tak rukte the.
//  Ab POST Http::Client::postStream() se jaata hai — chunk jaise aata
//  hai waise hi sink me. GET/HEAD wagairah ke liye purana fallback.
// ============================================================

TransportResponse HttpTransport::sendStream(const TransportRequest& request, const ChunkSink& sink)
{
    if (lowerCopy(request.method) != "post" || request.url.empty()) {
        return Transport::sendStream(request, sink);   // purana raasta (ek hi chunk)
    }

    TransportResponse out;

    Http::Client client("");             // full URL khud dete hain
    configureClient(client, request, verifyTls_);

    // headers is baar poore hi postStream() ko dete hain (Content-Type bhi isi me)
    std::map<std::string, std::string> headers;
    for (const auto& item : request.headers) {
        if (lowerCopy(item.first) == "content-type") continue;   // alag se bhejte hain
        headers[item.first] = item.second;
    }
    std::string contentType = "application/json";
    for (const auto& item : request.headers) {
        if (lowerCopy(item.first) == "content-type") contentType = item.second;
    }
    headers["Content-Type"] = contentType;

    const Http::ClientResponse response =
        client.postStream(request.url, request.body, headers, sink);

    out.status = response.status();
    out.body = response.body();
    out.error = response.error();
    out.headers = response.headers();
    return out;
}

} // namespace Ai
} // namespace nova
