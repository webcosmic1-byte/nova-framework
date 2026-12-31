#pragma once

// ============================================================
//  nova::Ai::SseParser — Server-Sent Events ka line parser
//
//  AI providers streaming me `text/event-stream` bhejte hain:
//
//      data: {"choices":[{"delta":{"content":"Hel"}}]}
//
//      data: {"choices":[{"delta":{"content":"lo"}}]}
//
//      data: [DONE]
//
//  Parser tukdon me feed hota hai (network se jo bhi chunk aaya), line
//  tootti hai to aadha line buffer me reh jaata hai — poora event tab hi
//  fire hota hai jab blank line aaye.
//
//  Usage:
//      nova::Ai::SseParser parser;
//      parser.setOnEvent([](const nova::Ai::SseEvent& ev) {
//          if (ev.data == "[DONE]") return;
//          // ev.data = ek JSON chunk
//      });
//      parser.feed(chunk, chunkLen);     // jitna bhi aaye
//      parser.finish();                  // ant me buffer flush
//
//  Poora body ek saath parse karna ho:
//      auto events = nova::Ai::SseParser::parseAll(body);
// ============================================================

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace nova {
namespace Ai {

// ============================================================
//  SseEvent — ek poora event (blank line par complete hota hai)
// ============================================================
struct SseEvent {
    std::string event;     // "event:" line (khali = default "message")
    std::string data;      // saari "data:" lines, "\n" se judi
    std::string id;        // "id:" line
    std::string retry;     // "retry:" line

    bool isDone() const { return data == "[DONE]"; }
};

class SseParser {
public:
    using EventHandler = std::function<void(const SseEvent&)>;

    SseParser() = default;

    // bytes feed karo — jo bhi tukda aaya ho
    void feed(const char* data, std::size_t length);
    void feed(const std::string& chunk);

    // stream khatam: aadha pada event (agar data hai) fire kar do
    void finish();

    // [DONE] mila? (callback se pehle bhi pata chalta hai)
    bool done() const { return done_; }

    // callback ki jagah: jo events ab tak bane wo uthao (khaali kar deta hai)
    std::vector<SseEvent> takeEvents();
    std::size_t pendingCount() const { return pending_.size(); }

    void setOnEvent(EventHandler handler) { handler_ = std::move(handler); }
    void reset();

    // ek poore body ko parse karo (tests, non-incremental use)
    static std::vector<SseEvent> parseAll(const std::string& body);

private:
    void handleLine(const std::string& line);
    void dispatch();
    void emit(const SseEvent& event);

    std::string buffer_;              // aadhi line
    SseEvent current_;
    bool hasField_ = false;
    bool done_ = false;
    std::vector<SseEvent> pending_;
    EventHandler handler_;
};

} // namespace Ai
} // namespace nova
