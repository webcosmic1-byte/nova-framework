// ============================================================
//  src/Ai/Stream.cpp — streaming deltas ko poore jawab me jodna
// ============================================================

#include <nova/Ai/Stream.hpp>

namespace nova {
namespace Ai {

StreamAssembler::StreamAssembler(Provider provider)
{
    (void)provider;      // mapping abhi ProviderMapper karta hai; field rakha hai aage ke liye
}

void StreamAssembler::reset()
{
    out_ = ChatResponse();
    calls_.clear();
    callStarted_.clear();
    done_ = false;
}

void StreamAssembler::add(const StreamDelta& delta)
{
    if (!delta.model.empty()) out_.model = delta.model;
    if (!delta.finishReason.empty()) out_.finishReason = delta.finishReason;
    if (!delta.text.empty()) out_.text += delta.text;
    if (!delta.usage.empty()) out_.usage.add(delta.usage);
    if (delta.done) done_ = true;

    for (const ToolCallDelta& part : delta.toolCallDeltas) {
        const int index = part.index < 0 ? 0 : part.index;
        if (static_cast<std::size_t>(index) >= calls_.size()) {
            calls_.resize(static_cast<std::size_t>(index) + 1);
            callStarted_.resize(static_cast<std::size_t>(index) + 1, false);
        }
        ToolCall& call = calls_[static_cast<std::size_t>(index)];
        if (!part.id.empty()) call.id = part.id;
        if (!part.name.empty()) {
            // naam kabhi kabhi tukdon me aata hai (bahut kam providers) — jod do
            call.name += part.name;
        }
        call.arguments += part.argumentsDelta;
        callStarted_[static_cast<std::size_t>(index)] = true;
    }
}

std::string StreamAssembler::text() const
{
    return out_.text;
}

ChatResponse StreamAssembler::result() const
{
    ChatResponse out = out_;
    out.toolCalls.clear();
    for (std::size_t i = 0; i < calls_.size(); ++i) {
        if (i < callStarted_.size() && !callStarted_[i]) continue;
        if (calls_[i].name.empty() && calls_[i].arguments.empty()) continue;
        out.toolCalls.push_back(calls_[i]);
    }
    if (out.usage.totalTokens == 0) {
        out.usage.totalTokens = out.usage.promptTokens + out.usage.completionTokens;
    }
    return out;
}

} // namespace Ai
} // namespace nova
