// ============================================================
//  src/Ai/Provider.cpp — OpenAI / Anthropic / Gemini mapping
//
//  Yahan sirf "shape" badalta hai: Nova ka ChatRequest -> provider ka
//  JSON body, aur provider ka JSON jawab -> Nova ka ChatResponse.
//  Network ka kaam Client/Transport karta hai.
// ============================================================

#include <nova/Ai/Provider.hpp>

#include <string>

namespace nova {
namespace Ai {

namespace {

std::string str(const Json& node, const char* key, const std::string& fallback = "")
{
    if (!node.isObject()) return fallback;
    const Json value = node.value(key, Json());
    return value.isString() ? value.asString() : fallback;
}

// OpenAI-style content string ya [{type:"text",text:"..."}] — dono chalte hain
std::string contentText(const Json& content)
{
    if (content.isString()) return content.asString();
    if (!content.isArray()) return "";
    std::string out;
    for (const Json& part : content) {
        if (!part.isObject()) continue;
        if (part.contains("text") && part["text"].isString()) out += part["text"].asString();
    }
    return out;
}

// ek message ke text content ko "content blocks" (Anthropic) me daalo
Json textBlock(const std::string& text)
{
    Json block = Json::object();
    block["type"] = "text";
    block["text"] = text;
    return block;
}

} // namespace

// ============================================================
//  endpoints
// ============================================================

std::string ProviderMapper::chatPath(Provider provider, const std::string& model)
{
    switch (provider) {
        case Provider::OpenAI: return "/chat/completions";
        case Provider::Anthropic: return "/messages";
        case Provider::Gemini: return "/models/" + model + ":generateContent";
    }
    return "/chat/completions";
}

std::string ProviderMapper::streamChatPath(Provider provider, const std::string& model)
{
    switch (provider) {
        case Provider::OpenAI: return "/chat/completions";
        case Provider::Anthropic: return "/messages";
        case Provider::Gemini: return "/models/" + model + ":streamGenerateContent?alt=sse";
    }
    return "/chat/completions";
}

std::string ProviderMapper::completionsPath(Provider provider)
{
    if (provider != Provider::OpenAI) {
        throw AiError(std::string("legacy /completions sirf OpenAI (ya OpenAI-compatible) par hota hai, ")
                      + providerName(provider) + " par nahi");
    }
    return "/completions";
}

std::string ProviderMapper::modelsPath(Provider provider)
{
    switch (provider) {
        case Provider::OpenAI: return "/models";
        case Provider::Anthropic: return "/models";
        case Provider::Gemini: return "/models";
    }
    return "/models";
}

// ============================================================
//  request body — OpenAI
// ============================================================

namespace {

Json buildOpenAiBody(const ChatRequest& request, const std::string& model)
{
    Json body = Json::object();
    body["model"] = model;

    Json messages = Json::array();
    for (const Message& message : request.messages) messages.pushBack(message.toJson());
    body["messages"] = messages;

    if (request.temperature >= 0.0) body["temperature"] = request.temperature;
    if (request.maxTokens > 0) body["max_tokens"] = request.maxTokens;
    if (request.topP >= 0.0) body["top_p"] = request.topP;
    if (!request.stop.empty()) {
        Json stop = Json::array();
        for (const std::string& item : request.stop) stop.pushBack(Json(item));
        body["stop"] = stop;
    }
    if (!request.tools.empty()) {
        Json tools = Json::array();
        for (const ToolDef& tool : request.tools) tools.pushBack(tool.toJson());
        body["tools"] = tools;
    }
    if (!request.toolChoice.empty()) body["tool_choice"] = request.toolChoice;
    if (request.stream) body["stream"] = true;

    // user ka extra body sabse upar — jo chahe override kar sakta hai
    if (request.extraBody.isObject()) body.update(request.extraBody);
    return body;
}

// ============================================================
//  request body — Anthropic (Messages API)
// ============================================================

Json buildAnthropicBody(const ChatRequest& request, const std::string& model)
{
    Json body = Json::object();
    body["model"] = model;
    // Anthropic par max_tokens dena zaroori hai
    body["max_tokens"] = request.maxTokens > 0 ? request.maxTokens : 1024;

    std::string system;
    Json messages = Json::array();

    const auto appendBlocks = [&messages](const std::string& role, const Json& blocks) {
        // ek hi role ke lagataar messages jod do (Anthropic alternate roles maangta hai)
        if (!messages.empty() && str(messages.back(), "role") == role) {
            Json content = messages.back()["content"];
            for (const Json& block : blocks) content.pushBack(block);
            messages.back()["content"] = content;
            return;
        }
        Json message = Json::object();
        message["role"] = role;
        message["content"] = blocks;
        messages.pushBack(message);
    };

    for (const Message& message : request.messages) {
        if (message.role == Role::System) {
            if (!system.empty()) system += "\n\n";
            system += message.content;
            continue;
        }

        if (message.role == Role::Tool) {
            Json blocks = Json::array();
            Json block = Json::object();
            block["type"] = "tool_result";
            block["tool_use_id"] = message.toolCallId;
            block["content"] = message.content;
            blocks.pushBack(block);
            appendBlocks("user", blocks);
            continue;
        }

        Json blocks = Json::array();
        if (!message.content.empty() || message.toolCalls.empty()) {
            blocks.pushBack(textBlock(message.content));
        }
        for (const ToolCall& call : message.toolCalls) {
            Json block = Json::object();
            block["type"] = "tool_use";
            block["id"] = call.id;
            block["name"] = call.name;
            block["input"] = call.argumentsJson();
            blocks.pushBack(block);
        }
        appendBlocks(message.role == Role::Assistant ? "assistant" : "user", blocks);
    }

    if (!system.empty()) body["system"] = system;
    body["messages"] = messages;

    if (request.temperature >= 0.0) body["temperature"] = request.temperature;
    if (request.topP >= 0.0) body["top_p"] = request.topP;
    if (!request.stop.empty()) {
        Json stop = Json::array();
        for (const std::string& item : request.stop) stop.pushBack(Json(item));
        body["stop_sequences"] = stop;
    }

    if (!request.tools.empty()) {
        Json tools = Json::array();
        for (const ToolDef& tool : request.tools) {
            Json item = Json::object();
            item["name"] = tool.name;
            if (!tool.description.empty()) item["description"] = tool.description;
            item["input_schema"] = tool.schema();
            tools.pushBack(item);
        }
        body["tools"] = tools;

        if (!request.toolChoice.empty()) {
            Json choice = Json::object();
            if (request.toolChoice == "required") {
                choice["type"] = "any";
            } else if (request.toolChoice == "none") {
                choice["type"] = "none";
            } else if (request.toolChoice == "auto") {
                choice["type"] = "auto";
            } else {
                choice["type"] = "tool";
                choice["name"] = request.toolChoice;
            }
            body["tool_choice"] = choice;
        }
    }

    if (request.stream) body["stream"] = true;
    if (request.extraBody.isObject()) body.update(request.extraBody);
    return body;
}

// ============================================================
//  request body — Gemini (generateContent)
// ============================================================

Json buildGeminiBody(const ChatRequest& request, const std::string& model)
{
    (void)model;   // Gemini me model URL path me jaata hai
    Json body = Json::object();

    std::string system;
    Json contents = Json::array();

    const auto appendParts = [&contents](const std::string& role, const Json& parts) {
        if (!contents.empty() && str(contents.back(), "role") == role) {
            Json existing = contents.back()["parts"];
            for (const Json& part : parts) existing.pushBack(part);
            contents.back()["parts"] = existing;
            return;
        }
        Json content = Json::object();
        content["role"] = role;
        content["parts"] = parts;
        contents.pushBack(content);
    };

    for (const Message& message : request.messages) {
        if (message.role == Role::System) {
            if (!system.empty()) system += "\n\n";
            system += message.content;
            continue;
        }

        Json parts = Json::array();

        if (message.role == Role::Tool) {
            // functionResponse me response ek object hona chahiye
            Json response = Json::object();
            Json parsed;
            if (!message.content.empty() && Json::tryParse(message.content, parsed)) {
                response["result"] = parsed;
            } else {
                response["result"] = message.content;
            }
            Json call = Json::object();
            call["name"] = message.name.empty() ? "tool" : message.name;
            call["response"] = response;

            Json part = Json::object();
            part["functionResponse"] = call;
            parts.pushBack(part);
            appendParts("user", parts);
            continue;
        }

        if (!message.content.empty() || message.toolCalls.empty()) {
            Json part = Json::object();
            part["text"] = message.content;
            parts.pushBack(part);
        }
        for (const ToolCall& call : message.toolCalls) {
            Json fn = Json::object();
            fn["name"] = call.name;
            fn["args"] = call.argumentsJson();
            Json part = Json::object();
            part["functionCall"] = fn;
            parts.pushBack(part);
        }
        appendParts(message.role == Role::Assistant ? "model" : "user", parts);
    }

    if (!system.empty()) {
        Json instruction = Json::object();
        Json parts = Json::array();
        Json part = Json::object();
        part["text"] = system;
        parts.pushBack(part);
        instruction["parts"] = parts;
        body["systemInstruction"] = instruction;
    }
    body["contents"] = contents;

    Json config = Json::object();
    if (request.temperature >= 0.0) config["temperature"] = request.temperature;
    if (request.maxTokens > 0) config["maxOutputTokens"] = request.maxTokens;
    if (request.topP >= 0.0) config["topP"] = request.topP;
    if (!request.stop.empty()) {
        Json stop = Json::array();
        for (const std::string& item : request.stop) stop.pushBack(Json(item));
        config["stopSequences"] = stop;
    }
    if (!config.empty()) body["generationConfig"] = config;

    if (!request.tools.empty()) {
        Json declarations = Json::array();
        for (const ToolDef& tool : request.tools) {
            Json item = Json::object();
            item["name"] = tool.name;
            if (!tool.description.empty()) item["description"] = tool.description;
            item["parameters"] = tool.schema();
            declarations.pushBack(item);
        }
        Json tools = Json::array();
        Json group = Json::object();
        group["functionDeclarations"] = declarations;
        tools.pushBack(group);
        body["tools"] = tools;

        if (!request.toolChoice.empty()) {
            Json config2 = Json::object();
            if (request.toolChoice == "none") {
                config2["mode"] = "NONE";
            } else if (request.toolChoice == "required") {
                config2["mode"] = "ANY";
            } else if (request.toolChoice == "auto") {
                config2["mode"] = "AUTO";
            } else {
                config2["mode"] = "ANY";
                Json allowed = Json::array();
                allowed.pushBack(Json(request.toolChoice));
                config2["allowedFunctionNames"] = allowed;
            }
            Json toolConfig = Json::object();
            toolConfig["functionCallingConfig"] = config2;
            body["toolConfig"] = toolConfig;
        }
    }

    if (request.extraBody.isObject()) body.update(request.extraBody);
    return body;
}

} // namespace

Json ProviderMapper::buildChatBody(Provider provider, const ChatRequest& request,
                                   const std::string& model)
{
    switch (provider) {
        case Provider::OpenAI: return buildOpenAiBody(request, model);
        case Provider::Anthropic: return buildAnthropicBody(request, model);
        case Provider::Gemini: return buildGeminiBody(request, model);
    }
    return buildOpenAiBody(request, model);
}

Json ProviderMapper::buildCompletionBody(Provider provider, const std::string& model,
                                         const std::string& prompt, int maxTokens,
                                         double temperature)
{
    if (provider != Provider::OpenAI) {
        completionsPath(provider);   // yahi sahi error throw karta hai
    }
    Json body = Json::object();
    body["model"] = model;
    body["prompt"] = prompt;
    if (maxTokens > 0) body["max_tokens"] = maxTokens;
    if (temperature >= 0.0) body["temperature"] = temperature;
    return body;
}

// ============================================================
//  headers
// ============================================================

std::map<std::string, std::string> ProviderMapper::headers(Provider provider,
                                                           const std::string& apiKey,
                                                           const std::string& organization,
                                                           const std::string& anthropicVersion)
{
    std::map<std::string, std::string> out;
    out["Content-Type"] = "application/json";
    out["Accept"] = "application/json";

    switch (provider) {
        case Provider::OpenAI:
            if (!apiKey.empty()) out["Authorization"] = "Bearer " + apiKey;
            if (!organization.empty()) out["OpenAI-Organization"] = organization;
            break;
        case Provider::Anthropic:
            if (!apiKey.empty()) out["x-api-key"] = apiKey;
            out["anthropic-version"] = anthropicVersion.empty() ? "2023-06-01" : anthropicVersion;
            break;
        case Provider::Gemini:
            if (!apiKey.empty()) out["x-goog-api-key"] = apiKey;
            break;
    }
    return out;
}

// ============================================================
//  response parsing
// ============================================================

namespace {

ChatResponse parseOpenAiResponse(const Json& body)
{
    ChatResponse out;
    out.raw = body;
    out.id = str(body, "id");
    out.model = str(body, "model");

    const Json choices = body.value("choices", Json::array());
    if (choices.isArray() && !choices.empty()) {
        const Json choice = choices[0];
        out.finishReason = str(choice, "finish_reason");

        const Json message = choice.value("message", Json::object());
        if (message.isObject()) {
            out.text = contentText(message.value("content", Json("")));

            const Json calls = message.value("tool_calls", Json::array());
            if (calls.isArray()) {
                for (const Json& item : calls) {
                    if (!item.isObject()) continue;
                    ToolCall call;
                    call.id = str(item, "id");
                    const Json fn = item.value("function", Json::object());
                    call.name = str(fn, "name");
                    const Json args = fn.value("arguments", Json(""));
                    call.arguments = args.isString() ? args.asString() : args.dump();
                    out.toolCalls.push_back(call);
                }
            }
        }
        // legacy completions ka shape bhi isi branch me aa jaata hai
        if (out.text.empty()) {
            const Json text = choice.value("text", Json(""));
            if (text.isString()) out.text = text.asString();
        }
    }

    out.usage = Usage::fromJson(body.value("usage", Json::object()));
    return out;
}

ChatResponse parseAnthropicResponse(const Json& body)
{
    ChatResponse out;
    out.raw = body;
    out.id = str(body, "id");
    out.model = str(body, "model");
    out.finishReason = str(body, "stop_reason");

    const Json content = body.value("content", Json::array());
    if (content.isArray()) {
        for (const Json& block : content) {
            if (!block.isObject()) continue;
            const std::string type = str(block, "type");
            if (type == "text") {
                out.text += str(block, "text");
            } else if (type == "tool_use") {
                ToolCall call;
                call.id = str(block, "id");
                call.name = str(block, "name");
                const Json input = block.value("input", Json::object());
                call.arguments = input.dump();
                out.toolCalls.push_back(call);
            }
        }
    }

    out.usage = Usage::fromJson(body.value("usage", Json::object()));
    return out;
}

ChatResponse parseGeminiResponse(const Json& body)
{
    ChatResponse out;
    out.raw = body;
    out.id = str(body, "responseId");
    out.model = str(body, "modelVersion");

    const Json candidates = body.value("candidates", Json::array());
    if (candidates.isArray() && !candidates.empty()) {
        const Json candidate = candidates[0];
        out.finishReason = str(candidate, "finishReason");

        const Json content = candidate.value("content", Json::object());
        const Json parts = content.value("parts", Json::array());
        if (parts.isArray()) {
            int index = 0;
            for (const Json& part : parts) {
                if (!part.isObject()) continue;
                const Json text = part.value("text", Json(""));
                if (text.isString()) out.text += text.asString();

                const Json fn = part.value("functionCall", Json());
                if (fn.isObject()) {
                    ToolCall call;
                    call.id = "gemini_call_" + std::to_string(index++);
                    call.name = str(fn, "name");
                    call.arguments = fn.value("args", Json::object()).dump();
                    out.toolCalls.push_back(call);
                }
            }
        }
    }

    out.usage = Usage::fromJson(body.value("usageMetadata", Json::object()));
    return out;
}

} // namespace

ChatResponse ProviderMapper::parseChatResponse(Provider provider, const Json& body)
{
    switch (provider) {
        case Provider::OpenAI: return parseOpenAiResponse(body);
        case Provider::Anthropic: return parseAnthropicResponse(body);
        case Provider::Gemini: return parseGeminiResponse(body);
    }
    return parseOpenAiResponse(body);
}

std::string ProviderMapper::parseCompletionText(Provider provider, const Json& body)
{
    if (provider != Provider::OpenAI) completionsPath(provider);
    const Json choices = body.value("choices", Json::array());
    if (!choices.isArray() || choices.empty()) return "";
    return str(choices[0], "text");
}

// ============================================================
//  streaming chunk -> delta
// ============================================================

StreamDelta ProviderMapper::parseStreamDelta(Provider provider, const Json& chunk)
{
    StreamDelta delta;
    if (!chunk.isObject()) return delta;

    if (provider == Provider::OpenAI) {
        delta.model = str(chunk, "model");
        const Json usage = chunk.value("usage", Json());
        if (usage.isObject()) delta.usage = Usage::fromJson(usage);

        const Json choices = chunk.value("choices", Json::array());
        if (choices.isArray() && !choices.empty()) {
            const Json choice = choices[0];
            delta.finishReason = str(choice, "finish_reason");

            const Json part = choice.value("delta", Json::object());
            if (part.isObject()) {
                delta.text = contentText(part.value("content", Json("")));

                const Json calls = part.value("tool_calls", Json::array());
                if (calls.isArray()) {
                    for (const Json& item : calls) {
                        if (!item.isObject()) continue;
                        ToolCallDelta callDelta;
                        const Json index = item.value("index", Json(0));
                        callDelta.index = index.isNumber() ? index.toInt() : 0;
                        callDelta.id = str(item, "id");
                        const Json fn = item.value("function", Json::object());
                        callDelta.name = str(fn, "name");
                        const Json args = fn.value("arguments", Json(""));
                        callDelta.argumentsDelta = args.isString() ? args.asString() : "";
                        delta.toolCallDeltas.push_back(callDelta);
                    }
                }
            }
        }
        return delta;
    }

    if (provider == Provider::Anthropic) {
        const std::string type = str(chunk, "type");
        if (type == "message_start") {
            const Json message = chunk.value("message", Json::object());
            delta.model = str(message, "model");
            const Json usage = message.value("usage", Json());
            if (usage.isObject()) delta.usage = Usage::fromJson(usage);
        } else if (type == "content_block_start") {
            const Json block = chunk.value("content_block", Json::object());
            if (str(block, "type") == "tool_use") {
                ToolCallDelta callDelta;
                const Json index = chunk.value("index", Json(0));
                callDelta.index = index.isNumber() ? index.toInt() : 0;
                callDelta.id = str(block, "id");
                callDelta.name = str(block, "name");
                delta.toolCallDeltas.push_back(callDelta);
            }
        } else if (type == "content_block_delta") {
            const Json part = chunk.value("delta", Json::object());
            const std::string partType = str(part, "type");
            if (partType == "text_delta") {
                delta.text = str(part, "text");
            } else if (partType == "input_json_delta") {
                ToolCallDelta callDelta;
                const Json index = chunk.value("index", Json(0));
                callDelta.index = index.isNumber() ? index.toInt() : 0;
                callDelta.argumentsDelta = str(part, "partial_json");
                delta.toolCallDeltas.push_back(callDelta);
            }
        } else if (type == "message_delta") {
            const Json part = chunk.value("delta", Json::object());
            delta.finishReason = str(part, "stop_reason");
            const Json usage = chunk.value("usage", Json());
            if (usage.isObject()) delta.usage = Usage::fromJson(usage);
        }
        return delta;
    }

    // Gemini
    const Json usage = chunk.value("usageMetadata", Json());
    if (usage.isObject()) delta.usage = Usage::fromJson(usage);
    delta.model = str(chunk, "modelVersion");

    const Json candidates = chunk.value("candidates", Json::array());
    if (candidates.isArray() && !candidates.empty()) {
        const Json candidate = candidates[0];
        delta.finishReason = str(candidate, "finishReason");
        const Json content = candidate.value("content", Json::object());
        const Json parts = content.value("parts", Json::array());
        if (parts.isArray()) {
            int index = 0;
            for (const Json& part : parts) {
                if (!part.isObject()) continue;
                const Json text = part.value("text", Json(""));
                if (text.isString()) delta.text += text.asString();

                const Json fn = part.value("functionCall", Json());
                if (fn.isObject()) {
                    ToolCallDelta callDelta;
                    callDelta.index = index;
                    callDelta.id = "gemini_call_" + std::to_string(index++);
                    callDelta.name = str(fn, "name");
                    callDelta.argumentsDelta = fn.value("args", Json::object()).dump();
                    delta.toolCallDeltas.push_back(callDelta);
                }
            }
        }
    }
    return delta;
}

// ============================================================
//  models list
// ============================================================

std::vector<std::string> ProviderMapper::parseModels(Provider provider, const Json& body)
{
    std::vector<std::string> out;
    if (!body.isObject()) return out;

    if (provider == Provider::Gemini) {
        const Json models = body.value("models", Json::array());
        if (models.isArray()) {
            for (const Json& item : models) {
                if (!item.isObject()) continue;
                std::string name = str(item, "name");
                if (name.rfind("models/", 0) == 0) name.erase(0, 7);
                if (!name.empty()) out.push_back(name);
            }
        }
        return out;
    }

    const Json data = body.value("data", Json::array());
    if (data.isArray()) {
        for (const Json& item : data) {
            if (!item.isObject()) continue;
            const std::string id = str(item, "id");
            if (!id.empty()) out.push_back(id);
        }
    }
    return out;
}

// ============================================================
//  error body se message
// ============================================================

std::string ProviderMapper::errorMessage(const Json& body, const std::string& fallback)
{
    if (body.isObject()) {
        const Json error = body.value("error", Json());
        if (error.isObject()) {
            const std::string message = str(error, "message");
            if (!message.empty()) return message;
        }
        if (error.isString() && !error.asString().empty()) return error.asString();
        const std::string message = str(body, "message");
        if (!message.empty()) return message;
    }
    if (!fallback.empty()) {
        // bahut lamba body ho to kaat do
        return fallback.size() > 300 ? fallback.substr(0, 300) : fallback;
    }
    return "AI request failed";
}

} // namespace Ai
} // namespace nova
