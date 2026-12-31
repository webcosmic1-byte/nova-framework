// ============================================================
//  src/Ai/Sse.cpp — Server-Sent Events parsing
//  (line buffering, "data:" / "event:" / "id:" / "retry:", [DONE])
// ============================================================

#include <nova/Ai/Sse.hpp>

namespace nova {
namespace Ai {

void SseParser::feed(const char* data, std::size_t length)
{
    if (data == nullptr || length == 0) return;

    buffer_.append(data, length);

    std::size_t start = 0;
    while (true) {
        const std::size_t newline = buffer_.find('\n', start);
        if (newline == std::string::npos) break;

        std::string line = buffer_.substr(start, newline - start);
        // CRLF (Windows/ proxy) — aage ka '\r' hata do
        if (!line.empty() && line.back() == '\r') line.pop_back();
        handleLine(line);
        start = newline + 1;
    }
    buffer_.erase(0, start);
}

void SseParser::feed(const std::string& chunk)
{
    feed(chunk.data(), chunk.size());
}

void SseParser::finish()
{
    // last line bina newline ke padi ho to bhi usko line maano
    if (!buffer_.empty()) {
        std::string line = buffer_;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        buffer_.clear();
        handleLine(line);
    }
    dispatch();
}

void SseParser::handleLine(const std::string& line)
{
    // blank line -> event poora hua
    if (line.empty()) {
        dispatch();
        return;
    }

    // ":" se shuru = comment / heartbeat, ignore
    if (line.front() == ':') return;

    const std::size_t colon = line.find(':');
    std::string field;
    std::string value;
    if (colon == std::string::npos) {
        field = line;
    } else {
        field = line.substr(0, colon);
        value = line.substr(colon + 1);
        // spec: colon ke baad ek leading space optional hota hai
        if (!value.empty() && value.front() == ' ') value.erase(0, 1);
    }

    if (field == "data") {
        if (hasField_) current_.data += "\n";
        current_.data += value;
        hasField_ = true;
    } else if (field == "event") {
        current_.event = value;
    } else if (field == "id") {
        current_.id = value;
    } else if (field == "retry") {
        current_.retry = value;
    }
    // unknown field -> chup-chaap ignore
}

void SseParser::dispatch()
{
    if (!hasField_) return;

    SseEvent event = current_;
    if (event.data == "[DONE]") done_ = true;

    current_ = SseEvent();
    hasField_ = false;
    emit(event);
}

void SseParser::emit(const SseEvent& event)
{
    if (handler_) {
        handler_(event);
    } else {
        pending_.push_back(event);
    }
}

std::vector<SseEvent> SseParser::takeEvents()
{
    std::vector<SseEvent> out;
    out.swap(pending_);
    return out;
}

void SseParser::reset()
{
    buffer_.clear();
    current_ = SseEvent();
    hasField_ = false;
    done_ = false;
    pending_.clear();
}

std::vector<SseEvent> SseParser::parseAll(const std::string& body)
{
    SseParser parser;
    parser.feed(body);
    parser.finish();
    return parser.takeEvents();
}

} // namespace Ai
} // namespace nova
