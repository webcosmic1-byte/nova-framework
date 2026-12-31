#pragma once

// ============================================================
//  nova::Http::Stream — chunked responses + Server-Sent Events
//
//  Handler ke andar body tukdon me likho:
//      res.setChunked([](nova::Http::ChunkWriter& out) {
//          out.write("pehla tukda");
//          out.write("dusra tukda");
//      });
//  Server ise `Transfer-Encoding: chunked` ke saath bhejta hai
//  (har tukda: "<hex-len>\r\n<data>\r\n", ant me "0\r\n\r\n").
//
//  SSE:
//      res.setSseHeaders();
//      res.setChunked([](nova::Http::ChunkWriter& out) {
//          out.writeRaw(nova::Http::Sse::event("hello", "greet", "1"));
//      });
// ============================================================

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <nova/Http/Response.hpp>

namespace nova {
namespace Http {

// ============================================================
//  ChunkWriter — chunked body ka sink
// ============================================================
class ChunkWriter {
public:
    ChunkWriter();                              // apna internal buffer
    explicit ChunkWriter(std::string* sink);    // bahar ke buffer me likho

    // ek chunk — chunked framing ke saath ("<hex>\r\n<data>\r\n")
    void write(const std::string& chunk);
    // bina framing (SSE line, header... — framing nahi chahiye aise data ke liye)
    void writeRaw(const std::string& bytes);

    std::size_t chunkCount() const;
    std::size_t bytesWritten() const;
    bool empty() const;
    const std::string& buffer() const;

    // live streaming: har write ke turant baad ye callback milega (socket par
    // bhejne ke liye). Server isi se chunk ko turant wire par daal deta hai,
    // warna poora body handler khatam hone tak ruka rehta tha.
    using FlushFn = std::function<void(const std::string&)>;
    void setFlush(FlushFn fn);

private:
    std::string own_;
    std::string* sink_ = nullptr;
    std::size_t chunks_ = 0;
    std::size_t bytes_ = 0;
    FlushFn flush_;
};

// ============================================================
//  Stream — chunked transfer-encoding helpers
// ============================================================
class Stream {
public:
    static std::string chunk(const std::string& data);            // "<hex>\r\n<data>\r\n"
    static std::string last();                                    // "0\r\n\r\n"
    static std::string encode(const std::vector<std::string>& chunks);
    // chunked body decode (tests / debugging ke liye). false = malformed
    static bool decode(const std::string& encoded, std::vector<std::string>& chunks);
};

// ============================================================
//  Sse — Server-Sent Events text format (RFC 8895 / WHATWG)
// ============================================================
class Sse {
public:
    static const char* contentType();                             // "text/event-stream"
    // ek event ka poora text: data lines + optional event/id/retry, ant me blank line
    static std::string event(const std::string& data, const std::string& eventName = "",
                             const std::string& id = "", int retryMs = 0);
    static std::string comment(const std::string& text);          // ": text\n\n"
    static std::string retry(int milliseconds);                   // "retry: 3000\n\n"
};

} // namespace Http
} // namespace nova
