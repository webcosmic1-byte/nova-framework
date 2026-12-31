// ============================================================
//  tests/Ai/AiClientTest.cpp — Section F, part 1: nova::Ai client core
//
//  Sab kuch OFFLINE: network sirf 127.0.0.1 par (nova::Http::Server ka
//  fake AI endpoint), baaki sab FakeTransport se canned jawab.
// ============================================================

#include <nova/Ai/Client.hpp>
#include <nova/Ai/Conversation.hpp>
#include <nova/Ai/PromptTemplate.hpp>
#include <nova/Ai/Provider.hpp>
#include <nova/Ai/Sse.hpp>
#include <nova/Ai/Stream.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Types.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Test.hpp>

#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace nova;
using namespace nova::Ai;

namespace {

// ============================================================
//  FakeTransport — canned jawab, koi network nahi
// ============================================================
class FakeTransport : public Transport {
public:
    std::vector<TransportRequest> calls;
    std::vector<TransportResponse> replies;      // queue; last wala repeat hota hai

    FakeTransport& reply(const TransportResponse& response)
    {
        replies.push_back(response);
        return *this;
    }

    FakeTransport& replyJson(const std::string& body, int status = 200)
    {
        TransportResponse response;
        response.status = status;
        response.body = body;
        response.headers["Content-Type"] = "application/json";
        return reply(response);
    }

    TransportResponse send(const TransportRequest& request) override
    {
        calls.push_back(request);
        if (replies.empty()) {
            TransportResponse none;
            none.status = 0;
            none.error = "FakeTransport: koi reply nahi diya gaya";
            return none;
        }
        if (replies.size() > 1) {
            TransportResponse out = replies.front();
            replies.erase(replies.begin());
            return out;
        }
        return replies.front();
    }

    std::string lastBody() const
    {
        return calls.empty() ? std::string() : calls.back().body;
    }
};

std::string openAiOkBody(const std::string& text, long long prompt = 10, long long completion = 5)
{
    Json usage = Json::object();
    usage["prompt_tokens"] = prompt;
    usage["completion_tokens"] = completion;
    usage["total_tokens"] = prompt + completion;

    Json message = Json::object();
    message["role"] = "assistant";
    message["content"] = text;

    Json choice = Json::object();
    choice["index"] = 0;
    choice["message"] = message;
    choice["finish_reason"] = "stop";

    Json choices = Json::array();
    choices.pushBack(choice);

    Json body = Json::object();
    body["id"] = "chatcmpl-test";
    body["model"] = "gpt-4o-mini";
    body["choices"] = choices;
    body["usage"] = usage;
    return body.dump();
}

} // namespace

NOVA_TEST_MAIN("nova::Ai client core")
// ============================================================
//  1. Types — provider/role ke naam, Message, ToolDef, Usage
// ============================================================
{
    NOVA_CHECK_STR_EQ(std::string(providerName(Provider::OpenAI)), std::string("openai"));
    NOVA_CHECK_STR_EQ(std::string(providerName(Provider::Anthropic)), std::string("anthropic"));
    NOVA_CHECK_STR_EQ(std::string(providerName(Provider::Gemini)), std::string("gemini"));

    NOVA_CHECK_TRUE(providerFromName("anthropic") == Provider::Anthropic);
    NOVA_CHECK_TRUE(providerFromName("Claude") == Provider::Anthropic);
    NOVA_CHECK_TRUE(providerFromName("gemini") == Provider::Gemini);
    NOVA_CHECK_TRUE(providerFromName("google") == Provider::Gemini);
    NOVA_CHECK_TRUE(providerFromName("openai-compatible") == Provider::OpenAI);
    NOVA_CHECK_TRUE(providerFromName("") == Provider::OpenAI);
    NOVA_CHECK_THROWS(providerFromName("koi-nahi"));

    NOVA_CHECK_STR_EQ(defaultBaseUrl(Provider::OpenAI), "https://api.openai.com/v1");
    NOVA_CHECK_STR_EQ(defaultBaseUrl(Provider::Anthropic), "https://api.anthropic.com/v1");
    NOVA_CHECK_TRUE(defaultBaseUrl(Provider::Gemini).find("generativelanguage.googleapis.com")
                    != std::string::npos);

    NOVA_CHECK_STR_EQ(std::string(roleName(Role::Assistant)), std::string("assistant"));
    NOVA_CHECK_TRUE(roleFromName("tool") == Role::Tool);
    NOVA_CHECK_TRUE(roleFromName("kuch-bhi") == Role::User);

    // ---- Message -> JSON ----
    const Json userJson = Message::user("hello").toJson();
    NOVA_CHECK_STR_EQ(userJson["role"].asString(), "user");
    NOVA_CHECK_STR_EQ(userJson["content"].asString(), "hello");
    NOVA_CHECK_FALSE(userJson.contains("tool_calls"));

    const Json toolJson = Message::tool("call_1", "{\"temp\":31}", "weather").toJson();
    NOVA_CHECK_STR_EQ(toolJson["role"].asString(), "tool");
    NOVA_CHECK_STR_EQ(toolJson["tool_call_id"].asString(), "call_1");
    NOVA_CHECK_STR_EQ(toolJson["name"].asString(), "weather");

    // assistant + tool calls -> content null, tool_calls array
    ToolCall call;
    call.id = "call_9";
    call.name = "get_weather";
    call.arguments = "{\"city\":\"Pune\"}";
    const Json assistantJson = Message::assistantCalls({call}).toJson();
    NOVA_CHECK_STR_EQ(assistantJson["role"].asString(), "assistant");
    NOVA_CHECK_TRUE(assistantJson["content"].isNull());
    NOVA_CHECK_EQ(assistantJson["tool_calls"].size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(assistantJson["tool_calls"][0]["function"]["name"].asString(), "get_weather");
    NOVA_CHECK_STR_EQ(assistantJson["tool_calls"][0]["function"]["arguments"].asString(),
                      "{\"city\":\"Pune\"}");

    // round trip
    const Message back = Message::fromJson(assistantJson);
    NOVA_CHECK_TRUE(back.role == Role::Assistant);
    NOVA_CHECK_EQ(back.toolCalls.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(back.toolCalls[0].id, "call_9");
    NOVA_CHECK_STR_EQ(back.toolCalls[0].arguments, "{\"city\":\"Pune\"}");

    // ---- ToolCall ----
    NOVA_CHECK_STR_EQ(call.argumentsJson()["city"].asString(), "Pune");
    ToolCall broken;
    broken.arguments = "ye json nahi hai";
    NOVA_CHECK_TRUE(broken.argumentsJson().isObject());
    NOVA_CHECK_TRUE(broken.argumentsJson().empty());

    // ---- ToolDef ----
    ToolDef weather("get_weather", "Shehar ka mausam");
    weather.param("city", "string", "Shehar ka naam").param("units", "string", "metric", false);
    const Json schema = weather.schema();
    NOVA_CHECK_STR_EQ(schema["type"].asString(), "object");
    NOVA_CHECK_STR_EQ(schema["properties"]["city"]["type"].asString(), "string");
    NOVA_CHECK_EQ(schema["required"].size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(schema["required"][0].asString(), "city");

    const Json toolDefJson = weather.toJson();
    NOVA_CHECK_STR_EQ(toolDefJson["type"].asString(), "function");
    NOVA_CHECK_STR_EQ(toolDefJson["function"]["name"].asString(), "get_weather");

    const ToolDef parsedTool = ToolDef::fromJson(toolDefJson);
    NOVA_CHECK_STR_EQ(parsedTool.name, "get_weather");
    NOVA_CHECK_EQ(parsedTool.requiredFields.size(), static_cast<std::size_t>(1));

    // ---- Usage ----
    Usage usage;
    usage.promptTokens = 12;
    usage.completionTokens = 8;
    usage.totalTokens = 20;
    const Usage second = usage + usage;
    NOVA_CHECK_EQ(second.totalTokens, 40);
    NOVA_CHECK_EQ(second.promptTokens, 24);

    // OpenAI shape
    const Usage openaiUsage = Usage::fromJson(Json::parse(
        R"({"prompt_tokens":11,"completion_tokens":4,"total_tokens":15})"));
    NOVA_CHECK_EQ(openaiUsage.promptTokens, 11);
    NOVA_CHECK_EQ(openaiUsage.totalTokens, 15);

    // Anthropic shape (total khud nikal aata hai)
    const Usage anthropicUsage =
        Usage::fromJson(Json::parse(R"({"input_tokens":7,"output_tokens":3})"));
    NOVA_CHECK_EQ(anthropicUsage.promptTokens, 7);
    NOVA_CHECK_EQ(anthropicUsage.completionTokens, 3);
    NOVA_CHECK_EQ(anthropicUsage.totalTokens, 10);

    // Gemini shape
    const Usage geminiUsage = Usage::fromJson(Json::parse(
        R"({"promptTokenCount":5,"candidatesTokenCount":6,"totalTokenCount":11})"));
    NOVA_CHECK_EQ(geminiUsage.promptTokens, 5);
    NOVA_CHECK_EQ(geminiUsage.totalTokens, 11);

    // ---- ChatRequest builder ----
    ChatRequest request;
    request.withModel("m1").withTemperature(0.2).withMaxTokens(64).withUser("hi");
    NOVA_CHECK_STR_EQ(request.model, "m1");
    NOVA_CHECK_NEAR(request.temperature, 0.2, 1e-9);
    NOVA_CHECK_EQ(request.maxTokens, 64);
    NOVA_CHECK_EQ(request.messages.size(), static_cast<std::size_t>(1));

    // ChatResponse helpers
    ChatResponse response;
    response.toolCalls.push_back(call);
    NOVA_CHECK_TRUE(response.hasToolCalls());
    NOVA_CHECK_TRUE(response.findToolCall("get_weather") != nullptr);
    NOVA_CHECK_TRUE(response.findToolCall("kuch-nahi") == nullptr);
}

// ============================================================
//  2. SSE parsing — line buffering, [DONE], comments, multi-line data
// ============================================================
{
    // tukdon me feed (line beech me toot rahi hai)
    SseParser parser;
    std::vector<std::string> events;
    parser.setOnEvent([&events](const SseEvent& event) { events.push_back(event.data); });

    parser.feed(std::string("data: {\"a\":1}\n\ndata: {\"b\""));
    NOVA_CHECK_EQ(events.size(), static_cast<std::size_t>(1));      // pehla event poora
    parser.feed(std::string(":2}\n\n"));
    NOVA_CHECK_EQ(events.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(events[1], "{\"b\":2}");

    parser.feed(std::string("data: [DONE]\n\n"));
    NOVA_CHECK_TRUE(parser.done());
    NOVA_CHECK_EQ(events.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_STR_EQ(events[2], "[DONE]");

    // CRLF + comment + event/id fields + multi-line data
    SseParser parser2;
    parser2.feed(std::string(": heartbeat\r\n"));
    parser2.feed(std::string("event: content_block_delta\r\n"));
    parser2.feed(std::string("id: 42\r\n"));
    parser2.feed(std::string("data: line one\r\ndata: line two\r\n\r\n"));
    const std::vector<SseEvent> parsed = parser2.takeEvents();
    NOVA_CHECK_EQ(parsed.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(parsed[0].event, "content_block_delta");
    NOVA_CHECK_STR_EQ(parsed[0].id, "42");
    NOVA_CHECK_STR_EQ(parsed[0].data, "line one\nline two");

    // "data:" bina space ke bhi chalta hai
    SseParser parser3;
    parser3.feed(std::string("data:{\"x\":1}\n\n"));
    const std::vector<SseEvent> noSpace = parser3.takeEvents();
    NOVA_CHECK_EQ(noSpace.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(noSpace[0].data, "{\"x\":1}");

    // poora body ek saath
    const std::vector<SseEvent> all = SseParser::parseAll(
        "data: one\n\ndata: two\n\ndata: [DONE]\n\n");
    NOVA_CHECK_EQ(all.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_TRUE(all[2].isDone());

    // adhura event bina blank line: finish() par bhi nikal aata hai
    SseParser parser4;
    parser4.feed(std::string("data: aadha"));
    NOVA_CHECK_EQ(parser4.pendingCount(), static_cast<std::size_t>(0));
    parser4.finish();
    NOVA_CHECK_EQ(parser4.pendingCount(), static_cast<std::size_t>(1));
}

// ============================================================
//  3. Streaming deltas — OpenAI / Anthropic / Gemini + assembler
// ============================================================
{
    // ---- OpenAI deltas ----
    const StreamDelta d1 = ProviderMapper::parseStreamDelta(
        Provider::OpenAI, Json::parse(R"({"model":"gpt-4o-mini",
            "choices":[{"delta":{"content":"Nam"},"finish_reason":null}]})"));
    NOVA_CHECK_STR_EQ(d1.text, "Nam");
    NOVA_CHECK_STR_EQ(d1.model, "gpt-4o-mini");

    const StreamDelta d2 = ProviderMapper::parseStreamDelta(
        Provider::OpenAI, Json::parse(R"({"choices":[{"delta":{"content":"aste"},
            "finish_reason":"stop"}]})"));
    NOVA_CHECK_STR_EQ(d2.text, "aste");
    NOVA_CHECK_STR_EQ(d2.finishReason, "stop");

    // tool call ka pehla tukda (id + naam) aur arguments ka tukda
    const StreamDelta d3 = ProviderMapper::parseStreamDelta(
        Provider::OpenAI,
        Json::parse(R"({"choices":[{"delta":{"tool_calls":[{"index":0,"id":"call_1",
            "function":{"name":"get_weather","arguments":""}}]}}]})"));
    NOVA_CHECK_EQ(d3.toolCallDeltas.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(d3.toolCallDeltas[0].name, "get_weather");
    NOVA_CHECK_STR_EQ(d3.toolCallDeltas[0].id, "call_1");

    const StreamDelta d4 = ProviderMapper::parseStreamDelta(
        Provider::OpenAI,
        Json::parse(R"({"choices":[{"delta":{"tool_calls":[{"index":0,
            "function":{"arguments":"{\"city\":"}}]}}]})"));
    NOVA_CHECK_STR_EQ(d4.toolCallDeltas[0].argumentsDelta, "{\"city\":");

    // usage wala aakhri chunk (stream_options: include_usage)
    const StreamDelta d5 = ProviderMapper::parseStreamDelta(
        Provider::OpenAI,
        Json::parse(R"({"choices":[],"usage":{"prompt_tokens":9,"completion_tokens":3,
            "total_tokens":12}})"));
    NOVA_CHECK_EQ(d5.usage.totalTokens, 12);

    // ---- assembler: text + tool call jodta hai ----
    StreamAssembler assembler(Provider::OpenAI);
    assembler.add(d1);
    assembler.add(d2);
    assembler.add(d3);
    assembler.add(d4);
    StreamDelta tail;
    tail.toolCallDeltas.push_back(ToolCallDelta{0, "", "", "\"Pune\"}"});
    assembler.add(tail);
    assembler.add(d5);
    StreamDelta done;
    done.done = true;
    assembler.add(done);

    const ChatResponse assembled = assembler.result();
    NOVA_CHECK_STR_EQ(assembled.text, "Namaste");
    NOVA_CHECK_STR_EQ(assembled.finishReason, "stop");
    NOVA_CHECK_EQ(assembled.toolCalls.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(assembled.toolCalls[0].name, "get_weather");
    NOVA_CHECK_STR_EQ(assembled.toolCalls[0].arguments, "{\"city\":\"Pune\"}");
    NOVA_CHECK_STR_EQ(assembled.toolCalls[0].argumentsJson()["city"].asString(), "Pune");
    NOVA_CHECK_EQ(assembled.usage.totalTokens, 12);
    NOVA_CHECK_TRUE(assembler.done());

    // ---- Anthropic deltas ----
    const StreamDelta a1 = ProviderMapper::parseStreamDelta(
        Provider::Anthropic,
        Json::parse(R"({"type":"message_start","message":{"model":"claude-3-5-haiku",
            "usage":{"input_tokens":14,"output_tokens":0}}})"));
    NOVA_CHECK_EQ(a1.usage.promptTokens, 14);
    NOVA_CHECK_STR_EQ(a1.model, "claude-3-5-haiku");

    const StreamDelta a2 = ProviderMapper::parseStreamDelta(
        Provider::Anthropic,
        Json::parse(R"({"type":"content_block_delta","index":0,
            "delta":{"type":"text_delta","text":"Hi"}})"));
    NOVA_CHECK_STR_EQ(a2.text, "Hi");

    const StreamDelta a3 = ProviderMapper::parseStreamDelta(
        Provider::Anthropic,
        Json::parse(R"({"type":"content_block_start","index":1,
            "content_block":{"type":"tool_use","id":"toolu_1","name":"weather"}})"));
    NOVA_CHECK_EQ(a3.toolCallDeltas.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(a3.toolCallDeltas[0].name, "weather");

    const StreamDelta a4 = ProviderMapper::parseStreamDelta(
        Provider::Anthropic,
        Json::parse(R"({"type":"content_block_delta","index":1,
            "delta":{"type":"input_json_delta","partial_json":"{\"city\":\"Pune\"}"}})"));
    NOVA_CHECK_STR_EQ(a4.toolCallDeltas[0].argumentsDelta, "{\"city\":\"Pune\"}");

    const StreamDelta a5 = ProviderMapper::parseStreamDelta(
        Provider::Anthropic,
        Json::parse(R"({"type":"message_delta","delta":{"stop_reason":"end_turn"},
            "usage":{"output_tokens":6}})"));
    NOVA_CHECK_STR_EQ(a5.finishReason, "end_turn");
    NOVA_CHECK_EQ(a5.usage.completionTokens, 6);

    StreamAssembler anthropicAssembler(Provider::Anthropic);
    anthropicAssembler.add(a1);
    anthropicAssembler.add(a2);
    anthropicAssembler.add(a3);
    anthropicAssembler.add(a4);
    anthropicAssembler.add(a5);
    const ChatResponse anthropicResult = anthropicAssembler.result();
    NOVA_CHECK_STR_EQ(anthropicResult.text, "Hi");
    NOVA_CHECK_EQ(anthropicResult.toolCalls.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(anthropicResult.toolCalls[0].name, "weather");
    NOVA_CHECK_STR_EQ(anthropicResult.toolCalls[0].arguments, "{\"city\":\"Pune\"}");
    NOVA_CHECK_EQ(anthropicResult.usage.promptTokens, 14);
    NOVA_CHECK_EQ(anthropicResult.usage.completionTokens, 6);

    // ---- Gemini delta ----
    const StreamDelta g1 = ProviderMapper::parseStreamDelta(
        Provider::Gemini,
        Json::parse(R"({"candidates":[{"content":{"parts":[{"text":"Na"}],"role":"model"}}],
            "usageMetadata":{"promptTokenCount":4,"candidatesTokenCount":1,
            "totalTokenCount":5}})"));
    NOVA_CHECK_STR_EQ(g1.text, "Na");
    NOVA_CHECK_EQ(g1.usage.totalTokens, 5);

    const StreamDelta g2 = ProviderMapper::parseStreamDelta(
        Provider::Gemini,
        Json::parse(R"({"candidates":[{"content":{"parts":[{"functionCall":
            {"name":"weather","args":{"city":"Pune"}}}],"role":"model"},
            "finishReason":"STOP"}]})"));
    NOVA_CHECK_EQ(g2.toolCallDeltas.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(g2.toolCallDeltas[0].name, "weather");
    NOVA_CHECK_STR_EQ(g2.toolCallDeltas[0].argumentsDelta, "{\"city\":\"Pune\"}");
    NOVA_CHECK_STR_EQ(g2.finishReason, "STOP");
}

// ============================================================
//  4. Provider request mapping (OpenAI / Anthropic / Gemini)
// ============================================================
{
    ToolDef weather("get_weather", "mausam");
    weather.param("city", "string", "shehar");

    ChatRequest request;
    request.withModel("m1")
        .withSystem("tum helpful ho")
        .withUser("mausam?")
        .withTemperature(0.3)
        .withMaxTokens(100)
        .withTool(weather)
        .withToolChoice("auto");
    request.extraBody = Json::object();
    request.extraBody["seed"] = 7;

    // ---- OpenAI ----
    const Json openai = ProviderMapper::buildChatBody(Provider::OpenAI, request, "gpt-4o-mini");
    NOVA_CHECK_STR_EQ(openai["model"].asString(), "gpt-4o-mini");
    NOVA_CHECK_EQ(openai["messages"].size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(openai["messages"][0]["role"].asString(), "system");
    NOVA_CHECK_STR_EQ(openai["messages"][1]["content"].asString(), "mausam?");
    NOVA_CHECK_NEAR(openai["temperature"].toDouble(), 0.3, 1e-9);
    NOVA_CHECK_EQ(openai["max_tokens"].toInt(), 100);
    NOVA_CHECK_EQ(openai["tools"].size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(openai["tools"][0]["function"]["name"].asString(), "get_weather");
    NOVA_CHECK_STR_EQ(openai["tool_choice"].asString(), "auto");
    NOVA_CHECK_EQ(openai["seed"].toInt(), 7);
    NOVA_CHECK_FALSE(openai.contains("stream"));

    NOVA_CHECK_STR_EQ(ProviderMapper::chatPath(Provider::OpenAI, "gpt-4o-mini"), "/chat/completions");
    NOVA_CHECK_STR_EQ(ProviderMapper::completionsPath(Provider::OpenAI), "/completions");
    NOVA_CHECK_STR_EQ(ProviderMapper::modelsPath(Provider::OpenAI), "/models");

    // ---- Anthropic ----
    const Json anthropic = ProviderMapper::buildChatBody(Provider::Anthropic, request, "claude-3-5-haiku");
    NOVA_CHECK_STR_EQ(anthropic["model"].asString(), "claude-3-5-haiku");
    NOVA_CHECK_STR_EQ(anthropic["system"].asString(), "tum helpful ho");        // system upar
    NOVA_CHECK_EQ(anthropic["messages"].size(), static_cast<std::size_t>(1));   // system message nahi
    NOVA_CHECK_STR_EQ(anthropic["messages"][0]["role"].asString(), "user");
    NOVA_CHECK_STR_EQ(anthropic["messages"][0]["content"][0]["type"].asString(), "text");
    NOVA_CHECK_STR_EQ(anthropic["messages"][0]["content"][0]["text"].asString(), "mausam?");
    NOVA_CHECK_EQ(anthropic["max_tokens"].toInt(), 100);
    NOVA_CHECK_STR_EQ(anthropic["tools"][0]["name"].asString(), "get_weather");
    NOVA_CHECK_STR_EQ(anthropic["tools"][0]["input_schema"]["type"].asString(), "object");
    NOVA_CHECK_STR_EQ(anthropic["tool_choice"]["type"].asString(), "auto");
    NOVA_CHECK_STR_EQ(ProviderMapper::chatPath(Provider::Anthropic, "x"), "/messages");

    // max_tokens na diya ho to Anthropic par 1024 chala jaata hai
    {
        ChatRequest bare;
        bare.withUser("hi");
        const Json body = ProviderMapper::buildChatBody(Provider::Anthropic, bare, "claude-3-5-haiku");
        NOVA_CHECK_EQ(body["max_tokens"].toInt(), 1024);
        NOVA_CHECK_FALSE(body.contains("system"));
        NOVA_CHECK_FALSE(body.contains("temperature"));
    }

    // Anthropic: tool result -> user message me tool_result block
    {
        ChatRequest toolReq;
        toolReq.withUser("mausam?");
        ToolCall call;
        call.id = "toolu_1";
        call.name = "get_weather";
        call.arguments = "{\"city\":\"Pune\"}";
        toolReq.addMessage(Message::assistantCalls({call}));
        toolReq.addMessage(Message::tool("toolu_1", "{\"temp\":31}", "get_weather"));

        const Json body = ProviderMapper::buildChatBody(Provider::Anthropic, toolReq, "claude");
        NOVA_CHECK_EQ(body["messages"].size(), static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(body["messages"][1]["content"][0]["type"].asString(), "tool_use");
        NOVA_CHECK_STR_EQ(body["messages"][1]["content"][0]["input"]["city"].asString(), "Pune");
        NOVA_CHECK_STR_EQ(body["messages"][2]["content"][0]["type"].asString(), "tool_result");
        NOVA_CHECK_STR_EQ(body["messages"][2]["content"][0]["tool_use_id"].asString(), "toolu_1");
    }

    // ---- Gemini ----
    const Json gemini = ProviderMapper::buildChatBody(Provider::Gemini, request, "gemini-1.5-flash");
    NOVA_CHECK_EQ(gemini["contents"].size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(gemini["contents"][0]["role"].asString(), "user");
    NOVA_CHECK_STR_EQ(gemini["contents"][0]["parts"][0]["text"].asString(), "mausam?");
    NOVA_CHECK_STR_EQ(gemini["systemInstruction"]["parts"][0]["text"].asString(), "tum helpful ho");
    NOVA_CHECK_NEAR(gemini["generationConfig"]["temperature"].toDouble(), 0.3, 1e-9);
    NOVA_CHECK_EQ(gemini["generationConfig"]["maxOutputTokens"].toInt(), 100);
    NOVA_CHECK_STR_EQ(gemini["tools"][0]["functionDeclarations"][0]["name"].asString(), "get_weather");
    NOVA_CHECK_STR_EQ(gemini["toolConfig"]["functionCallingConfig"]["mode"].asString(), "AUTO");
    NOVA_CHECK_STR_EQ(ProviderMapper::chatPath(Provider::Gemini, "gemini-1.5-flash"),
                      "/models/gemini-1.5-flash:generateContent");
    NOVA_CHECK_STR_EQ(ProviderMapper::streamChatPath(Provider::Gemini, "gemini-1.5-flash"),
                      "/models/gemini-1.5-flash:streamGenerateContent?alt=sse");

    // Gemini: assistant -> role "model", tool result -> functionResponse
    {
        ChatRequest toolReq;
        toolReq.withUser("mausam?");
        ToolCall call;
        call.id = "gemini_call_0";
        call.name = "get_weather";
        call.arguments = "{\"city\":\"Pune\"}";
        toolReq.addMessage(Message::assistantCalls({call}));
        toolReq.addMessage(Message::tool("gemini_call_0", "{\"temp\":31}", "get_weather"));

        const Json body = ProviderMapper::buildChatBody(Provider::Gemini, toolReq, "gemini-1.5-flash");
        NOVA_CHECK_EQ(body["contents"].size(), static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(body["contents"][1]["role"].asString(), "model");
        NOVA_CHECK_STR_EQ(body["contents"][1]["parts"][0]["functionCall"]["name"].asString(),
                          "get_weather");
        NOVA_CHECK_STR_EQ(body["contents"][2]["parts"][0]["functionResponse"]["name"].asString(),
                          "get_weather");
        NOVA_CHECK_EQ(body["contents"][2]["parts"][0]["functionResponse"]["response"]["result"]["temp"]
                          .toInt(),
                      31);
    }

    // ---- headers ----
    const auto openaiHeaders = ProviderMapper::headers(Provider::OpenAI, "sk-1", "org-9", "");
    NOVA_CHECK_STR_EQ(openaiHeaders.at("Authorization"), "Bearer sk-1");
    NOVA_CHECK_STR_EQ(openaiHeaders.at("OpenAI-Organization"), "org-9");
    NOVA_CHECK_STR_EQ(openaiHeaders.at("Content-Type"), "application/json");

    const auto anthropicHeaders = ProviderMapper::headers(Provider::Anthropic, "k-2", "", "");
    NOVA_CHECK_STR_EQ(anthropicHeaders.at("x-api-key"), "k-2");
    NOVA_CHECK_STR_EQ(anthropicHeaders.at("anthropic-version"), "2023-06-01");

    const auto geminiHeaders = ProviderMapper::headers(Provider::Gemini, "g-3", "", "");
    NOVA_CHECK_STR_EQ(geminiHeaders.at("x-goog-api-key"), "g-3");
}

// ============================================================
//  5. Provider response parsing
// ============================================================
{
    // ---- OpenAI: text + tool calls + usage ----
    const ChatResponse openai = ProviderMapper::parseChatResponse(Provider::OpenAI, Json::parse(R"({
        "id":"chatcmpl-1","model":"gpt-4o-mini",
        "choices":[{"index":0,"finish_reason":"tool_calls","message":{"role":"assistant",
            "content":"ek second...","tool_calls":[{"id":"call_a","type":"function",
            "function":{"name":"get_weather","arguments":"{\"city\":\"Pune\"}"}}]}}],
        "usage":{"prompt_tokens":20,"completion_tokens":8,"total_tokens":28}})"));
    NOVA_CHECK_STR_EQ(openai.text, "ek second...");
    NOVA_CHECK_STR_EQ(openai.finishReason, "tool_calls");
    NOVA_CHECK_EQ(openai.toolCalls.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(openai.toolCalls[0].name, "get_weather");
    NOVA_CHECK_STR_EQ(openai.toolCalls[0].id, "call_a");
    NOVA_CHECK_EQ(openai.usage.totalTokens, 28);
    NOVA_CHECK_STR_EQ(openai.model, "gpt-4o-mini");

    // content blocks array wala OpenAI-compatible jawab
    const ChatResponse blocks = ProviderMapper::parseChatResponse(Provider::OpenAI, Json::parse(R"({
        "choices":[{"message":{"role":"assistant",
            "content":[{"type":"text","text":"hel"},{"type":"text","text":"lo"}]}}]})"));
    NOVA_CHECK_STR_EQ(blocks.text, "hello");
    NOVA_CHECK_FALSE(blocks.hasToolCalls());

    // ---- Anthropic ----
    const ChatResponse anthropic = ProviderMapper::parseChatResponse(Provider::Anthropic, Json::parse(R"({
        "id":"msg_1","model":"claude-3-5-haiku","stop_reason":"tool_use",
        "content":[{"type":"text","text":"dekhta hoon"},
                   {"type":"tool_use","id":"toolu_1","name":"get_weather","input":{"city":"Pune"}}],
        "usage":{"input_tokens":16,"output_tokens":9}})"));
    NOVA_CHECK_STR_EQ(anthropic.text, "dekhta hoon");
    NOVA_CHECK_STR_EQ(anthropic.finishReason, "tool_use");
    NOVA_CHECK_EQ(anthropic.toolCalls.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(anthropic.toolCalls[0].name, "get_weather");
    NOVA_CHECK_STR_EQ(anthropic.toolCalls[0].argumentsJson()["city"].asString(), "Pune");
    NOVA_CHECK_EQ(anthropic.usage.promptTokens, 16);
    NOVA_CHECK_EQ(anthropic.usage.totalTokens, 25);

    // ---- Gemini ----
    const ChatResponse gemini = ProviderMapper::parseChatResponse(Provider::Gemini, Json::parse(R"({
        "modelVersion":"gemini-1.5-flash",
        "candidates":[{"content":{"role":"model","parts":[{"text":"namaste"}]},
                       "finishReason":"STOP"}],
        "usageMetadata":{"promptTokenCount":6,"candidatesTokenCount":2,"totalTokenCount":8}})"));
    NOVA_CHECK_STR_EQ(gemini.text, "namaste");
    NOVA_CHECK_STR_EQ(gemini.finishReason, "STOP");
    NOVA_CHECK_EQ(gemini.usage.totalTokens, 8);

    const ChatResponse geminiCall = ProviderMapper::parseChatResponse(Provider::Gemini, Json::parse(R"({
        "candidates":[{"content":{"role":"model","parts":[
            {"functionCall":{"name":"get_weather","args":{"city":"Pune"}}}]}}]})"));
    NOVA_CHECK_EQ(geminiCall.toolCalls.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(geminiCall.toolCalls[0].name, "get_weather");
    NOVA_CHECK_STR_EQ(geminiCall.toolCalls[0].argumentsJson()["city"].asString(), "Pune");

    // ---- error body se message ----
    NOVA_CHECK_STR_EQ(ProviderMapper::errorMessage(
                          Json::parse(R"({"error":{"message":"rate limit ho gaya"}})"), "raw"),
                      "rate limit ho gaya");
    NOVA_CHECK_STR_EQ(ProviderMapper::errorMessage(Json(), "raw text"), "raw text");

    // ---- models list ----
    const std::vector<std::string> openaiModels = ProviderMapper::parseModels(
        Provider::OpenAI, Json::parse(R"({"data":[{"id":"gpt-4o"},{"id":"gpt-4o-mini"}]})"));
    NOVA_CHECK_EQ(openaiModels.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(openaiModels[1], "gpt-4o-mini");

    const std::vector<std::string> geminiModels = ProviderMapper::parseModels(
        Provider::Gemini, Json::parse(R"({"models":[{"name":"models/gemini-1.5-flash"}]})"));
    NOVA_CHECK_EQ(geminiModels.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(geminiModels[0], "gemini-1.5-flash");
}

// ============================================================
//  6. Client + FakeTransport — chat, headers, usage accounting
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(openAiOkBody("Namaste!", 10, 5));
    fake->replyJson(openAiOkBody("Fir se!", 7, 3));

    AiConfig config;
    config.apiKey = "sk-test";
    config.organization = "org-nova";
    config.model = "gpt-4o-mini";
    config.baseUrl = "http://127.0.0.1:9999/v1";
    config.timeoutSeconds = 7;
    config.temperature = 0.4;

    AiClient ai(config);
    ai.setTransport(fake);

    ChatRequest request;
    request.withUser("namaste");
    const ChatResponse first = ai.chat(request);
    NOVA_CHECK_STR_EQ(first.text, "Namaste!");
    NOVA_CHECK_EQ(first.usage.promptTokens, 10);
    NOVA_CHECK_EQ(first.usage.completionTokens, 5);
    NOVA_CHECK_EQ(first.usage.totalTokens, 15);

    // request kahan gayi
    NOVA_CHECK_EQ(fake->calls.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(fake->calls[0].url, "http://127.0.0.1:9999/v1/chat/completions");
    NOVA_CHECK_STR_EQ(fake->calls[0].method, "POST");
    NOVA_CHECK_STR_EQ(fake->calls[0].headers.at("Authorization"), "Bearer sk-test");
    NOVA_CHECK_STR_EQ(fake->calls[0].headers.at("OpenAI-Organization"), "org-nova");
    NOVA_CHECK_EQ(fake->calls[0].timeoutSeconds, 7);
    NOVA_CHECK_FALSE(fake->calls[0].header("Accept").empty());

    // body: config ka model + temperature default, request ka message
    const Json sent = Json::parse(fake->calls[0].body);
    NOVA_CHECK_STR_EQ(sent["model"].asString(), "gpt-4o-mini");
    NOVA_CHECK_STR_EQ(sent["messages"][0]["content"].asString(), "namaste");
    NOVA_CHECK_NEAR(sent["temperature"].toDouble(), 0.4, 1e-9);

    // doosri call + usage ka jod
    NOVA_CHECK_STR_EQ(ai.chat("fir se").text, "Fir se!");
    NOVA_CHECK_EQ(ai.totalUsage().promptTokens, 17);
    NOVA_CHECK_EQ(ai.totalUsage().completionTokens, 8);
    NOVA_CHECK_EQ(ai.totalUsage().totalTokens, 25);
    NOVA_CHECK_EQ(ai.lastUsage().totalTokens, 10);
    NOVA_CHECK_EQ(ai.requestCount(), static_cast<std::size_t>(2));

    ai.resetUsage();
    NOVA_CHECK_EQ(ai.totalUsage().totalTokens, 0);
    NOVA_CHECK_EQ(ai.requestCount(), static_cast<std::size_t>(0));
}

// ============================================================
//  7. Retry + backoff + error handling
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"error":{"message":"server garam hai"}})", 500);
    fake->replyJson(R"({"error":{"message":"rate limit"}})", 429);
    fake->replyJson(openAiOkBody("teesri baar theek", 4, 2));

    AiClient ai;
    ai.setApiKey("sk-test").setBaseUrl("http://127.0.0.1:9999/v1").setRetries(2, 1);
    ai.setTransport(fake);

    const ChatResponse response = ai.chat("retry karo");
    NOVA_CHECK_STR_EQ(response.text, "teesri baar theek");
    NOVA_CHECK_EQ(fake->calls.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_EQ(ai.retryCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(ai.requestCount(), static_cast<std::size_t>(3));

    // ---- 400 par retry nahi ----
    auto bad = std::make_shared<FakeTransport>();
    bad->replyJson(R"({"error":{"message":"galat model"}})", 400);
    AiClient ai2;
    ai2.setRetries(3, 1).setTransport(bad);
    bool threw = false;
    std::string message;
    int status = 0;
    try {
        ai2.chat("hello");
    } catch (const AiError& error) {
        threw = true;
        message = error.what();
        status = error.status();
        NOVA_CHECK_FALSE(error.retryable());
    }
    NOVA_CHECK_TRUE(threw);
    NOVA_CHECK_EQ(status, 400);
    NOVA_CHECK_TRUE(message.find("galat model") != std::string::npos);
    NOVA_CHECK_EQ(bad->calls.size(), static_cast<std::size_t>(1));      // sirf ek koshish

    // ---- network error (status 0) bhi retry hota hai ----
    auto offline = std::make_shared<FakeTransport>();
    TransportResponse dead;
    dead.status = 0;
    dead.error = "connection refused";
    offline->reply(dead).reply(dead);
    AiClient ai3;
    ai3.setRetries(1, 1).setTransport(offline);
    threw = false;
    try {
        ai3.chat("hello");
    } catch (const AiError& error) {
        threw = true;
        NOVA_CHECK_TRUE(error.retryable());
    }
    NOVA_CHECK_TRUE(threw);
    NOVA_CHECK_EQ(offline->calls.size(), static_cast<std::size_t>(2));

    // ---- JSON toota hua aaya to bhi error ----
    auto broken = std::make_shared<FakeTransport>();
    broken->replyJson("ye json nahi hai", 200);
    AiClient ai4;
    ai4.setTransport(broken);
    NOVA_CHECK_THROWS(ai4.chat("hello"));
}

// ============================================================
//  8. Rate limiter (client-side token bucket)
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(openAiOkBody("ok", 1, 1));

    AiClient ai;
    ai.setTransport(fake).setBaseUrl("http://127.0.0.1:9999/v1");
    ai.setRateLimit(50.0, 1);          // 50 rps, burst 1 -> har call ke beech ~20ms

    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 3; ++i) ai.chat("hi");
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now() - start)
                               .count();

    NOVA_CHECK_EQ(fake->calls.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_GE(elapsedMs, static_cast<long long>(30));      // 2 gaps * 20ms
    NOVA_CHECK_LE(elapsedMs, static_cast<long long>(2000));    // bas zyada na ho

    // rate limit off -> turant
    AiClient fast;
    fast.setTransport(fake).setBaseUrl("http://127.0.0.1:9999/v1");
    const auto start2 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5; ++i) fast.chat("hi");
    const auto elapsed2 = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - start2)
                              .count();
    NOVA_CHECK_LT(elapsed2, static_cast<long long>(500));
}

// ============================================================
//  9. Legacy completions + models
// ============================================================
{
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"id":"cmpl-1","model":"gpt-3.5-turbo-instruct",
        "choices":[{"index":0,"text":"ek kahani","finish_reason":"stop"}],
        "usage":{"prompt_tokens":3,"completion_tokens":4,"total_tokens":7}})");
    fake->replyJson(R"({"data":[{"id":"gpt-4o"},{"id":"gpt-4o-mini"}]})");

    AiClient ai;
    ai.setTransport(fake).setApiKey("sk-1").setBaseUrl("http://127.0.0.1:9999/v1");
    ai.setModel("gpt-3.5-turbo-instruct");

    const ChatResponse completed = ai.complete("ek kahani sunao");
    NOVA_CHECK_STR_EQ(completed.text, "ek kahani");
    NOVA_CHECK_EQ(completed.usage.totalTokens, 7);
    NOVA_CHECK_STR_EQ(fake->calls[0].url, "http://127.0.0.1:9999/v1/completions");
    const Json completionBody = Json::parse(fake->calls[0].body);
    NOVA_CHECK_STR_EQ(completionBody["prompt"].asString(), "ek kahani sunao");
    NOVA_CHECK_STR_EQ(completionBody["model"].asString(), "gpt-3.5-turbo-instruct");

    const std::vector<std::string> list = ai.models();
    NOVA_CHECK_EQ(list.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(list[0], "gpt-4o");
    NOVA_CHECK_STR_EQ(fake->calls[1].method, "GET");
    NOVA_CHECK_STR_EQ(fake->calls[1].url, "http://127.0.0.1:9999/v1/models");

    // legacy completions Anthropic par nahi hota
    AiClient anthropic;
    anthropic.setProvider(Provider::Anthropic).setTransport(fake);
    NOVA_CHECK_THROWS(anthropic.complete("kuch"));
}

// ============================================================
//  10. Streaming through the client (SSE body from FakeTransport)
// ============================================================
{
    const std::string sse =
        "data: {\"model\":\"gpt-4o-mini\",\"choices\":[{\"delta\":{\"content\":\"Nam\"}}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"as\"}}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"te\"}}]}\n\n"
        "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}]}\n\n"
        "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":8,\"completion_tokens\":3,"
        "\"total_tokens\":11}}\n\n"
        "data: [DONE]\n\n";

    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(sse, 200);

    AiClient ai;
    ai.setTransport(fake).setApiKey("sk-1").setBaseUrl("http://127.0.0.1:9999/v1");

    std::vector<std::string> deltas;
    ChatRequest request;
    request.withUser("namaste");
    const ChatResponse response = ai.chatStream(request, [&deltas](const std::string& delta) {
        deltas.push_back(delta);
    });

    NOVA_CHECK_EQ(deltas.size(), static_cast<std::size_t>(3));
    NOVA_CHECK_STR_EQ(deltas[0], "Nam");
    NOVA_CHECK_STR_EQ(deltas[2], "te");
    NOVA_CHECK_STR_EQ(response.text, "Namaste");
    NOVA_CHECK_STR_EQ(response.finishReason, "stop");
    NOVA_CHECK_EQ(response.usage.totalTokens, 11);
    NOVA_CHECK_EQ(ai.lastUsage().totalTokens, 11);

    // body me stream:true gaya, aur Accept header badla
    const Json sent = Json::parse(fake->calls[0].body);
    NOVA_CHECK_TRUE(sent["stream"].toBool());
    NOVA_CHECK_STR_EQ(fake->calls[0].header("Accept"), "text/event-stream");

    // full-text helper
    auto fake2 = std::make_shared<FakeTransport>();
    fake2->replyJson(sse, 200);
    AiClient ai2;
    ai2.setTransport(fake2).setBaseUrl("http://127.0.0.1:9999/v1");
    const std::string whole = ai2.chatStreamText("namaste");
    NOVA_CHECK_STR_EQ(whole, "Namaste");

    // streaming par error status -> throw
    auto failing = std::make_shared<FakeTransport>();
    failing->replyJson(R"({"error":{"message":"stream nahi chalega"}})", 500);
    AiClient ai3;
    ai3.setTransport(failing).setRetries(0).setBaseUrl("http://127.0.0.1:9999/v1");
    NOVA_CHECK_THROWS(ai3.chatStream(request, nullptr));
}

// ============================================================
//  11. Tool calling loop
// ============================================================
{
    // pehla jawab: model ne tool maanga; doosra: final text
    const std::string toolReply = R"({"id":"chatcmpl-2","model":"gpt-4o-mini",
        "choices":[{"index":0,"finish_reason":"tool_calls","message":{"role":"assistant",
        "content":null,"tool_calls":[
            {"id":"call_1","type":"function","function":{"name":"get_weather",
             "arguments":"{\"city\":\"Pune\"}"}},
            {"id":"call_2","type":"function","function":{"name":"get_weather",
             "arguments":"{\"city\":\"Delhi\"}"}}]}}],
        "usage":{"prompt_tokens":30,"completion_tokens":12,"total_tokens":42}})";

    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(toolReply, 200);
    fake->replyJson(openAiOkBody("Pune 31C, Delhi 29C", 50, 8));

    AiClient ai;
    ai.setTransport(fake).setApiKey("sk-1").setBaseUrl("http://127.0.0.1:9999/v1");

    ToolDef weather("get_weather", "mausam batao");
    weather.param("city", "string", "shehar ka naam");

    ChatRequest request;
    request.withUser("Pune aur Delhi ka mausam?").withTool(weather);

    int handlerCalls = 0;
    std::vector<std::string> cities;
    const ChatResponse response = ai.chatWithTools(request, [&](const ToolCall& call) -> Json {
        ++handlerCalls;
        const std::string city = call.argumentsJson().value("city", Json("")).asString();
        cities.push_back(city);
        Json result = Json::object();
        result["temp"] = city == "Pune" ? 31 : 29;
        result["city"] = city;
        return result;
    });

    NOVA_CHECK_STR_EQ(response.text, "Pune 31C, Delhi 29C");
    NOVA_CHECK_FALSE(response.hasToolCalls());
    NOVA_CHECK_EQ(handlerCalls, 2);
    NOVA_CHECK_STR_EQ(cities[0], "Pune");
    NOVA_CHECK_STR_EQ(cities[1], "Delhi");
    NOVA_CHECK_EQ(fake->calls.size(), static_cast<std::size_t>(2));

    // doosri request me assistant ka tool_calls + dono tool results gaye
    const Json second = Json::parse(fake->calls[1].body);
    NOVA_CHECK_EQ(second["messages"].size(), static_cast<std::size_t>(4));   // user, assistant, tool, tool
    NOVA_CHECK_STR_EQ(second["messages"][1]["role"].asString(), "assistant");
    NOVA_CHECK_EQ(second["messages"][1]["tool_calls"].size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(second["messages"][2]["role"].asString(), "tool");
    NOVA_CHECK_STR_EQ(second["messages"][2]["tool_call_id"].asString(), "call_1");
    NOVA_CHECK_STR_EQ(second["messages"][2]["name"].asString(), "get_weather");
    NOVA_CHECK_EQ(second["messages"][2]["content"].asString().find("\"temp\":31")
                      != std::string::npos,
                  true);
    NOVA_CHECK_STR_EQ(second["messages"][3]["tool_call_id"].asString(), "call_2");

    // tools ki definition bhi request me gayi
    NOVA_CHECK_EQ(second["tools"].size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(second["tools"][0]["function"]["name"].asString(), "get_weather");

    // handler nahi diya -> error
    auto fake2 = std::make_shared<FakeTransport>();
    fake2->replyJson(toolReply, 200);
    AiClient ai2;
    ai2.setTransport(fake2).setBaseUrl("http://127.0.0.1:9999/v1");
    NOVA_CHECK_THROWS(ai2.chatWithTools(request, nullptr));

    // maxRounds: model bar bar tool maange to loop ruk jaata hai
    auto looped = std::make_shared<FakeTransport>();
    looped->replyJson(toolReply, 200);
    AiClient ai3;
    ai3.setTransport(looped).setBaseUrl("http://127.0.0.1:9999/v1");
    const ChatResponse limited = ai3.chatWithTools(
        request, [](const ToolCall&) { return Json::object(); }, 2);
    NOVA_CHECK_TRUE(limited.hasToolCalls());
    NOVA_CHECK_EQ(looped->calls.size(), static_cast<std::size_t>(2));
}

// ============================================================
//  12. Anthropic + Gemini through the client (URLs, headers, mapping)
// ============================================================
{
    // ---- Anthropic ----
    auto fake = std::make_shared<FakeTransport>();
    fake->replyJson(R"({"id":"msg_1","model":"claude-3-5-haiku","stop_reason":"end_turn",
        "content":[{"type":"text","text":"Namaste"}],
        "usage":{"input_tokens":12,"output_tokens":4}})");

    AiConfig config;
    config.provider = Provider::Anthropic;
    config.apiKey = "sk-ant";
    config.model = "claude-3-5-haiku";
    config.baseUrl = "http://127.0.0.1:9999/v1";

    AiClient anthropic(config);
    anthropic.setTransport(fake);

    ChatRequest request;
    request.withSystem("tum helpful ho").withUser("namaste");
    const ChatResponse response = anthropic.chat(request);
    NOVA_CHECK_STR_EQ(response.text, "Namaste");
    NOVA_CHECK_EQ(response.usage.totalTokens, 16);

    NOVA_CHECK_STR_EQ(fake->calls[0].url, "http://127.0.0.1:9999/v1/messages");
    NOVA_CHECK_STR_EQ(fake->calls[0].headers.at("x-api-key"), "sk-ant");
    NOVA_CHECK_STR_EQ(fake->calls[0].headers.at("anthropic-version"), "2023-06-01");
    NOVA_CHECK_FALSE(fake->calls[0].headers.count("Authorization") > 0);
    const Json anthropicBody = Json::parse(fake->calls[0].body);
    NOVA_CHECK_STR_EQ(anthropicBody["system"].asString(), "tum helpful ho");
    NOVA_CHECK_EQ(anthropicBody["messages"].size(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(anthropicBody["max_tokens"].toInt(), 1024);

    // ---- Gemini ----
    auto geminiFake = std::make_shared<FakeTransport>();
    geminiFake->replyJson(R"({"candidates":[{"content":{"role":"model","parts":[
        {"text":"Namaste"}]},"finishReason":"STOP"}],
        "usageMetadata":{"promptTokenCount":5,"candidatesTokenCount":2,"totalTokenCount":7}})");

    AiConfig geminiConfig;
    geminiConfig.provider = Provider::Gemini;
    geminiConfig.apiKey = "gm-key";
    geminiConfig.model = "gemini-1.5-flash";
    geminiConfig.baseUrl = "http://127.0.0.1:9999/v1beta";

    AiClient gemini(geminiConfig);
    gemini.setTransport(geminiFake);
    const ChatResponse geminiResponse = gemini.chat(request);
    NOVA_CHECK_STR_EQ(geminiResponse.text, "Namaste");
    NOVA_CHECK_EQ(geminiResponse.usage.totalTokens, 7);
    NOVA_CHECK_STR_EQ(geminiFake->calls[0].url,
                      "http://127.0.0.1:9999/v1beta/models/gemini-1.5-flash:generateContent");
    NOVA_CHECK_STR_EQ(geminiFake->calls[0].headers.at("x-goog-api-key"), "gm-key");
    const Json geminiBody = Json::parse(geminiFake->calls[0].body);
    NOVA_CHECK_STR_EQ(geminiBody["systemInstruction"]["parts"][0]["text"].asString(),
                      "tum helpful ho");
}

// ============================================================
//  13. PromptTemplate — substitution, escaping, defaults, filters,
//      conditionals, loops, comments, strict mode
// ============================================================
{
    PromptTemplate tpl("Tum {{role}} ho, naam {{name}}.");
    tpl.set("role", "teacher").set("name", "Nova");
    NOVA_CHECK_STR_EQ(tpl.render(), "Tum teacher ho, naam Nova.");
    NOVA_CHECK_EQ(tpl.variables().size(), static_cast<std::size_t>(2));
    NOVA_CHECK_FALSE(tpl.hasMissingVariables());

    // spaces around the name bhi chalte hain
    PromptTemplate spaced("{{ name }}!");
    spaced.set("name", "Nova");
    NOVA_CHECK_STR_EQ(spaced.render(), "Nova!");

    // ---- escaping ----
    PromptTemplate escaped("<b>{{text}}</b>");
    escaped.set("text", "<script>alert(\"x\")</script>");
    NOVA_CHECK_STR_EQ(escaped.render(), "<b>&lt;script&gt;alert(&quot;x&quot;)&lt;/script&gt;</b>");
    escaped.setEscapeMode(PromptTemplate::EscapeMode::None);
    NOVA_CHECK_STR_EQ(escaped.render(), "<b><script>alert(\"x\")</script></b>");

    // triple braces = hamesha raw
    PromptTemplate raw("{{{text}}}");
    raw.set("text", "<i>x</i> & y");
    NOVA_CHECK_STR_EQ(raw.render(), "<i>x</i> & y");

    // ---- defaults + filters ----
    PromptTemplate filtered("Hi {{name | default:\"anon\"}} ({{count | upper}})");
    filtered.set("count", "abc");
    NOVA_CHECK_STR_EQ(filtered.render(), "Hi anon (ABC)");
    filtered.setDefault("name", "guest");
    NOVA_CHECK_STR_EQ(filtered.render(), "Hi guest (ABC)");
    filtered.set("name", "Nova");
    NOVA_CHECK_STR_EQ(filtered.render(), "Hi Nova (ABC)");

    // ---- dotted path + missing ----
    PromptTemplate dotted("{{user.city}}/{{kuchNahi}}");
    Json user = Json::object();
    user["city"] = "Pune";
    dotted.set("user", user);
    NOVA_CHECK_STR_EQ(dotted.render(), "Pune/");
    NOVA_CHECK_TRUE(dotted.hasMissingVariables());
    NOVA_CHECK_EQ(dotted.missingVariables().size(), static_cast<std::size_t>(1));

    // ---- numbers / bool ----
    PromptTemplate typed("n={{n}} b={{b}}");
    typed.set("n", 42).set("b", true);
    NOVA_CHECK_STR_EQ(typed.render(), "n=42 b=true");

    // ---- if / else / unless ----
    PromptTemplate cond("{{#if premium}}VIP{{else}}free{{/if}}");
    cond.set("premium", true);
    NOVA_CHECK_STR_EQ(cond.render(), "VIP");
    cond.set("premium", false);
    NOVA_CHECK_STR_EQ(cond.render(), "free");
    cond.set("premium", 0);
    NOVA_CHECK_STR_EQ(cond.render(), "free");
    cond.set("premium", "haan");
    NOVA_CHECK_STR_EQ(cond.render(), "VIP");

    PromptTemplate negated("{{#if !premium}}sirf free{{/if}}");
    negated.set("premium", false);
    NOVA_CHECK_STR_EQ(negated.render(), "sirf free");
    negated.set("premium", true);
    NOVA_CHECK_STR_EQ(negated.render(), "");

    PromptTemplate unless("{{#unless admin}}guest{{/unless}}");
    unless.set("admin", false);
    NOVA_CHECK_STR_EQ(unless.render(), "guest");

    // ---- each (array of strings) ----
    PromptTemplate loop("{{#each items}}{{@index}}:{{this}} {{/each}}");
    Json items = Json::array();
    items.pushBack("a");
    items.pushBack("b");
    loop.set("items", items);
    NOVA_CHECK_STR_EQ(loop.render(), "0:a 1:b ");

    // ---- each (array of objects) + nested var ----
    PromptTemplate objects("{{#each users}}{{name}}({{age}});{{/each}}");
    Json users = Json::array();
    Json first = Json::object();
    first["name"] = "Nova";
    first["age"] = 3;
    Json second = Json::object();
    second["name"] = "Ai";
    second["age"] = 1;
    users.pushBack(first);
    users.pushBack(second);
    objects.set("users", users);
    NOVA_CHECK_STR_EQ(objects.render(), "Nova(3);Ai(1);");

    // ---- each empty -> else ----
    PromptTemplate emptyLoop("{{#each items}}x{{else}}kuch nahi{{/each}}");
    emptyLoop.set("items", Json::array());
    NOVA_CHECK_STR_EQ(emptyLoop.render(), "kuch nahi");

    // ---- comment ----
    PromptTemplate comment("a{{! ye comment hai }}b");
    NOVA_CHECK_STR_EQ(comment.render(), "ab");

    // ---- strict mode ----
    PromptTemplate strictTpl("{{diya}} {{nahiDiya}}");
    strictTpl.set("diya", "haan").strict();
    NOVA_CHECK_THROWS(strictTpl.render());
    strictTpl.set("nahiDiya", "ab diya");
    NOVA_CHECK_STR_EQ(strictTpl.render(), "haan ab diya");

    // ---- static renderString ----
    const Json vars = Json::parse(R"({"a":"<x>","b":"2"})");
    NOVA_CHECK_STR_EQ(PromptTemplate::renderString("{{a}}|{{b}}", vars), "&lt;x&gt;|2");
    NOVA_CHECK_STR_EQ(PromptTemplate::renderString("{{a}}|{{b}}", vars,
                                                   PromptTemplate::EscapeMode::None),
                      "<x>|2");
    NOVA_CHECK_STR_EQ(PromptTemplate::htmlEscape("a<b>&\"'"), "a&lt;b&gt;&amp;&quot;&#39;");

    // unknown filter -> error
    PromptTemplate badFilter("{{a | kuchNahi}}");
    badFilter.set("a", "x");
    NOVA_CHECK_THROWS(badFilter.render());
}

// ============================================================
//  14. ChatPromptBuilder — system + few-shot + user -> messages
// ============================================================
{
    ChatPromptBuilder builder;
    builder.system("Tum {{lang}} me jawab do.")
        .example("2+2?", "4")
        .example("3+3?", "6")
        .user("{{question}}")
        .set("lang", "Hindi")
        .set("question", "5+5?");

    const std::vector<Message> messages = builder.build();
    NOVA_CHECK_EQ(messages.size(), static_cast<std::size_t>(6));      // system + 2 few-shot + user
    NOVA_CHECK_TRUE(messages[0].role == Role::System);
    NOVA_CHECK_STR_EQ(messages[0].content, "Tum Hindi me jawab do.");
    NOVA_CHECK_TRUE(messages[1].role == Role::User);
    NOVA_CHECK_STR_EQ(messages[1].content, "2+2?");
    NOVA_CHECK_TRUE(messages[2].role == Role::Assistant);
    NOVA_CHECK_STR_EQ(messages[2].content, "4");
    NOVA_CHECK_STR_EQ(messages[3].content, "3+3?");
    NOVA_CHECK_STR_EQ(messages[4].content, "6");
    NOVA_CHECK_STR_EQ(messages[5].content, "5+5?");

    const ChatRequest request = builder.toRequest("gpt-4o-mini");
    NOVA_CHECK_STR_EQ(request.model, "gpt-4o-mini");
    NOVA_CHECK_EQ(request.messages.size(), static_cast<std::size_t>(6));

    // escaping builder me bhi lagta hai
    ChatPromptBuilder safe;
    safe.user("naam: {{n}}").set("n", "<Nova>").setEscapeMode(PromptTemplate::EscapeMode::None);
    NOVA_CHECK_STR_EQ(safe.build()[0].content, "naam: <Nova>");
}

// ============================================================
//  15. Conversation — turns, budget trimming, JSON round trip
// ============================================================
{
    Conversation chat("tum helpful ho");
    NOVA_CHECK_STR_EQ(chat.systemPrompt(), "tum helpful ho");

    chat.addUser("q1").addAssistant("a1").addUser("q2").addAssistant("a2");
    NOVA_CHECK_EQ(chat.messageCount(), static_cast<std::size_t>(4));

    const std::vector<Message> forRequest = chat.requestMessages();
    NOVA_CHECK_EQ(forRequest.size(), static_cast<std::size_t>(5));
    NOVA_CHECK_TRUE(forRequest[0].role == Role::System);
    NOVA_CHECK_STR_EQ(forRequest[0].content, "tum helpful ho");
    NOVA_CHECK_STR_EQ(forRequest[1].content, "q1");

    const ChatRequest request = chat.toRequest("gpt-4o-mini");
    NOVA_CHECK_EQ(request.messages.size(), static_cast<std::size_t>(5));

    // system message add() se bhi system prompt me hi jaata hai
    chat.add(Message::system("aur seedha jawab do"));
    NOVA_CHECK_EQ(chat.messageCount(), static_cast<std::size_t>(4));
    NOVA_CHECK_TRUE(chat.systemPrompt().find("aur seedha jawab do") != std::string::npos);

    // ---- token andaza ----
    NOVA_CHECK_EQ(Conversation::estimateTokens("abcdefgh"), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(Conversation::estimateTokens(""), static_cast<std::size_t>(0));
    NOVA_CHECK_TRUE(chat.approximateTokens() > 0);

    // ---- trim: message budget ----
    chat.trim(2);
    NOVA_CHECK_EQ(chat.messageCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(chat.messages()[0].content, "q2");
    NOVA_CHECK_STR_EQ(chat.messages()[1].content, "a2");

    // ---- trim: token budget ----
    Conversation tokens("s");
    for (int i = 0; i < 20; ++i) tokens.addUser("ye ek lamba message hai number " + std::to_string(i));
    const std::size_t before = tokens.approximateTokens();
    tokens.trim(0, 60);
    NOVA_CHECK_TRUE(tokens.approximateTokens() <= before);
    NOVA_CHECK_TRUE(tokens.messageCount() < static_cast<std::size_t>(20));
    NOVA_CHECK_TRUE(tokens.messageCount() > 0);
    NOVA_CHECK_TRUE(tokens.systemPrompt() == "s");        // system nahi katta

    // ---- trim: assistant ke tool calls katne par tool result bhi jaate hain ----
    Conversation tools("s");
    tools.addUser("mausam?");
    ToolCall call;
    call.id = "call_1";
    call.name = "get_weather";
    call.arguments = "{\"city\":\"Pune\"}";
    tools.addAssistantToolCalls({call});
    tools.addToolResult("call_1", "{\"temp\":31}", "get_weather");
    tools.addAssistant("31 degree hai");
    NOVA_CHECK_EQ(tools.messageCount(), static_cast<std::size_t>(4));
    tools.trim(2);
    NOVA_CHECK_EQ(tools.messageCount(), static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(tools.messages()[0].role == Role::Assistant);
    NOVA_CHECK_STR_EQ(tools.messages()[0].content, "31 degree hai");

    // ---- addResponse ----
    Conversation fromResponse("s");
    ChatResponse plain;
    plain.text = "jawab";
    fromResponse.addResponse(plain);
    NOVA_CHECK_EQ(fromResponse.messageCount(), static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(fromResponse.messages()[0].role == Role::Assistant);

    ChatResponse withCalls;
    withCalls.toolCalls.push_back(call);
    fromResponse.addResponse(withCalls);
    NOVA_CHECK_EQ(fromResponse.messageCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(fromResponse.messages()[1].toolCalls.size(), static_cast<std::size_t>(1));

    // ---- JSON round trip ----
    Conversation saved("system yahi hai");
    saved.addUser("pehla").addAssistant("doosra");
    const std::string json = saved.dump();
    const Conversation loaded = Conversation::parse(json);
    NOVA_CHECK_STR_EQ(loaded.systemPrompt(), "system yahi hai");
    NOVA_CHECK_EQ(loaded.messageCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(loaded.messages()[0].content, "pehla");
    NOVA_CHECK_TRUE(loaded.messages()[1].role == Role::Assistant);
    NOVA_CHECK_STR_EQ(loaded.toJson()["system"].asString(), "system yahi hai");
    NOVA_CHECK_THROWS(Conversation::parse("{ye json nahi hai"));

    // ---- clear ----
    saved.clearTurns();
    NOVA_CHECK_EQ(saved.messageCount(), static_cast<std::size_t>(0));
    NOVA_CHECK_STR_EQ(saved.systemPrompt(), "system yahi hai");
    saved.clear();
    NOVA_CHECK_STR_EQ(saved.systemPrompt(), "");
}

// ============================================================
//  16. Asli HTTP round trip — nova::Http::Server fake OpenAI endpoint
//      (base URL settable hai, isliye 127.0.0.1:0 par hi chalta hai)
// ============================================================
{
    std::mutex guard;
    std::string seenAuth;
    std::string seenPath;
    std::string seenBody;

    const std::string sse =
        "data: {\"choices\":[{\"delta\":{\"content\":\"Nam\"}}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"aste\"}}]}\n\n"
        "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":6,\"completion_tokens\":2,"
        "\"total_tokens\":8}}\n\n"
        "data: [DONE]\n\n";

    Server server;
    server.setHost("127.0.0.1").setPort(0).setTimeout(10).setThreads(2);
    server.onRequest([&](const Http::Request& req, Http::Response& res) {
        {
            std::lock_guard<std::mutex> lock(guard);
            seenAuth = req.header("Authorization");
            seenPath = req.path();
            seenBody = req.body();
        }
        if (req.isGet() && req.path() == "/v1/models") {
            res = Http::Response::json(Json::parse(R"({"data":[{"id":"gpt-4o-mini"}]})"));
            return;
        }
        if (req.isPost() && req.path() == "/v1/chat/completions") {
            Json body;
            Json::tryParse(seenBody, body);
            if (body.value("stream", Json(false)).toBool()) {
                res.setStatus(200);
                res.setContentType("text/event-stream");
                res.setBody(sse);
                return;
            }
            res = Http::Response::json(Json::parse(R"({"id":"chatcmpl-local",
                "model":"gpt-4o-mini",
                "choices":[{"index":0,"message":{"role":"assistant","content":"Namaste!"},
                            "finish_reason":"stop"}],
                "usage":{"prompt_tokens":9,"completion_tokens":2,"total_tokens":11}})"));
            return;
        }
        res.setStatus(404);
    });

    if (!server.startAsync()) {
        NOVA_CHECK_MSG(false, "fake AI server start nahi hua");
    } else {
        AiConfig config;
        config.apiKey = "sk-local";
        config.model = "gpt-4o-mini";
        config.baseUrl = "http://127.0.0.1:" + std::to_string(server.boundPort()) + "/v1";
        config.timeoutSeconds = 5;
        config.maxRetries = 0;

        AiClient ai(config);

        ChatRequest request;
        request.withSystem("tum Hindi me bolte ho").withUser("namaste");
        const ChatResponse response = ai.chat(request);
        NOVA_CHECK_STR_EQ(response.text, "Namaste!");
        NOVA_CHECK_EQ(response.usage.totalTokens, 11);

        {
            std::lock_guard<std::mutex> lock(guard);
            NOVA_CHECK_STR_EQ(seenAuth, "Bearer sk-local");
            NOVA_CHECK_STR_EQ(seenPath, "/v1/chat/completions");
            const Json sentBody = Json::parse(seenBody);
            NOVA_CHECK_STR_EQ(sentBody["model"].asString(), "gpt-4o-mini");
            NOVA_CHECK_EQ(sentBody["messages"].size(), static_cast<std::size_t>(2));
        }

        // models list
        const std::vector<std::string> models = ai.models();
        NOVA_CHECK_EQ(models.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(models[0], "gpt-4o-mini");
        {
            std::lock_guard<std::mutex> lock(guard);
            NOVA_CHECK_STR_EQ(seenPath, "/v1/models");
        }

        // streaming
        std::string streamed;
        const ChatResponse streamedResponse =
            ai.chatStream(request, [&streamed](const std::string& delta) { streamed += delta; });
        NOVA_CHECK_STR_EQ(streamed, "Namaste");
        NOVA_CHECK_STR_EQ(streamedResponse.text, "Namaste");
        NOVA_CHECK_EQ(streamedResponse.usage.totalTokens, 8);      // SSE ka usage chunk

        // usage ab teeno requests ka jod (chat 11 + stream 8, models me usage nahi)
        NOVA_CHECK_EQ(ai.totalUsage().totalTokens, 19);

        server.stop();
    }
}

NOVA_TEST_END()
