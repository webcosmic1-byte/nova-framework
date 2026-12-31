// ============================================================
//  src/Ai/Types.cpp — nova::Ai ke chhote data types
//  (Provider/Role ke naam, Message/ToolDef ka JSON, Usage accounting)
// ============================================================

#include <nova/Ai/Types.hpp>

#include <algorithm>
#include <cctype>
#include <string>

namespace nova {
namespace Ai {

namespace {

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return out;
}

} // namespace

// ============================================================
//  Provider
// ============================================================

const char* providerName(Provider provider)
{
    switch (provider) {
        case Provider::OpenAI: return "openai";
        case Provider::Anthropic: return "anthropic";
        case Provider::Gemini: return "gemini";
    }
    return "openai";
}

Provider providerFromName(const std::string& name)
{
    const std::string key = lowerCopy(name);
    if (key.empty() || key == "openai" || key == "openai-compatible" || key == "compatible"
        || key == "chatgpt") {
        return Provider::OpenAI;
    }
    if (key == "anthropic" || key == "claude") return Provider::Anthropic;
    if (key == "gemini" || key == "google" || key == "google-gemini") return Provider::Gemini;
    throw AiError("unknown AI provider: " + name
                  + " (openai / anthropic / gemini me se ek do)");
}

std::string defaultBaseUrl(Provider provider)
{
    switch (provider) {
        case Provider::OpenAI: return "https://api.openai.com/v1";
        case Provider::Anthropic: return "https://api.anthropic.com/v1";
        case Provider::Gemini: return "https://generativelanguage.googleapis.com/v1beta";
    }
    return "https://api.openai.com/v1";
}

// ============================================================
//  Role
// ============================================================

const char* roleName(Role role)
{
    switch (role) {
        case Role::System: return "system";
        case Role::User: return "user";
        case Role::Assistant: return "assistant";
        case Role::Tool: return "tool";
    }
    return "user";
}

Role roleFromName(const std::string& name, Role fallback)
{
    const std::string key = lowerCopy(name);
    if (key == "system" || key == "developer") return Role::System;
    if (key == "user" || key == "human") return Role::User;
    if (key == "assistant" || key == "ai" || key == "model") return Role::Assistant;
    if (key == "tool" || key == "function") return Role::Tool;
    return fallback;
}

// ============================================================
//  AiError
// ============================================================

AiError::AiError(const std::string& message, int status, bool retryable)
    : std::runtime_error(message), status_(status), retryable_(retryable)
{
}

// ============================================================
//  Usage
// ============================================================

void Usage::add(const Usage& other)
{
    promptTokens += other.promptTokens;
    completionTokens += other.completionTokens;
    totalTokens += other.totalTokens;
}

Usage operator+(const Usage& left, const Usage& right)
{
    Usage out = left;
    out.add(right);
    return out;
}

Json Usage::toJson() const
{
    Json out = Json::object();
    out["prompt_tokens"] = promptTokens;
    out["completion_tokens"] = completionTokens;
    out["total_tokens"] = totalTokens;
    return out;
}

Usage Usage::fromJson(const Json& json)
{
    Usage out;
    if (!json.isObject()) return out;

    // OpenAI: prompt_tokens / completion_tokens / total_tokens
    // Anthropic: input_tokens / output_tokens
    // Gemini: promptTokenCount / candidatesTokenCount / totalTokenCount
    const auto readNumber = [&json](const char* key, long long& slot) {
        if (!json.contains(key)) return false;
        const Json value = json[key];
        if (!value.isNumber()) return false;
        slot = value.toLong();
        return true;
    };

    bool any = false;
    any = readNumber("prompt_tokens", out.promptTokens) || any;
    any = readNumber("completion_tokens", out.completionTokens) || any;
    any = readNumber("total_tokens", out.totalTokens) || any;
    any = readNumber("input_tokens", out.promptTokens) || any;
    any = readNumber("output_tokens", out.completionTokens) || any;
    any = readNumber("promptTokenCount", out.promptTokens) || any;
    any = readNumber("candidatesTokenCount", out.completionTokens) || any;
    any = readNumber("totalTokenCount", out.totalTokens) || any;

    // total kahin nahi mila to prompt + completion hi total hai
    if (any && out.totalTokens == 0) out.totalTokens = out.promptTokens + out.completionTokens;
    return out;
}

// ============================================================
//  ToolCall
// ============================================================

Json ToolCall::argumentsJson() const
{
    Json parsed;
    if (arguments.empty()) return Json::object();
    if (!Json::tryParse(arguments, parsed)) return Json::object();
    if (!parsed.isObject()) return Json::object();
    return parsed;
}

Json ToolCall::toJson() const
{
    Json fn = Json::object();
    fn["name"] = name;
    fn["arguments"] = arguments;

    Json out = Json::object();
    out["id"] = id;
    out["type"] = "function";
    out["function"] = fn;
    return out;
}

// ============================================================
//  Message
// ============================================================

Message Message::system(const std::string& content)
{
    Message out;
    out.role = Role::System;
    out.content = content;
    return out;
}

Message Message::user(const std::string& content)
{
    Message out;
    out.role = Role::User;
    out.content = content;
    return out;
}

Message Message::assistant(const std::string& content)
{
    Message out;
    out.role = Role::Assistant;
    out.content = content;
    return out;
}

Message Message::tool(const std::string& toolCallId, const std::string& content,
                      const std::string& name)
{
    Message out;
    out.role = Role::Tool;
    out.toolCallId = toolCallId;
    out.content = content;
    out.name = name;
    return out;
}

Message Message::assistantCalls(const std::vector<ToolCall>& calls, const std::string& content)
{
    Message out;
    out.role = Role::Assistant;
    out.content = content;
    out.toolCalls = calls;
    return out;
}

bool Message::empty() const
{
    return content.empty() && toolCalls.empty();
}

Message& Message::withToolCall(const ToolCall& call)
{
    toolCalls.push_back(call);
    return *this;
}

Json Message::toJson() const
{
    Json out = Json::object();
    out["role"] = roleName(role);

    if (!content.empty() || toolCalls.empty()) {
        out["content"] = content;
    } else {
        out["content"] = Json();
    }

    if (!name.empty()) out["name"] = name;
    if (!toolCallId.empty()) out["tool_call_id"] = toolCallId;

    if (!toolCalls.empty()) {
        Json calls = Json::array();
        for (const ToolCall& call : toolCalls) calls.pushBack(call.toJson());
        out["tool_calls"] = calls;
    }
    return out;
}

Message Message::fromJson(const Json& json)
{
    Message out;
    if (!json.isObject()) return out;

    out.role = roleFromName(json.value("role", Json("user")).asString(), Role::User);
    const Json content = json.value("content", Json(""));
    if (content.isString()) out.content = content.asString();
    out.name = json.value("name", Json("")).asString();
    out.toolCallId = json.value("tool_call_id", Json("")).asString();

    const Json calls = json.value("tool_calls", Json::array());
    if (calls.isArray()) {
        for (const Json& item : calls) {
            if (!item.isObject()) continue;
            ToolCall call;
            call.id = item.value("id", Json("")).asString();
            const Json fn = item.value("function", Json::object());
            if (fn.isObject()) {
                call.name = fn.value("name", Json("")).asString();
                const Json args = fn.value("arguments", Json(""));
                call.arguments = args.isString() ? args.asString() : args.dump();
            }
            out.toolCalls.push_back(call);
        }
    }
    return out;
}

// ============================================================
//  ToolDef
// ============================================================

ToolDef::ToolDef(const std::string& name, const std::string& description)
    : name(name), description(description)
{
}

ToolDef& ToolDef::param(const std::string& paramName, const std::string& type,
                        const std::string& paramDescription, bool required)
{
    Json spec = Json::object();
    spec["type"] = type;
    if (!paramDescription.empty()) spec["description"] = paramDescription;
    properties[paramName] = spec;

    if (required
        && std::find(requiredFields.begin(), requiredFields.end(), paramName)
               == requiredFields.end()) {
        requiredFields.push_back(paramName);
    }
    return *this;
}

ToolDef& ToolDef::withDescription(const std::string& text)
{
    description = text;
    return *this;
}

Json ToolDef::schema() const
{
    Json out = Json::object();
    out["type"] = "object";
    out["properties"] = properties;

    Json list = Json::array();
    for (const std::string& field : requiredFields) list.pushBack(Json(field));
    out["required"] = list;
    return out;
}

Json ToolDef::toJson() const
{
    Json fn = Json::object();
    fn["name"] = name;
    if (!description.empty()) fn["description"] = description;
    fn["parameters"] = schema();

    Json out = Json::object();
    out["type"] = "function";
    out["function"] = fn;
    return out;
}

ToolDef ToolDef::fromJson(const Json& json)
{
    ToolDef out;
    if (!json.isObject()) return out;

    // {"type":"function","function":{...}} ya seedha {name, description, parameters}
    const Json fn = json.contains("function") ? json.value("function", Json::object()) : json;
    if (!fn.isObject()) return out;

    out.name = fn.value("name", Json("")).asString();
    out.description = fn.value("description", Json("")).asString();

    const Json params = fn.value("parameters", Json::object());
    if (params.isObject()) {
        const Json props = params.value("properties", Json::object());
        if (props.isObject()) {
            for (const auto& item : props.items()) {
                Json spec = Json::object();
                const Json given = item.second;
                if (given.isObject()) {
                    spec["type"] = given.value("type", Json("string"));
                    if (given.contains("description")) spec["description"] = given["description"];
                } else {
                    spec["type"] = "string";
                }
                out.properties[item.first] = spec;
            }
        }
        const Json required = params.value("required", Json::array());
        if (required.isArray()) {
            for (const Json& field : required) {
                if (field.isString()) out.requiredFields.push_back(field.asString());
            }
        }
    }
    return out;
}

// ============================================================
//  ChatRequest
// ============================================================

ChatRequest& ChatRequest::withModel(const std::string& value)
{
    model = value;
    return *this;
}

ChatRequest& ChatRequest::withTemperature(double value)
{
    temperature = value;
    return *this;
}

ChatRequest& ChatRequest::withMaxTokens(int value)
{
    maxTokens = value;
    return *this;
}

ChatRequest& ChatRequest::withTopP(double value)
{
    topP = value;
    return *this;
}

ChatRequest& ChatRequest::withStop(const std::string& sequence)
{
    stop.push_back(sequence);
    return *this;
}

ChatRequest& ChatRequest::withTool(const ToolDef& tool)
{
    tools.push_back(tool);
    return *this;
}

ChatRequest& ChatRequest::withTools(const std::vector<ToolDef>& list)
{
    for (const ToolDef& tool : list) tools.push_back(tool);
    return *this;
}

ChatRequest& ChatRequest::withToolChoice(const std::string& choice)
{
    toolChoice = choice;
    return *this;
}

ChatRequest& ChatRequest::withExtra(const Json& extra)
{
    if (!extra.isObject()) return *this;
    if (!extraBody.isObject()) extraBody = Json::object();
    extraBody.update(extra);
    return *this;
}

ChatRequest& ChatRequest::addMessage(const Message& message)
{
    messages.push_back(message);
    return *this;
}

ChatRequest& ChatRequest::withSystem(const std::string& content)
{
    return addMessage(Message::system(content));
}

ChatRequest& ChatRequest::withUser(const std::string& content)
{
    return addMessage(Message::user(content));
}

ChatRequest& ChatRequest::withAssistant(const std::string& content)
{
    return addMessage(Message::assistant(content));
}

ChatRequest& ChatRequest::withMessages(const std::vector<Message>& list)
{
    for (const Message& message : list) messages.push_back(message);
    return *this;
}

// ============================================================
//  ChatResponse
// ============================================================

const ToolCall* ChatResponse::findToolCall(const std::string& name) const
{
    for (const ToolCall& call : toolCalls) {
        if (call.name == name) return &call;
    }
    return nullptr;
}

Json ChatResponse::toJson() const
{
    Json out = Json::object();
    out["id"] = id;
    out["model"] = model;
    out["text"] = text;
    out["finish_reason"] = finishReason;
    out["usage"] = usage.toJson();

    Json calls = Json::array();
    for (const ToolCall& call : toolCalls) calls.pushBack(call.toJson());
    out["tool_calls"] = calls;
    return out;
}

} // namespace Ai
} // namespace nova
