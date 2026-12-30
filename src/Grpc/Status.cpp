#include <nova/Grpc/Status.hpp>

#include <cctype>
#include <cstdio>

namespace nova {
namespace Grpc {

namespace {

const char* const kCodeNames[] = {
    "OK",
    "CANCELLED",
    "UNKNOWN",
    "INVALID_ARGUMENT",
    "DEADLINE_EXCEEDED",
    "NOT_FOUND",
    "ALREADY_EXISTS",
    "PERMISSION_DENIED",
    "RESOURCE_EXHAUSTED",
    "FAILED_PRECONDITION",
    "ABORTED",
    "OUT_OF_RANGE",
    "UNIMPLEMENTED",
    "INTERNAL",
    "UNAVAILABLE",
    "DATA_LOSS",
    "UNAUTHENTICATED"
};

// "not_found" / "NotFound" / "NOT-FOUND" -> "NOTFOUND"
std::string normalizedCodeName(const std::string& name)
{
    std::string out;
    out.reserve(name.size());
    for (const char c : name) {
        if (c == '_' || c == '-' || c == ' ' || c == '.') continue;
        out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    return out;
}

// Metadata me key ko case-insensitive dhoondo (HTTP/2 lowercase hi bhejta hai,
// par trailer test me uppercase bhi aa sakta hai).
bool lookupHeader(const Metadata& metadata, const std::string& key, std::string& out)
{
    for (const auto& kv : metadata) {
        if (kv.first.size() != key.size()) continue;
        bool same = true;
        for (std::size_t i = 0; i < key.size(); ++i) {
            const unsigned char a = static_cast<unsigned char>(kv.first[i]);
            const unsigned char b = static_cast<unsigned char>(key[i]);
            if (std::tolower(a) != std::tolower(b)) {
                same = false;
                break;
            }
        }
        if (same) {
            out = kv.second;
            return true;
        }
    }
    return false;
}

int hexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

const char* codeName(Code code)
{
    const int value = static_cast<int>(code);
    if (value < 0 || value > kLastStatusCode) return "UNKNOWN";
    return kCodeNames[value];
}

bool codeFromValue(int value, Code& out)
{
    if (value < 0 || value > kLastStatusCode) return false;
    out = static_cast<Code>(value);
    return true;
}

bool codeFromName(const std::string& name, Code& out)
{
    const std::string want = normalizedCodeName(name);
    if (want.empty()) return false;
    for (int i = 0; i <= kLastStatusCode; ++i) {
        if (want == normalizedCodeName(kCodeNames[i])) {
            out = static_cast<Code>(i);
            return true;
        }
    }
    return false;
}

std::string percentEncode(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    static const char* const kHex = "0123456789ABCDEF";
    for (const char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u >= 0x20 && u <= 0x7E && u != '%') {
            out.push_back(c);
            continue;
        }
        out.push_back('%');
        out.push_back(kHex[(u >> 4) & 0x0F]);
        out.push_back(kHex[u & 0x0F]);
    }
    return out;
}

std::string percentDecode(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '%' || i + 2 >= text.size()) {
            out.push_back(text[i]);   // '%' ke baad 2 hex nahi -> jaisa hai waisa
            continue;
        }
        const int hi = hexValue(text[i + 1]);
        const int lo = hexValue(text[i + 2]);
        if (hi < 0 || lo < 0) {
            out.push_back(text[i]);
            continue;
        }
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
    }
    return out;
}

Status::Status(Code code, const std::string& message) : code_(code), message_(message) {}

Status Status::success()
{
    return Status();
}

Status Status::error(Code code, const std::string& message)
{
    return Status(code, message);
}

std::string Status::toString() const
{
    const std::string n = name();
    if (message_.empty()) return n;
    return n + ": " + message_;
}

Metadata Status::toTrailers() const
{
    Metadata trailers;
    trailers["grpc-status"] = std::to_string(codeValue());
    if (!message_.empty()) trailers["grpc-message"] = percentEncode(message_);
    return trailers;
}

Status Status::fromTrailers(const Metadata& trailers)
{
    std::string value;
    if (!lookupHeader(trailers, "grpc-status", value)) {
        return Status(Code::Unknown, "missing grpc-status");
    }
    int number = 0;
    bool digits = !value.empty();
    for (const char c : value) {
        if (c < '0' || c > '9') {
            digits = false;
            break;
        }
        number = number * 10 + (c - '0');
    }
    Code code = Code::Unknown;
    if (!digits || !codeFromValue(number, code)) {
        return Status(Code::Unknown, "bad grpc-status: " + value);
    }
    std::string message;
    if (lookupHeader(trailers, "grpc-message", message)) message = percentDecode(message);
    return Status(code, message);
}

} // namespace Grpc
} // namespace nova
