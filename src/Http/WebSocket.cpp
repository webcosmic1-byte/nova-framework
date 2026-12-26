// ============================================================
//  nova::WebSocket — implementation (RFC 6455)
// ============================================================

#include <nova/Http/WebSocket.hpp>

#include <cstring>

#include "WebSocketInternal.hpp"

namespace nova {

namespace {

// ---- SHA-1 (RFC 3174) — accept key ke liye ----

std::uint32_t rotl32(std::uint32_t x, int c)
{
    return (x << c) | (x >> (32 - c));
}

void sha1(const std::uint8_t* data, std::size_t len, std::uint8_t out[20])
{
    std::uint32_t h[5] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u};

    std::size_t newLen = ((len + 8) / 64 + 1) * 64;
    std::string msg(newLen, '\0');
    if (len > 0) std::memcpy(&msg[0], data, len);
    msg[len] = static_cast<char>(0x80);
    const std::uint64_t bitLen = static_cast<std::uint64_t>(len) * 8u;
    for (int i = 0; i < 8; ++i) {
        msg[newLen - 1 - static_cast<std::size_t>(i)] =
            static_cast<char>((bitLen >> (8 * i)) & 0xFFu);
    }

    for (std::size_t chunk = 0; chunk < newLen; chunk += 64) {
        std::uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            const std::size_t p = chunk + static_cast<std::size_t>(i) * 4;
            w[i] = (static_cast<std::uint32_t>(static_cast<unsigned char>(msg[p])) << 24)
                 | (static_cast<std::uint32_t>(static_cast<unsigned char>(msg[p + 1])) << 16)
                 | (static_cast<std::uint32_t>(static_cast<unsigned char>(msg[p + 2])) << 8)
                 | static_cast<std::uint32_t>(static_cast<unsigned char>(msg[p + 3]));
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            std::uint32_t f, k;
            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5a827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ed9eba1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8f1bbcdcu;
            } else {
                f = b ^ c ^ d;
                k = 0xca62c1d6u;
            }
            const std::uint32_t temp = rotl32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30);
            b = a;
            a = temp;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }

    for (int i = 0; i < 5; ++i) {
        out[i * 4 + 0] = static_cast<std::uint8_t>((h[i] >> 24) & 0xFFu);
        out[i * 4 + 1] = static_cast<std::uint8_t>((h[i] >> 16) & 0xFFu);
        out[i * 4 + 2] = static_cast<std::uint8_t>((h[i] >> 8) & 0xFFu);
        out[i * 4 + 3] = static_cast<std::uint8_t>(h[i] & 0xFFu);
    }
}

std::string base64Encode(const std::uint8_t* data, std::size_t len)
{
    static const char* kBase64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    std::size_t i = 0;
    while (i + 2 < len) {
        const std::uint32_t v = (static_cast<std::uint32_t>(data[i]) << 16)
                              | (static_cast<std::uint32_t>(data[i + 1]) << 8)
                              | static_cast<std::uint32_t>(data[i + 2]);
        out += kBase64[(v >> 18) & 0x3F];
        out += kBase64[(v >> 12) & 0x3F];
        out += kBase64[(v >> 6) & 0x3F];
        out += kBase64[v & 0x3F];
        i += 3;
    }
    if (i < len) {
        std::uint32_t v = static_cast<std::uint32_t>(data[i]) << 16;
        if (i + 1 < len) v |= static_cast<std::uint32_t>(data[i + 1]) << 8;
        out += kBase64[(v >> 18) & 0x3F];
        out += kBase64[(v >> 12) & 0x3F];
        out += (i + 1 < len) ? kBase64[(v >> 6) & 0x3F] : '=';
        out += '=';
    }
    return out;
}

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool headerHasToken(const std::string& value, const std::string& token)
{
    const std::string hay = lowerCopy(value);
    const std::string needle = lowerCopy(token);
    std::size_t pos = 0;
    while ((pos = hay.find(needle, pos)) != std::string::npos) {
        const std::size_t end = pos + needle.size();
        const bool leftOk = (pos == 0) || (hay[pos - 1] == ',' || hay[pos - 1] == ' ' || hay[pos - 1] == '\t');
        const bool rightOk = (end >= hay.size()) ||
                             (hay[end] == ',' || hay[end] == ' ' || hay[end] == '\t' || hay[end] == ';');
        if (leftOk && rightOk) return true;
        pos = end;
    }
    return false;
}

} // namespace

// ============================================================
//  WebSocket — protocol helpers
// ============================================================

const char* WebSocket::guid()
{
    return "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
}

bool WebSocket::isUpgradeRequest(const Http::Request& request)
{
    const std::string upgrade = lowerCopy(request.header("Upgrade"));
    if (upgrade.find("websocket") == std::string::npos) return false;
    if (!headerHasToken(request.header("Connection"), "upgrade")) return false;
    if (request.header("Sec-WebSocket-Key").empty()) return false;
    return true;
}

std::string WebSocket::acceptKey(const std::string& key)
{
    std::string text = key;
    text += guid();
    std::uint8_t digest[20];
    sha1(reinterpret_cast<const std::uint8_t*>(text.data()), text.size(), digest);
    return base64Encode(digest, 20);
}

std::string WebSocket::buildFrame(WebSocketOpcode opcode, const std::string& payload,
                                  bool fin, bool mask)
{
    std::string out;
    out.reserve(payload.size() + 14);

    out.push_back(static_cast<char>((fin ? 0x80 : 0x00) | (static_cast<std::uint8_t>(opcode) & 0x0F)));

    const std::size_t len = payload.size();
    std::uint8_t lenByte = mask ? 0x80 : 0x00;
    if (len < 126) {
        out.push_back(static_cast<char>(lenByte | static_cast<std::uint8_t>(len)));
    } else if (len <= 0xFFFF) {
        out.push_back(static_cast<char>(lenByte | 126));
        out.push_back(static_cast<char>((len >> 8) & 0xFF));
        out.push_back(static_cast<char>(len & 0xFF));
    } else {
        out.push_back(static_cast<char>(lenByte | 127));
        for (int i = 7; i >= 0; --i) {
            out.push_back(static_cast<char>((static_cast<std::uint64_t>(len) >> (8 * i)) & 0xFF));
        }
    }

    if (mask) {
        const std::uint8_t maskKey[4] = {0x37, 0xFA, 0x21, 0x3D};
        out.append(reinterpret_cast<const char*>(maskKey), 4);
        for (std::size_t i = 0; i < payload.size(); ++i) {
            out.push_back(static_cast<char>(static_cast<std::uint8_t>(payload[i]) ^ maskKey[i % 4]));
        }
    } else {
        out += payload;
    }
    return out;
}

bool WebSocket::parseFrame(const std::string& buffer, WebSocketFrame& out, std::size_t& consumed)
{
    consumed = 0;
    if (buffer.size() < 2) return false;

    const std::uint8_t b0 = static_cast<std::uint8_t>(buffer[0]);
    const std::uint8_t b1 = static_cast<std::uint8_t>(buffer[1]);

    WebSocketFrame frame;
    frame.fin = (b0 & 0x80) != 0;
    frame.opcode = static_cast<WebSocketOpcode>(b0 & 0x0F);
    frame.masked = (b1 & 0x80) != 0;

    std::uint64_t payloadLen = static_cast<std::uint64_t>(b1 & 0x7F);
    std::size_t pos = 2;

    if (payloadLen == 126) {
        if (buffer.size() < pos + 2) return false;
        payloadLen = (static_cast<std::uint64_t>(static_cast<std::uint8_t>(buffer[pos])) << 8)
                   | static_cast<std::uint64_t>(static_cast<std::uint8_t>(buffer[pos + 1]));
        pos += 2;
    } else if (payloadLen == 127) {
        if (buffer.size() < pos + 8) return false;
        payloadLen = 0;
        for (int i = 0; i < 8; ++i) {
            payloadLen = (payloadLen << 8) | static_cast<std::uint64_t>(static_cast<std::uint8_t>(buffer[pos + static_cast<std::size_t>(i)]));
        }
        pos += 8;
    }

    std::uint8_t maskKey[4] = {0, 0, 0, 0};
    if (frame.masked) {
        if (buffer.size() < pos + 4) return false;
        for (int i = 0; i < 4; ++i) maskKey[i] = static_cast<std::uint8_t>(buffer[pos + static_cast<std::size_t>(i)]);
        pos += 4;
    }

    if (payloadLen > (static_cast<std::uint64_t>(buffer.size()) - pos)) return false;   // incomplete

    frame.payload.assign(buffer, pos, static_cast<std::size_t>(payloadLen));
    if (frame.masked) {
        for (std::size_t i = 0; i < frame.payload.size(); ++i) {
            frame.payload[i] = static_cast<char>(static_cast<std::uint8_t>(frame.payload[i]) ^ maskKey[i % 4]);
        }
    }

    consumed = pos + static_cast<std::size_t>(payloadLen);
    out = std::move(frame);
    return true;
}

// ============================================================
//  WebSocketConnection
// ============================================================

WebSocketConnection::WebSocketConnection() = default;
WebSocketConnection::WebSocketConnection(std::shared_ptr<Impl> impl) : impl_(std::move(impl)) {}
WebSocketConnection::~WebSocketConnection() = default;

bool WebSocketConnection::valid() const
{
    return impl_ != nullptr;
}

bool WebSocketConnection::isOpen() const
{
    return impl_ && impl_->open.load();
}

const std::string& WebSocketConnection::path() const
{
    static const std::string empty;
    return impl_ ? impl_->path : empty;
}

const Http::Request& WebSocketConnection::request() const
{
    static const Http::Request empty;
    return impl_ ? impl_->request : empty;
}

std::uint64_t WebSocketConnection::id() const
{
    return impl_ ? impl_->id : 0;
}

namespace {

bool sendRaw(const std::shared_ptr<WebSocketConnection::Impl>& impl, const std::string& bytes)
{
    if (!impl || !impl->writer) return false;
    if (!impl->open.load()) return false;
    std::lock_guard<std::mutex> lock(impl->sendMutex);
    return impl->writer(bytes);
}

} // namespace

bool WebSocketConnection::sendText(const std::string& text)
{
    return sendRaw(impl_, WebSocket::buildFrame(WebSocketOpcode::Text, text));
}

bool WebSocketConnection::sendBinary(const std::string& data)
{
    return sendRaw(impl_, WebSocket::buildFrame(WebSocketOpcode::Binary, data));
}

bool WebSocketConnection::sendPing(const std::string& data)
{
    return sendRaw(impl_, WebSocket::buildFrame(WebSocketOpcode::Ping, data));
}

bool WebSocketConnection::sendPong(const std::string& data)
{
    return sendRaw(impl_, WebSocket::buildFrame(WebSocketOpcode::Pong, data));
}

bool WebSocketConnection::close(int code, const std::string& reason)
{
    if (!impl_ || !impl_->open.load()) return false;
    std::string payload;
    payload.push_back(static_cast<char>((code >> 8) & 0xFF));
    payload.push_back(static_cast<char>(code & 0xFF));
    payload += reason;
    const bool ok = sendRaw(impl_, WebSocket::buildFrame(WebSocketOpcode::Close, payload));
    impl_->open.store(false);
    if (impl_->closer) impl_->closer();
    return ok;
}

} // namespace nova
