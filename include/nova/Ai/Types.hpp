#pragma once

// ============================================================
//  nova::Ai — AI client core (Section F, part 1)
//
//  Ye header sirf data types deta hai: Provider, Role, Message,
//  ToolCall, ToolDef, Usage, ChatRequest/ChatResponse aur AiError.
//  Asli kaam Client / Provider / Streaming me hota hai.
//
//  Usage:
//      nova::Ai::ChatRequest req;
//      req.withModel("gpt-4o-mini").withSystem("tum Hindi me jawab do");
//      req.addMessage(nova::Ai::Message::user("hello"));
// ============================================================

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  Provider — kaun sa AI backend (OpenAI-compatible / Anthropic / Gemini)
// ============================================================
enum class Provider {
    OpenAI = 0,      // OpenAI aur sab OpenAI-compatible APIs (Ollama, vLLM, Groq...)
    Anthropic = 1,   // Messages API (/messages)
    Gemini = 2       // generateContent (/models/{model}:generateContent)
};

const char* providerName(Provider provider);                       // "openai" / "anthropic" / "gemini"
Provider providerFromName(const std::string& name);                // unknown -> throw AiError
std::string defaultBaseUrl(Provider provider);                     // "https://api.openai.com/v1" ...

// ============================================================
//  Role — chat message ka kis type ka hai
// ============================================================
enum class Role {
    System = 0,
    User = 1,
    Assistant = 2,
    Tool = 3
};

const char* roleName(Role role);                                   // "system" / "user" / ...
Role roleFromName(const std::string& name, Role fallback = Role::User);

// ============================================================
//  AiError — AI layer ki har galti yahi se aati hai
//
//  status()    -> HTTP status (0 = transport/network problem ya local error)
//  retryable() -> isko retry karne ka fayda hai? (429 / 5xx / network)
// ============================================================
class AiError : public std::runtime_error {
public:
    AiError(const std::string& message, int status = 0, bool retryable = false);
    int status() const { return status_; }
    bool retryable() const { return retryable_; }

private:
    int status_ = 0;
    bool retryable_ = false;
};

// ============================================================
//  Usage — token accounting (per request aur client-level dono)
// ============================================================
struct Usage {
    long long promptTokens = 0;
    long long completionTokens = 0;
    long long totalTokens = 0;

    bool empty() const
    {
        return promptTokens == 0 && completionTokens == 0 && totalTokens == 0;
    }

    // do usage jodo (totalTokens 0 ho to prompt+completion se nikal aata hai)
    void add(const Usage& other);

    Json toJson() const;
    static Usage fromJson(const Json& json);
};

Usage operator+(const Usage& left, const Usage& right);

// ============================================================
//  ToolCall — model ne jo function call maangi
//
//  arguments() JSON text hota hai (jaise "{\"city\":\"Pune\"}") —
//  OpenAI ise string me bhejta hai, Anthropic/Gemini object me.
//  argumentsJson() usko parse karke Json deta hai.
// ============================================================
struct ToolCall {
    std::string id;          // provider ka call id (tool result me wapas bhejna padta hai)
    std::string name;        // function ka naam
    std::string arguments;   // raw JSON text

    Json argumentsJson() const;     // galat JSON -> khali object (throw nahi)
    Json toJson() const;            // OpenAI shape: {id, type:"function", function:{name, arguments}}
};

// ============================================================
//  Message — ek chat turn
//
//      Message::system("tum helpful ho")
//      Message::user("2+2?")
//      Message::assistant("4")
//      Message::tool(callId, "{\"temp\":31}", "weather")
// ============================================================
struct Message {
    Role role = Role::User;
    std::string content;
    std::string name;                         // optional: tool ka naam / participant
    std::string toolCallId;                   // role == Tool ke liye zaroori
    std::vector<ToolCall> toolCalls;          // role == Assistant ke liye

    static Message system(const std::string& content);
    static Message user(const std::string& content);
    static Message assistant(const std::string& content);
    static Message tool(const std::string& toolCallId, const std::string& content,
                        const std::string& name = "");

    // assistant ka message + uske tool calls ek saath
    static Message assistantCalls(const std::vector<ToolCall>& calls,
                                  const std::string& content = "");

    bool empty() const;                       // content khali aur koi tool call nahi
    bool isTool() const { return role == Role::Tool; }

    Message& withToolCall(const ToolCall& call);

    Json toJson() const;                      // OpenAI shape (provider mapping iske upar banti hai)
    static Message fromJson(const Json& json);
};

// ============================================================
//  ToolDef — tool/function definition ka builder
//
//      nova::Ai::ToolDef weather("get_weather", "Shehar ka mausam batao");
//      weather.param("city", "string", "Shehar ka naam")
//             .param("units", "string", "metric ya imperial", false);
//      req.withTool(weather);
//
//  schema()  -> {"type":"object","properties":{...},"required":[...]}
//  toJson()  -> {"type":"function","function":{name,description,parameters}}
// ============================================================
struct ToolDef {
    std::string name;
    std::string description;
    Json properties = Json::object();          // name -> {type, description}
    std::vector<std::string> requiredFields;

    ToolDef() = default;
    ToolDef(const std::string& name, const std::string& description = "");

    // ek parameter jodo (required=false -> required list me nahi jaata)
    ToolDef& param(const std::string& name, const std::string& type,
                   const std::string& description, bool required = true);

    ToolDef& withDescription(const std::string& text);

    Json schema() const;                       // JSON Schema object
    Json toJson() const;                       // OpenAI function-tool wrapper
    static ToolDef fromJson(const Json& json);
};

// ============================================================
//  ChatRequest — ek chat completion maangne ke liye sab kuch
//
//  temperature/topP < 0 ka matlab "ye field bhejo hi nahi" (provider
//  ka default chalega). maxTokens 0 = nahi bhejo (Anthropic par 1024
//  default chala jaata hai, kyunki wahan max_tokens zaroori hai).
// ============================================================
struct ChatRequest {
    std::string model;                         // khali -> client ka default model
    std::vector<Message> messages;

    double temperature = -1.0;
    int maxTokens = 0;
    double topP = -1.0;
    std::vector<std::string> stop;

    std::vector<ToolDef> tools;
    std::string toolChoice;                    // "auto" | "none" | "required" | tool ka naam | khali

    bool stream = false;
    Json extraBody = Json::object();           // jo bhi extra field body me jaana ho

    ChatRequest& withModel(const std::string& value);
    ChatRequest& withTemperature(double value);
    ChatRequest& withMaxTokens(int value);
    ChatRequest& withTopP(double value);
    ChatRequest& withStop(const std::string& sequence);
    ChatRequest& withTool(const ToolDef& tool);
    ChatRequest& withTools(const std::vector<ToolDef>& list);
    ChatRequest& withToolChoice(const std::string& choice);
    ChatRequest& withExtra(const Json& extra);          // object merge

    ChatRequest& addMessage(const Message& message);
    ChatRequest& withSystem(const std::string& content);
    ChatRequest& withUser(const std::string& content);
    ChatRequest& withAssistant(const std::string& content);
    ChatRequest& withMessages(const std::vector<Message>& list);
};

// ============================================================
//  ChatResponse — model ka jawab
//
//  text        -> pehla choice ka text (sab text blocks jod ke)
//  toolCalls   -> model ne jo functions maange
//  usage       -> is request ke tokens
//  raw         -> provider ka poora JSON (kuch extra chahiye to)
// ============================================================
struct ChatResponse {
    std::string id;
    std::string model;
    std::string text;
    std::string finishReason;
    std::vector<ToolCall> toolCalls;
    Usage usage;
    Json raw = Json::object();

    bool hasToolCalls() const { return !toolCalls.empty(); }
    bool hasText() const { return !text.empty(); }

    // pehla tool call (naam ke hisaab se bhi dhoondh sakte hain)
    const ToolCall* findToolCall(const std::string& name) const;

    Json toJson() const;
};

} // namespace Ai
} // namespace nova
