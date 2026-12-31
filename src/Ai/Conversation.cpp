// ============================================================
//  src/Ai/Conversation.cpp — chat history ka manager
// ============================================================

#include <nova/Ai/Conversation.hpp>

namespace nova {
namespace Ai {

Conversation::Conversation(const std::string& systemPrompt) : system_(systemPrompt) {}

// ============================================================
//  system prompt
// ============================================================

Conversation& Conversation::setSystem(const std::string& prompt)
{
    system_ = prompt;
    return *this;
}

Conversation& Conversation::clearSystem()
{
    system_.clear();
    return *this;
}

// ============================================================
//  turns
// ============================================================

Conversation& Conversation::add(const Message& message)
{
    // system message ko alag rakhte hain, warna wo history me kahin beech me
    // ghus jaata hai aur provider use utha hi nahi paate
    if (message.role == Role::System) {
        if (system_.empty()) system_ = message.content;
        else system_ += "\n\n" + message.content;
        return *this;
    }
    messages_.push_back(message);
    return *this;
}

Conversation& Conversation::addUser(const std::string& content)
{
    return add(Message::user(content));
}

Conversation& Conversation::addAssistant(const std::string& content)
{
    return add(Message::assistant(content));
}

Conversation& Conversation::addAssistantToolCalls(const std::vector<ToolCall>& calls,
                                                  const std::string& content)
{
    return add(Message::assistantCalls(calls, content));
}

Conversation& Conversation::addToolResult(const std::string& toolCallId, const std::string& content,
                                          const std::string& name)
{
    return add(Message::tool(toolCallId, content, name));
}

Conversation& Conversation::addResponse(const ChatResponse& response)
{
    if (response.hasToolCalls()) {
        return add(Message::assistantCalls(response.toolCalls, response.text));
    }
    return add(Message::assistant(response.text));
}

// ============================================================
//  request ke liye
// ============================================================

std::vector<Message> Conversation::requestMessages() const
{
    std::vector<Message> out;
    out.reserve(messages_.size() + 1);
    if (!system_.empty()) out.push_back(Message::system(system_));
    for (const Message& message : messages_) out.push_back(message);
    return out;
}

ChatRequest Conversation::toRequest(const std::string& model) const
{
    ChatRequest request;
    request.model = model;
    request.withMessages(requestMessages());
    return request;
}

// ============================================================
//  token budget
// ============================================================

std::size_t Conversation::estimateTokens(const std::string& text)
{
    // 4 characters ~ 1 token — angrezi ke liye theek, Hindi me thoda kam aata hai
    return (text.size() + 3) / 4;
}

std::size_t Conversation::messageTokens(const Message& message)
{
    std::size_t total = 4 + estimateTokens(message.content);   // 4 = role/formatting overhead
    for (const ToolCall& call : message.toolCalls) {
        total += 4 + estimateTokens(call.name) + estimateTokens(call.arguments);
    }
    if (!message.toolCallId.empty()) total += 2 + estimateTokens(message.toolCallId);
    return total;
}

std::size_t Conversation::approximateTokens() const
{
    std::size_t total = system_.empty() ? 0 : 4 + estimateTokens(system_);
    for (const Message& message : messages_) total += messageTokens(message);
    return total;
}

Conversation& Conversation::trim(std::size_t maxMessages, std::size_t maxTokens)
{
    const auto tooBig = [&]() {
        if (maxMessages > 0 && messages_.size() > maxMessages) return true;
        if (maxTokens > 0 && approximateTokens() > maxTokens) return true;
        return false;
    };

    while (tooBig() && !messages_.empty()) {
        messages_.erase(messages_.begin());
        // jis assistant message ke tool calls kaat diye, unke tool results bhi
        // bina maalik ke pade reh jaate hain -> unhe bhi hata do
        while (!messages_.empty() && messages_.front().role == Role::Tool) {
            messages_.erase(messages_.begin());
        }
    }
    return *this;
}

// ============================================================
//  clear
// ============================================================

Conversation& Conversation::clear()
{
    system_.clear();
    messages_.clear();
    return *this;
}

Conversation& Conversation::clearTurns()
{
    messages_.clear();
    return *this;
}

// ============================================================
//  JSON
// ============================================================

Json Conversation::toJson() const
{
    Json out = Json::object();
    out["system"] = system_;

    Json list = Json::array();
    for (const Message& message : messages_) list.pushBack(message.toJson());
    out["messages"] = list;
    return out;
}

std::string Conversation::dump() const
{
    return toJson().dump();
}

Conversation Conversation::fromJson(const Json& json)
{
    Conversation out;
    if (!json.isObject()) return out;

    const Json system = json.value("system", Json(""));
    if (system.isString()) out.system_ = system.asString();

    const Json list = json.value("messages", Json::array());
    if (list.isArray()) {
        for (const Json& item : list) {
            if (!item.isObject()) continue;
            out.messages_.push_back(Message::fromJson(item));
        }
    }
    return out;
}

Conversation Conversation::parse(const std::string& jsonText)
{
    Json json;
    if (!Json::tryParse(jsonText, json)) {
        throw AiError("Conversation::parse: JSON theek nahi hai");
    }
    return fromJson(json);
}

} // namespace Ai
} // namespace nova
