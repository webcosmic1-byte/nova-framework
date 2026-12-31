// ============================================================
//  examples/ai_chat.cpp — nova::Ai ka chhota chat example
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_ai_chat
//
//  Chalao (OpenAI-compatible koi bhi endpoint chalega):
//      export NOVA_AI_KEY=sk-...
//      ./build/example_ai_chat "2+2 kya hai?"
//
//  Ollama (local, bina key) ke saath:
//      ./build/example_ai_chat --base http://127.0.0.1:11434/v1 --model llama3 "hello"
//
//  API key na ho to example chat nahi karta — bas prompt template, tool
//  definition aur conversation ka JSON dikha deta hai (bina internet ke bhi
//  chalta hai).
// ============================================================

#include <nova/Ai/Client.hpp>
#include <nova/Ai/Conversation.hpp>
#include <nova/Ai/PromptTemplate.hpp>
#include <nova/Config.hpp>

#include <iostream>
#include <string>
#include <vector>

namespace {

// ek chhota local tool — model maange to yahi jawab dete hain
nova::Json fakeWeather(const nova::Ai::ToolCall& call)
{
    const std::string city = call.argumentsJson().value("city", nova::Json("Pune")).asString();
    nova::Json out = nova::Json::object();
    out["city"] = city;
    out["temp_c"] = city == "Pune" ? 31 : 29;
    out["sky"] = "saaf";
    return out;
}

} // namespace

int main(int argc, char** argv)
{
    std::string question = "2+2 kya hai?";
    std::string model = "gpt-4o-mini";
    std::string baseUrl;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--base" && i + 1 < argc) {
            baseUrl = argv[++i];
        } else if (arg == "--model" && i + 1 < argc) {
            model = argv[++i];
        } else {
            question = arg;
        }
    }

    // ---- 1. prompt template ----
    nova::Ai::PromptTemplate systemTpl(
        "Tum {{persona}} ho. Har jawab {{lang}} me aur {{#if short}}ek line me{{else}}theek "
        "se{{/if}} do.");
    systemTpl.set("persona", "Nova ka AI assistant")
        .set("lang", "Hindi")
        .set("short", false);

    std::cout << "system prompt: " << systemTpl.render() << "\n\n";

    // ---- 2. tool definition ----
    nova::Ai::ToolDef weather("get_weather", "Shehar ka mausam batao");
    weather.param("city", "string", "shehar ka naam");
    std::cout << "tool schema: " << weather.toJson().dump() << "\n\n";

    // ---- 3. conversation ----
    nova::Ai::Conversation chat(systemTpl.render());
    chat.addUser(question);

    nova::Ai::AiConfig config;
    config.model = model;
    if (!baseUrl.empty()) config.baseUrl = baseUrl;
    config.apiKey = nova::Config::env("NOVA_AI_KEY", "");
    config.maxRetries = 2;
    config.timeoutSeconds = 60;

    if (config.apiKey.empty() && baseUrl.empty()) {
        std::cout << "NOVA_AI_KEY nahi mila — network call skip.\n";
        std::cout << "conversation JSON: " << chat.dump() << "\n";
        return 0;
    }

    nova::Ai::AiClient ai(config);

    // ---- 4. tool loop ke saath chat ----
    nova::Ai::ChatRequest req = chat.toRequest();
    req.withTool(weather).withToolChoice("auto");

    try {
        const nova::Ai::ChatResponse res = ai.chatWithTools(
            req, [](const nova::Ai::ToolCall& call) { return fakeWeather(call); });

        std::cout << "model: " << res.model << "\n";
        std::cout << "jawab: " << res.text << "\n";
        std::cout << "tokens: " << res.usage.promptTokens << " + " << res.usage.completionTokens
                  << " = " << res.usage.totalTokens << "\n";
        std::cout << "client total tokens: " << ai.totalUsage().totalTokens << "\n";
        if (res.hasToolCalls()) {
            std::cout << "tool calls: " << res.toolCalls.size() << "\n";
        }

        chat.addResponse(res);
        std::cout << "\nconversation ab " << chat.messageCount() << " turns ka hai\n";
    } catch (const nova::Ai::AiError& error) {
        std::cout << "AI call fail: " << error.what() << " (status " << error.status() << ")\n";
        return 1;
    }

    // ---- 5. streaming example ----
    std::cout << "\nstream: ";
    try {
        const std::string poora = ai.chatStreamText(
            "ek line me batao: C++17 me structured binding kya hai?",
            [](const std::string& delta) { std::cout << delta << std::flush; });
        std::cout << "\n(poora: " << poora.size() << " chars)\n";
    } catch (const nova::Ai::AiError& error) {
        std::cout << "\nstream fail: " << error.what() << "\n";
    }

    return 0;
}
