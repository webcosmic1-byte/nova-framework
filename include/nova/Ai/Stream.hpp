#pragma once

// ============================================================
//  nova::Ai::StreamDelta + StreamAssembler
//
//  Har SSE chunk ko provider ke hisaab se ek chhote delta me badalna
//  aur phir saare deltas ko jod ke poora ChatResponse banana.
//
//  Usage (aisa hi Client ke andar hota hai):
//      nova::Ai::StreamAssembler assembler(nova::Ai::Provider::OpenAI);
//      assembler.add(nova::Ai::parseStreamDelta(provider, chunkJson));
//      std::string text = assembler.result().text;
// ============================================================

#include <string>
#include <vector>

#include <nova/Ai/Types.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  ToolCallDelta — streaming me tool call tukdon me aata hai
//  (pehle id+name, phir arguments ke tukde)
// ============================================================
struct ToolCallDelta {
    int index = 0;                     // ek hi response me tool call ka number
    std::string id;
    std::string name;
    std::string argumentsDelta;        // JSON text ka tukda
};

// ============================================================
//  StreamDelta — ek SSE chunk ka matlab
// ============================================================
struct StreamDelta {
    std::string text;                      // text ka tukda (khali ho sakta hai)
    std::string finishReason;
    std::string model;
    Usage usage;
    std::vector<ToolCallDelta> toolCallDeltas;
    bool done = false;                     // [DONE] mila
};

// ============================================================
//  StreamAssembler — deltas jod ke poora jawab
// ============================================================
class StreamAssembler {
public:
    explicit StreamAssembler(Provider provider = Provider::OpenAI);

    void add(const StreamDelta& delta);
    void reset();

    // ab tak joda hua jawab (text + tool calls + usage)
    ChatResponse result() const;
    std::string text() const;
    bool done() const { return done_; }

private:
    ChatResponse out_;
    std::vector<ToolCall> calls_;          // index ke hisaab se
    std::vector<bool> callStarted_;
    bool done_ = false;
};

} // namespace Ai
} // namespace nova
