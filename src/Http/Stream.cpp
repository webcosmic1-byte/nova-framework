// ============================================================
//  nova::Http::Stream — chunked encoding + SSE implementation
// ============================================================

#include <nova/Http/Stream.hpp>

#include <cstdio>
#include <utility>

namespace nova {
namespace Http {

namespace {

const char* kHexDigits = "0123456789abcdef";

std::string hexLength(std::size_t value)
{
    if (value == 0) return "0";
    std::string out;
    while (value > 0) {
        out.insert(out.begin(), kHexDigits[value & 0xFu]);
        value >>= 4;
    }
    return out;
}

} // namespace

// ============================================================
//  ChunkWriter
// ============================================================

ChunkWriter::ChunkWriter() : sink_(&own_) {}

ChunkWriter::ChunkWriter(std::string* sink) : sink_(sink != nullptr ? sink : &own_) {}

void ChunkWriter::write(const std::string& chunk)
{
    if (chunk.empty()) return;              // khali chunk = stream ka end, skip
    const std::string framed = Stream::chunk(chunk);
    (*sink_) += framed;
    ++chunks_;
    bytes_ += chunk.size();
    if (flush_) flush_(framed);             // live streaming: turant bahar bhej do
}

void ChunkWriter::writeRaw(const std::string& bytes)
{
    if (bytes.empty()) return;
    (*sink_) += bytes;
    ++chunks_;
    bytes_ += bytes.size();
    if (flush_) flush_(bytes);
}

void ChunkWriter::setFlush(FlushFn fn) { flush_ = std::move(fn); }

std::size_t ChunkWriter::chunkCount() const { return chunks_; }

std::size_t ChunkWriter::bytesWritten() const { return bytes_; }

bool ChunkWriter::empty() const { return chunks_ == 0; }

const std::string& ChunkWriter::buffer() const { return *sink_; }

// ============================================================
//  Stream
// ============================================================

std::string Stream::chunk(const std::string& data)
{
    if (data.empty()) return "";
    return hexLength(data.size()) + "\r\n" + data + "\r\n";
}

std::string Stream::last()
{
    return "0\r\n\r\n";
}

std::string Stream::encode(const std::vector<std::string>& chunks)
{
    std::string out;
    for (const auto& item : chunks) out += Stream::chunk(item);
    out += Stream::last();
    return out;
}

bool Stream::decode(const std::string& encoded, std::vector<std::string>& chunks)
{
    chunks.clear();
    std::size_t pos = 0;
    while (pos < encoded.size()) {
        const std::size_t lineEnd = encoded.find("\r\n", pos);
        if (lineEnd == std::string::npos) return false;
        const std::string sizeLine = encoded.substr(pos, lineEnd - pos);
        // size ke aage extension ho sakta hai (";ext=1") — ignore
        const std::string sizeHex = sizeLine.substr(0, sizeLine.find(';'));
        if (sizeHex.empty()) return false;
        std::size_t size = 0;
        // hex parse with overflow check: pehle 64-bit overflow se "ffffffffffffffec"
        // jaise size par pos wrap ho jata tha aur loop kabhi khatam nahi hota tha.
        const std::size_t kMaxChunk = 64u * 1024u * 1024u;   // 64 MB — isse bada chunk reject
        if (sizeHex.size() > 16) return false;               // 16 hex digits = 64-bit limit
        for (char c : sizeHex) {
            std::size_t digit = 0;
            if (c >= '0' && c <= '9') digit = static_cast<std::size_t>(c - '0');
            else if (c >= 'a' && c <= 'f') digit = static_cast<std::size_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') digit = static_cast<std::size_t>(c - 'A' + 10);
            else return false;
            if (size > (kMaxChunk >> 4)) return false;       // aage shift karne se pehle limit check
            size = (size << 4) | digit;
            if (size > kMaxChunk) return false;
        }
        pos = lineEnd + 2;
        if (size == 0) return true;                 // last chunk
        // overflow-safe: pehle remaining length check, phir pos badhao
        if (size > encoded.size() - pos) return false;
        if (encoded.size() - pos - size < 2) return false;
        chunks.push_back(encoded.substr(pos, size));
        pos += size;
        if (encoded.compare(pos, 2, "\r\n") != 0) return false;   // chunk ke baad CRLF hona chahiye
        pos += 2;
    }
    return false;
}

// ============================================================
//  Sse
// ============================================================

const char* Sse::contentType()
{
    return "text/event-stream";
}

std::string Sse::event(const std::string& data, const std::string& eventName, const std::string& id,
                       int retryMs)
{
    std::string out;
    if (!eventName.empty()) out += "event: " + eventName + "\n";
    if (!id.empty()) out += "id: " + id + "\n";
    if (retryMs > 0) out += "retry: " + std::to_string(retryMs) + "\n";
    // multi-line data -> har line ka apna "data:" (SSE me newline allowed nahi)
    std::size_t start = 0;
    while (true) {
        const std::size_t nl = data.find('\n', start);
        std::string line = (nl == std::string::npos) ? data.substr(start) : data.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out += "data: " + line + "\n";
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    out += "\n";                                // event khatam
    return out;
}

std::string Sse::comment(const std::string& text)
{
    std::string out;
    std::size_t start = 0;
    while (true) {
        const std::size_t nl = text.find('\n', start);
        const std::string line = (nl == std::string::npos) ? text.substr(start) : text.substr(start, nl - start);
        out += ": " + line + "\n";
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return out + "\n";
}

std::string Sse::retry(int milliseconds)
{
    if (milliseconds < 0) milliseconds = 0;
    return "retry: " + std::to_string(milliseconds) + "\n\n";
}

// ============================================================
//  Response ke streaming hooks (Response.hpp me declare)
// ============================================================

Response& Response::setChunked(ChunkCallback callback)
{
    chunkCallback_ = std::move(callback);
    return *this;
}

bool Response::isChunked() const
{
    return static_cast<bool>(chunkCallback_);
}

const Response::ChunkCallback& Response::chunkCallback() const
{
    return chunkCallback_;
}

Response& Response::setSseHeaders()
{
    setHeader("Content-Type", "text/event-stream");
    setHeader("Cache-Control", "no-cache");
    setHeader("X-Accel-Buffering", "no");
    setHeader("Connection", "keep-alive");
    return *this;
}

} // namespace Http
} // namespace nova
