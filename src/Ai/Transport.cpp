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
//  Kai transports (aur HttpTransport bhi, kyunki nova::Http::Client ka
//  streaming download sirf GET par hai) streaming ko ek hi chunk me
//  bhej dete hain. SSE parser ke liye ye bilkul theek hai — events
//  tab bhi ek-ek karke nikalte hain.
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

TransportResponse HttpTransport::send(const TransportRequest& request)
{
    TransportResponse out;
    if (request.url.empty()) {
        out.error = "empty url";
        return out;
    }

    Http::Client client("");             // full URL khud dete hain
    client.timeout(request.timeoutSeconds > 0 ? request.timeoutSeconds : 60);
    client.connectTimeout(std::min(request.timeoutSeconds > 0 ? request.timeoutSeconds : 60, 10));
    client.verifyTls(verifyTls_);
    client.retry(0);                     // retry AiClient karta hai (backoff ke saath)
    client.keepAlive(false);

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

} // namespace Ai
} // namespace nova
