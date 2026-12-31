#pragma once

// ============================================================
//  nova::Ai::ProviderMapper — provider ke hisaab se request/response mapping
//
//  Ek hi ChatRequest ko OpenAI / Anthropic / Gemini ke apne shape me
//  badalta hai, aur unka jawab wapas ek hi ChatResponse me laata hai.
//  Client isi ko use karta hai, isliye user ko provider ke fields se
//  khelna nahi padta.
//
//  Naya provider jodna ho to bas yahi ek jagah chhedni padti hai.
// ============================================================

#include <map>
#include <string>
#include <vector>

#include <nova/Ai/Stream.hpp>
#include <nova/Ai/Types.hpp>

namespace nova {
namespace Ai {

struct ProviderMapper {
    // ---- endpoints (base URL ke aage ka path) ----
    static std::string chatPath(Provider provider, const std::string& model);
    static std::string streamChatPath(Provider provider, const std::string& model);
    static std::string completionsPath(Provider provider);      // legacy /completions (sirf OpenAI)
    static std::string modelsPath(Provider provider);

    // ---- request body ----
    static Json buildChatBody(Provider provider, const ChatRequest& request,
                              const std::string& model);
    static Json buildCompletionBody(Provider provider, const std::string& model,
                                    const std::string& prompt, int maxTokens,
                                    double temperature);

    // ---- headers (auth + version) ----
    static std::map<std::string, std::string> headers(Provider provider,
                                                      const std::string& apiKey,
                                                      const std::string& organization,
                                                      const std::string& anthropicVersion);

    // ---- response ----
    static ChatResponse parseChatResponse(Provider provider, const Json& body);
    static std::string parseCompletionText(Provider provider, const Json& body);
    static StreamDelta parseStreamDelta(Provider provider, const Json& chunk);
    static std::vector<std::string> parseModels(Provider provider, const Json& body);

    // error body se insaan ke padhne layak message
    static std::string errorMessage(const Json& body, const std::string& fallback);
};

} // namespace Ai
} // namespace nova
