#pragma once

// ============================================================
//  nova::Ai::Conversation — chat history / conversation manager
//
//  System prompt alag rehta hai, baaki turns messages_ me. Request
//  bhejne se pehle requestMessages() system ko sabse aage laga deta hai.
//
//  Usage:
//      nova::Ai::Conversation chat("tum Hindi me jawab do");
//      chat.addUser("2+2?");
//      nova::Ai::ChatResponse res = ai.chat(chat.toRequest());
//      chat.addResponse(res);                 // assistant ka jawab jud gaya
//
//      chat.trim(20, 4000);                   // 20 messages / ~4000 tokens budget
//      std::string json = chat.dump();        // save
//      nova::Ai::Conversation back = nova::Ai::Conversation::parse(json);
//
//  Token count approximate hai (4 characters ~ 1 token) — asli tokenizer
//  provider ka hota hai, ye sirf budget ke liye hai.
// ============================================================

#include <cstddef>
#include <string>
#include <vector>

#include <nova/Ai/Types.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

class Conversation {
public:
    Conversation() = default;
    explicit Conversation(const std::string& systemPrompt);

    // ---- system prompt ----
    Conversation& setSystem(const std::string& prompt);
    const std::string& systemPrompt() const { return system_; }
    Conversation& clearSystem();

    // ---- turns ----
    Conversation& add(const Message& message);
    Conversation& addUser(const std::string& content);
    Conversation& addAssistant(const std::string& content);
    Conversation& addAssistantToolCalls(const std::vector<ToolCall>& calls,
                                        const std::string& content = "");
    Conversation& addToolResult(const std::string& toolCallId, const std::string& content,
                                const std::string& name = "");
    Conversation& addResponse(const ChatResponse& response);      // text + tool calls dono

    const std::vector<Message>& messages() const { return messages_; }
    std::size_t messageCount() const { return messages_.size(); }
    bool empty() const { return messages_.empty(); }

    // system + saare turns (jo request me jaate hain)
    std::vector<Message> requestMessages() const;
    ChatRequest toRequest(const std::string& model = "") const;

    // ---- budget ----
    std::size_t approximateTokens() const;
    // purane messages kaato: maxMessages / maxTokens (0 = wo limit nahi).
    // System prompt kabhi nahi katta; tool result ka orphan tukda bhi saath jaata hai.
    Conversation& trim(std::size_t maxMessages, std::size_t maxTokens = 0);

    // ---- clear ----
    Conversation& clear();          // sab kuch
    Conversation& clearTurns();     // system rehne do

    // ---- JSON ----
    Json toJson() const;
    std::string dump() const;
    static Conversation fromJson(const Json& json);
    static Conversation parse(const std::string& jsonText);

    // ek message ke tokens ka andaza (4 chars ~ 1 token + thoda overhead)
    static std::size_t estimateTokens(const std::string& text);
    static std::size_t messageTokens(const Message& message);

private:
    std::string system_;
    std::vector<Message> messages_;
};

} // namespace Ai
} // namespace nova
