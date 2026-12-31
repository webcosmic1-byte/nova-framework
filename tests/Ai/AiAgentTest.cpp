// ============================================================
//  tests/Ai/AiAgentTest.cpp — Section F, part 4
//  agent framework (tool registry, memory, planner, loop) + MCP client
//
//  Sab kuch OFFLINE: LLM calls FakeTransport se canned jawab lete hain
//  aur MCP client MemoryTransport (queue) par chalta hai. Koi real
//  network, koi child process spawn nahi.
// ============================================================

#include <nova/Ai/Agent.hpp>
#include <nova/Ai/Client.hpp>
#include <nova/Ai/Conversation.hpp>
#include <nova/Ai/Mcp.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Types.hpp>
#include <nova/Test.hpp>

#include <chrono>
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
    int delayMs = 0;                             // timeout test ke liye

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
        if (delayMs > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
        }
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

    Json lastBodyJson() const
    {
        if (calls.empty()) return Json::object();
        Json parsed;
        if (!Json::tryParse(calls.back().body, parsed)) return Json::object();
        return parsed;
    }

    Json bodyJson(std::size_t index) const
    {
        if (index >= calls.size()) return Json::object();
        Json parsed;
        if (!Json::tryParse(calls[index].body, parsed)) return Json::object();
        return parsed;
    }
};

std::string openAiTextBody(const std::string& text, long long prompt = 10, long long completion = 5)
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

    Json body = Json::object();
    body["id"] = "chatcmpl-agent-test";
    body["model"] = "gpt-4o-mini";
    body["choices"] = Json::array({choice});
    body["usage"] = usage;
    return body.dump();
}

// ek tool call wala assistant jawab
std::string openAiToolBody(const std::string& callId, const std::string& name,
                           const std::string& arguments)
{
    Json function = Json::object();
    function["name"] = name;
    function["arguments"] = arguments;

    Json call = Json::object();
    call["id"] = callId;
    call["type"] = "function";
    call["function"] = function;

    Json message = Json::object();
    message["role"] = "assistant";
    message["content"] = "";
    message["tool_calls"] = Json::array({call});

    Json choice = Json::object();
    choice["index"] = 0;
    choice["message"] = message;
    choice["finish_reason"] = "tool_calls";

    Json body = Json::object();
    body["id"] = "chatcmpl-agent-tool";
    body["model"] = "gpt-4o-mini";
    body["choices"] = Json::array({choice});
    return body.dump();
}

// do tool calls ek hi jawab me
std::string openAiTwoToolsBody(const std::string& first, const std::string& second)
{
    Json calls = Json::array();

    for (const std::string& name : {first, second}) {
        Json function = Json::object();
        function["name"] = name;
        function["arguments"] = "{}";

        Json call = Json::object();
        call["id"] = "call-" + name;
        call["type"] = "function";
        call["function"] = function;
        calls.pushBack(call);
    }

    Json message = Json::object();
    message["role"] = "assistant";
    message["content"] = "";
    message["tool_calls"] = calls;

    Json choice = Json::object();
    choice["index"] = 0;
    choice["message"] = message;
    choice["finish_reason"] = "tool_calls";

    Json body = Json::object();
    body["id"] = "chatcmpl-agent-two";
    body["choices"] = Json::array({choice});
    return body.dump();
}

// MCP: JSON-RPC jawab jodo
Json rpcOk(const std::string& id, const Json& result)
{
    Json out = Json::object();
    out["jsonrpc"] = "2.0";
    out["id"] = id;
    out["result"] = result;
    return out;
}

// bheje gaye last message ka id nikalo
std::string lastSentId(const MemoryTransport& transport)
{
    if (transport.sent().empty()) return "";
    const Json parsed = McpTransport::parseMessage(transport.sent().back());
    if (!parsed.contains("id")) return "";
    const Json id = parsed["id"];
    return id.isString() ? id.asString() : id.dump();
}

// initialize ka canned jawab
Json initResult()
{
    Json info = Json::object();
    info["name"] = "fake-mcp-server";
    info["version"] = "0.9";

    Json capabilities = Json::object();
    capabilities["tools"] = Json::object();
    capabilities["resources"] = Json::object();
    capabilities["prompts"] = Json::object();

    Json result = Json::object();
    result["protocolVersion"] = "2024-11-05";
    result["capabilities"] = capabilities;
    result["serverInfo"] = info;
    return result;
}

Json toolsListResult()
{
    Json schemaA = Json::object();
    schemaA["type"] = "object";
    schemaA["properties"] = Json{{"path", Json{{"type", "string"}, {"description", "file path"}}}};
    schemaA["required"] = Json::array({"path"});

    Json toolA = Json::object();
    toolA["name"] = "read_file";
    toolA["description"] = "file padho";
    toolA["inputSchema"] = schemaA;

    Json toolB = Json::object();
    toolB["name"] = "ping_server";
    toolB["description"] = "server ko ping karo";
    toolB["inputSchema"] = Json{{"type", "object"}};

    Json result = Json::object();
    result["tools"] = Json::array({toolA, toolB});
    return result;
}

} // namespace

NOVA_TEST_MAIN("nova::Ai agent framework + MCP client")
// ============================================================
//  1. ToolRegistry — register, schema, invoke, builtins
// ============================================================
{
    ToolRegistry registry;
    NOVA_CHECK_TRUE(registry.empty());
    NOVA_CHECK_EQ(registry.size(), 0u);

    registry.add("echo", "jo diya wahi wapas", [](const Json& args) {
        Json out = Json::object();
        out["echo"] = args.value("text", Json(""));
        return out;
    });
    NOVA_CHECK_EQ(registry.size(), 1u);
    NOVA_CHECK_TRUE(registry.has("echo"));
    NOVA_CHECK_FALSE(registry.has("nope"));
    NOVA_CHECK_TRUE(registry.find("echo") != nullptr);
    NOVA_CHECK_TRUE(registry.find("nope") == nullptr);

    // handler chalao
    Json args = Json::object();
    args["text"] = "namaste";
    const Json echoed = registry.call("echo", args);
    NOVA_CHECK_STR_EQ(echoed["echo"].asString(), std::string("namaste"));

    // unknown tool -> AiError
    NOVA_CHECK_THROWS(registry.call("nope", Json::object()));

    // ToolCall se invoke (arguments string parse hote hain)
    ToolCall call;
    call.id = "c1";
    call.name = "echo";
    call.arguments = R"({"text":"hello"})";
    NOVA_CHECK_STR_EQ(registry.invoke(call)["echo"].asString(), std::string("hello"));

    // kharab JSON arguments -> khali object, throw nahi
    ToolCall bad;
    bad.id = "c2";
    bad.name = "echo";
    bad.arguments = "{galat";
    NOVA_CHECK_STR_EQ(registry.invoke(bad)["echo"].asString(), std::string(""));

    // same naam -> replace, size nahi badhta
    registry.add("echo", "naya version", [](const Json&) { return Json("replaced"); });
    NOVA_CHECK_EQ(registry.size(), 1u);
    NOVA_CHECK_STR_EQ(registry.call("echo", Json::object()).asString(), std::string("replaced"));
    NOVA_CHECK_STR_EQ(registry.find("echo")->description, std::string("naya version"));

    // JSON Schema se ToolDef
    const Json schema = Json{{"type", "object"},
                             {"properties",
                              Json{{"city", Json{{"type", "string"}}},
                                   {"units", Json{{"type", "string"}}}}},
                             {"required", Json::array({"city"})}};
    registry.add("weather", "mausam", schema, [](const Json& a) {
        return Json{{"city", a.value("city", Json("")).asString()}};
    });
    const ToolDef* weather = registry.find("weather");
    NOVA_CHECK_TRUE(weather != nullptr);
    NOVA_CHECK_EQ(weather->requiredFields.size(), 1u);
    NOVA_CHECK_STR_EQ(weather->requiredFields[0], std::string("city"));
    NOVA_CHECK_TRUE(weather->properties.contains("units"));

    // toolDefs() me sab tools hain aur schema() sahi shape ka hai
    const std::vector<ToolDef> defs = registry.toolDefs();
    NOVA_CHECK_EQ(defs.size(), 2u);
    const Json weatherSchema = weather->schema();
    NOVA_CHECK_STR_EQ(weatherSchema["type"].asString(), std::string("object"));

    // remove / clear
    NOVA_CHECK_TRUE(registry.remove("echo"));
    NOVA_CHECK_FALSE(registry.remove("echo"));
    NOVA_CHECK_EQ(registry.size(), 1u);
    registry.clear();
    NOVA_CHECK_TRUE(registry.empty());

    // khali naam / khali handler -> error
    NOVA_CHECK_THROWS(registry.add(ToolDef("", "khali"), [](const Json&) { return Json(); }));
    NOVA_CHECK_THROWS(registry.add("noop", "handler ke bina", AgentToolHandler()));
}

// ============================================================
//  2. Builtin tools — sab offline
// ============================================================
{
    ToolRegistry tools = ToolRegistry::builtins();
    NOVA_CHECK_EQ(tools.size(), 5u);
    NOVA_CHECK_TRUE(tools.has("calculator"));
    NOVA_CHECK_TRUE(tools.has("current_time"));
    NOVA_CHECK_TRUE(tools.has("string_upper"));
    NOVA_CHECK_TRUE(tools.has("string_lower"));
    NOVA_CHECK_TRUE(tools.has("word_count"));

    // calculator
    NOVA_CHECK_NEAR(tools.call("calculator", Json{{"expression", "2+3*4"}})["result"].toDouble(), 14.0, 1e-9);
    NOVA_CHECK_NEAR(tools.call("calculator", Json{{"expression", "(2+3)*4"}})["result"].toDouble(), 20.0, 1e-9);
    NOVA_CHECK_NEAR(tools.call("calculator", Json{{"expression", "-2 + 10 / 4"}})["result"].toDouble(), 0.5, 1e-9);
    NOVA_CHECK_NEAR(tools.call("calculator", Json{{"expression", "7 % 3"}})["result"].toDouble(), 1.0, 1e-9);
    NOVA_CHECK_THROWS(tools.call("calculator", Json{{"expression", "1/0"}}));
    NOVA_CHECK_THROWS(tools.call("calculator", Json{{"expression", "2 +"}}));
    NOVA_CHECK_THROWS(tools.call("calculator", Json::object()));       // expression hi nahi

    // current_time — value khali nahi honi chahiye
    const Json iso = tools.call("current_time", Json::object());
    NOVA_CHECK_TRUE(iso["value"].asString().size() >= 20);
    NOVA_CHECK_TRUE(iso["value"].asString().find('T') != std::string::npos);
    const Json unixTime = tools.call("current_time", Json{{"format", "unix"}});
    NOVA_CHECK_TRUE(unixTime["value"].toLong() > 1500000000LL);
    const Json shifted = tools.call("current_time", Json{{"format", "unix"}, {"offset_minutes", 330}});
    NOVA_CHECK_EQ(shifted["value"].toLong() - unixTime["value"].toLong(), 330LL * 60LL);

    // string helpers
    NOVA_CHECK_STR_EQ(tools.call("string_upper", Json{{"text", "nova"}})["text"].asString(),
                      std::string("NOVA"));
    NOVA_CHECK_STR_EQ(tools.call("string_lower", Json{{"text", "NOVA"}})["text"].asString(),
                      std::string("nova"));
    const Json counted = tools.call("word_count", Json{{"text", "ek do  teen"}});
    NOVA_CHECK_EQ(counted["words"].toLong(), 3LL);
    NOVA_CHECK_EQ(counted["characters"].toLong(), 11LL);
}

// ============================================================
//  3. Memory — short-term + long-term keyword recall
// ============================================================
{
    Memory memory("tum helpful assistant ho");
    NOVA_CHECK_STR_EQ(memory.shortTerm().systemPrompt(), std::string("tum helpful assistant ho"));
    NOVA_CHECK_TRUE(memory.shortTerm().empty());

    memory.addUser("mera naam Ravi hai");
    memory.addAssistant("theek hai Ravi");
    NOVA_CHECK_EQ(memory.shortTerm().messageCount(), 2u);

    // long-term facts
    memory.remember("user ka naam Ravi hai aur wo Pune me rehta hai");
    memory.remember("project ka naam nova hai", "project");
    memory.remember("user ko Hindi pasand hai");
    NOVA_CHECK_EQ(memory.factCount(), 3u);

    // wahi id dobara -> replace, count nahi badhta
    memory.remember("project ka naam nova-framework hai", "project");
    NOVA_CHECK_EQ(memory.factCount(), 3u);
    NOVA_CHECK_STR_EQ(memory.facts()[1].text, std::string("project ka naam nova-framework hai"));

    // recall: keyword overlap
    const std::vector<MemoryFact> hits = memory.recall("user ka naam kya hai", 2);
    NOVA_CHECK_TRUE(!hits.empty());
    NOVA_CHECK_TRUE(hits.size() <= 2u);
    NOVA_CHECK_TRUE(hits[0].text.find("Ravi") != std::string::npos);
    NOVA_CHECK_TRUE(hits[0].score > 0.0);

    const std::vector<MemoryFact> projectHits = memory.recall("project ka naam", 1);
    NOVA_CHECK_EQ(projectHits.size(), 1u);
    NOVA_CHECK_TRUE(projectHits[0].text.find("nova-framework") != std::string::npos);

    // koi match nahi -> khali
    NOVA_CHECK_TRUE(memory.recall("bilkul alag zzzqqq", 3).empty());
    NOVA_CHECK_TRUE(memory.recall("", 3).empty());
    NOVA_CHECK_TRUE(memory.recall("naam", 0).empty());

    // prompt injection
    const std::string context = memory.recallContext("user ka naam", 2);
    NOVA_CHECK_TRUE(context.find("Relevant facts:") != std::string::npos);
    NOVA_CHECK_TRUE(context.find("Ravi") != std::string::npos);

    const std::string system = memory.buildSystemPrompt("user ka naam");
    NOVA_CHECK_TRUE(system.find("tum helpful assistant ho") != std::string::npos);
    NOVA_CHECK_TRUE(system.find("Ravi") != std::string::npos);

    // maxChars se kata jaata hai
    const std::string small = memory.recallContext("user ka naam", 3, 30);
    NOVA_CHECK_TRUE(small.size() <= 30u);

    // khali fact ignore
    const std::size_t before = memory.factCount();
    memory.remember("   ");
    NOVA_CHECK_EQ(memory.factCount(), before);

    // forget
    NOVA_CHECK_TRUE(memory.forget("project"));
    NOVA_CHECK_FALSE(memory.forget("project"));
    NOVA_CHECK_EQ(memory.factCount(), before - 1);

    // tokenize
    const std::vector<std::string> tokens = Memory::tokenize("Hello, World! 2");
    NOVA_CHECK_EQ(tokens.size(), 3u);
    NOVA_CHECK_STR_EQ(tokens[0], std::string("hello"));

    // JSON round-trip
    Memory copy = Memory::fromJson(Json::parse(memory.dump()));
    NOVA_CHECK_EQ(copy.factCount(), memory.factCount());
    NOVA_CHECK_EQ(copy.shortTerm().messageCount(), 2u);
    NOVA_CHECK_STR_EQ(copy.shortTerm().systemPrompt(), std::string("tum helpful assistant ho"));

    // clear
    memory.clearLongTerm();
    NOVA_CHECK_EQ(memory.factCount(), 0u);
    memory.clearShortTerm();
    NOVA_CHECK_TRUE(memory.shortTerm().empty());
    NOVA_CHECK_STR_EQ(memory.shortTerm().systemPrompt(), std::string("tum helpful assistant ho"));
}

// ============================================================
//  4. Planner — explicit plan aur model-driven plan
// ============================================================
{
    // (a) caller ka diya hua plan
    PlanStep step1;
    step1.description = "do aur do jodo";
    step1.tool = "calculator";
    step1.args = Json{{"expression", "2+2"}};

    PlanStep step2;
    step2.description = "jawab likho";

    const Plan explicitPlan = Plan::fromSteps("2+2 kya hai?", {step1, step2});
    NOVA_CHECK_EQ(explicitPlan.size(), 2u);
    NOVA_CHECK_STR_EQ(explicitPlan.steps[0].id, std::string("step-1"));
    NOVA_CHECK_STR_EQ(explicitPlan.steps[1].id, std::string("step-2"));
    NOVA_CHECK_STR_EQ(explicitPlan.goal, std::string("2+2 kya hai?"));
    NOVA_CHECK_TRUE(explicitPlan.steps[1].tool.empty());

    // JSON round-trip
    const Plan back = Plan::fromJson(explicitPlan.toJson());
    NOVA_CHECK_EQ(back.size(), 2u);
    NOVA_CHECK_STR_EQ(back.steps[0].tool, std::string("calculator"));
    NOVA_CHECK_STR_EQ(back.steps[0].args["expression"].asString(), std::string("2+2"));

    // (b) model ke JSON jawab se plan
    const std::string plainJson =
        R"({"steps":[{"tool":"calculator","args":{"expression":"6*7"},"description":"guna karo"},)"
        R"({"description":"final jawab do"}]})";
    const Plan parsed = Planner::parsePlan("6*7 kya hai?", plainJson);
    NOVA_CHECK_EQ(parsed.size(), 2u);
    NOVA_CHECK_STR_EQ(parsed.steps[0].tool, std::string("calculator"));
    NOVA_CHECK_STR_EQ(parsed.steps[0].description, std::string("guna karo"));
    NOVA_CHECK_STR_EQ(parsed.steps[0].args["expression"].asString(), std::string("6*7"));
    NOVA_CHECK_TRUE(parsed.steps[1].tool.empty());

    // ```json fence ke andar
    const std::string fenced =
        "ye plan hai:\n```json\n{\"steps\":[{\"tool\":\"word_count\",\"args\":{\"text\":\"a b\"}}]}\n```\n";
    const Plan fencedPlan = Planner::parsePlan("ginti karo", fenced);
    NOVA_CHECK_EQ(fencedPlan.size(), 1u);
    NOVA_CHECK_STR_EQ(fencedPlan.steps[0].tool, std::string("word_count"));
    NOVA_CHECK_STR_EQ(fencedPlan.steps[0].description, std::string("word_count chalao"));

    // prose ke beech me pada JSON
    const Plan prosePlan = Planner::parsePlan(
        "goal", "theek hai, ye lo: {\"steps\":[{\"tool\":\"current_time\"}]} bas itna hi");
    NOVA_CHECK_EQ(prosePlan.size(), 1u);

    // bare array bhi chal jaata hai
    const Plan arrayPlan = Planner::parsePlan("goal", R"([{"tool":"string_upper","args":{"text":"x"}}])");
    NOVA_CHECK_EQ(arrayPlan.size(), 1u);

    // maxSteps se zyada steps nahi
    const Plan limited = Planner::parsePlan(
        "goal",
        R"({"steps":[{"tool":"a"},{"tool":"b"},{"tool":"c"},{"tool":"d"}]})",
        2);
    NOVA_CHECK_EQ(limited.size(), 2u);

    // JSON nahi -> AiError
    NOVA_CHECK_THROWS(Planner::parsePlan("goal", "maaf karo, main JSON nahi de sakta"));
    NOVA_CHECK_THROWS(Planner::parsePlan("goal", "   "));

    // prompt me tools ke naam aate hain
    const ToolRegistry tools = ToolRegistry::builtins();
    const std::string prompt = Planner::planPrompt("mausam batao", tools.toolDefs(), 4);
    NOVA_CHECK_TRUE(prompt.find("calculator") != std::string::npos);
    NOVA_CHECK_TRUE(prompt.find("mausam batao") != std::string::npos);
    NOVA_CHECK_TRUE(prompt.find("\"steps\"") != std::string::npos);

    // think function ke bina plan() -> error
    Planner emptyPlanner;
    NOVA_CHECK_FALSE(emptyPlanner.hasThink());
    NOVA_CHECK_THROWS(emptyPlanner.plan("goal", tools));

    // fake think function — deterministic, offline
    std::string seenPrompt;
    Planner planner([&seenPrompt](const std::string& text) {
        seenPrompt = text;
        return std::string(R"({"steps":[{"tool":"calculator","args":{"expression":"3*3"}}]})");
    });
    NOVA_CHECK_TRUE(planner.hasThink());
    const Plan fakePlan = planner.plan("3*3 kya hai?", tools, 3);
    NOVA_CHECK_EQ(fakePlan.size(), 1u);
    NOVA_CHECK_STR_EQ(fakePlan.steps[0].tool, std::string("calculator"));
    NOVA_CHECK_TRUE(seenPrompt.find("calculator") != std::string::npos);
}

// ============================================================
//  5. Agent loop — fake transport, tool call -> final answer
// ============================================================
{
    auto transport = std::make_shared<FakeTransport>();
    transport->replyJson(openAiToolBody("call-1", "calculator", R"({"expression":"6*7"})"));
    transport->replyJson(openAiTextBody("jawab 42 hai", 12, 4));

    AiConfig config;
    config.apiKey = "test-key";
    config.model = "gpt-4o-mini";
    config.maxRetries = 0;
    AiClient ai(config);
    ai.setTransport(transport);

    ToolRegistry tools = ToolRegistry::builtins();

    Agent agent(ai, tools);
    AgentConfig agentConfig;
    agentConfig.maxSteps = 4;
    agentConfig.maxToolCalls = 4;
    agent.setConfig(agentConfig);
    agent.memory().setSystem("tum ek helpful assistant ho");

    std::vector<std::string> kinds;
    agent.onStep([&kinds](const AgentStep& step) { kinds.push_back(step.kind); });

    const AgentResult result = agent.run("6*7 kya hai?");
    NOVA_CHECK_TRUE(result.finished);
    NOVA_CHECK_FALSE(result.stopped);
    NOVA_CHECK_STR_EQ(result.stopReason, std::string("final_answer"));
    NOVA_CHECK_STR_EQ(result.answer, std::string("jawab 42 hai"));
    NOVA_CHECK_EQ(result.toolCallCount, 1);
    NOVA_CHECK_EQ(result.toolCalls.size(), 1u);
    NOVA_CHECK_STR_EQ(result.toolCalls[0].name, std::string("calculator"));
    NOVA_CHECK_EQ(result.steps.size(), 2u);
    NOVA_CHECK_EQ(result.usage.totalTokens, 16LL);           // doosre jawab ka 12+4
    NOVA_CHECK_EQ(kinds.size(), 2u);
    NOVA_CHECK_STR_EQ(kinds[0], std::string("llm"));
    NOVA_CHECK_STR_EQ(kinds[1], std::string("llm"));

    // pehla step: tool call aaya, tool ka result 42
    NOVA_CHECK_EQ(result.steps[0].toolResults.size(), 1u);
    NOVA_CHECK_NEAR(result.steps[0].toolResults[0]["result"].toDouble(), 42.0, 1e-9);
    NOVA_CHECK_EQ(result.steps[1].toolCalls.size(), 0u);
    NOVA_CHECK_STR_EQ(result.steps[1].text, std::string("jawab 42 hai"));

    // pehle request me tools gaye
    const Json firstBody = transport->bodyJson(0);
    NOVA_CHECK_TRUE(firstBody.contains("tools"));
    NOVA_CHECK_EQ(firstBody["tools"].size(), 5u);
    NOVA_CHECK_TRUE(firstBody["messages"].size() >= 2u);

    // doosre request me tool ka result message jud gaya
    const Json secondBody = transport->bodyJson(1);
    bool foundToolMessage = false;
    for (const Json& message : secondBody["messages"].getArray()) {
        if (message.value("role", Json("")).asString() == "tool") {
            foundToolMessage = true;
            NOVA_CHECK_STR_EQ(message.value("tool_call_id", Json("")).asString(),
                              std::string("call-1"));
            NOVA_CHECK_TRUE(message.value("content", Json("")).asString().find("42") != std::string::npos);
        }
    }
    NOVA_CHECK_TRUE(foundToolMessage);

    // memory me turns jud gaye (user goal + assistant answer)
    NOVA_CHECK_TRUE(agent.memory().shortTerm().messageCount() >= 3u);

    // result ka JSON shape
    const Json resultJson = result.toJson();
    NOVA_CHECK_STR_EQ(resultJson["stop_reason"].asString(), std::string("final_answer"));
    NOVA_CHECK_EQ(resultJson["steps"].size(), 2u);
}

// ============================================================
//  6. Guard rails — maxSteps / maxToolCalls / timeout
// ============================================================
{
    // ---- maxSteps: model hamesha tool maangta hai ----
    auto transport = std::make_shared<FakeTransport>();
    transport->replyJson(openAiToolBody("call-1", "word_count", R"({"text":"a b c"})"));

    AiConfig config;
    config.apiKey = "test-key";
    config.maxRetries = 0;
    AiClient ai(config);
    ai.setTransport(transport);

    Agent agent(ai, ToolRegistry::builtins());
    AgentConfig agentConfig;
    agentConfig.maxSteps = 2;
    agent.setConfig(agentConfig);

    const AgentResult limited = agent.run("ginti karo");
    NOVA_CHECK_FALSE(limited.finished);
    NOVA_CHECK_TRUE(limited.stopped);
    NOVA_CHECK_STR_EQ(limited.stopReason, std::string("max_steps"));
    NOVA_CHECK_EQ(limited.steps.size(), 2u);
    NOVA_CHECK_EQ(limited.toolCallCount, 2);
    NOVA_CHECK_EQ(transport->calls.size(), 2u);

    // ---- maxToolCalls: ek jawab me do tool calls, limit 1 ----
    auto twoTransport = std::make_shared<FakeTransport>();
    twoTransport->replyJson(openAiTwoToolsBody("word_count", "string_upper"));
    twoTransport->replyJson(openAiTextBody("ho gaya"));

    AiClient ai2(config);
    ai2.setTransport(twoTransport);

    Agent agent2(ai2, ToolRegistry::builtins());
    AgentConfig tight;
    tight.maxToolCalls = 1;
    agent2.setConfig(tight);

    const AgentResult cut = agent2.run("dono chalao");
    NOVA_CHECK_FALSE(cut.finished);
    NOVA_CHECK_TRUE(cut.stopped);
    NOVA_CHECK_STR_EQ(cut.stopReason, std::string("max_tool_calls"));
    NOVA_CHECK_EQ(cut.toolCallCount, 1);
    NOVA_CHECK_EQ(twoTransport->calls.size(), 1u);          // doosra LLM round hua hi nahi

    // ---- timeout: transport dheere jawab deta hai ----
    auto slowTransport = std::make_shared<FakeTransport>();
    slowTransport->delayMs = 1100;
    slowTransport->replyJson(openAiToolBody("call-1", "word_count", R"({"text":"a b"})"));
    slowTransport->replyJson(openAiTextBody("late jawab"));

    AiClient ai3(config);
    ai3.setTransport(slowTransport);

    Agent agent3(ai3, ToolRegistry::builtins());
    AgentConfig shortTimeout;
    shortTimeout.timeoutSeconds = 1;                        // 1100ms > 1s
    shortTimeout.maxSteps = 5;
    agent3.setConfig(shortTimeout);

    const AgentResult timedOut = agent3.run("dheere chalo");
    NOVA_CHECK_TRUE(timedOut.stopped);
    NOVA_CHECK_FALSE(timedOut.finished);
    NOVA_CHECK_STR_EQ(timedOut.stopReason, std::string("timeout"));
    NOVA_CHECK_EQ(timedOut.toolCallCount, 1);
}

// ============================================================
//  7. Tool error, unknown tool, aur memory injection
// ============================================================
{
    auto transport = std::make_shared<FakeTransport>();
    transport->replyJson(openAiToolBody("call-1", "kuch_bhi_nahi", "{}"));
    transport->replyJson(openAiTextBody("wo tool nahi hai, maaf karo"));

    AiConfig config;
    config.apiKey = "test-key";
    config.maxRetries = 0;
    AiClient ai(config);
    ai.setTransport(transport);

    ToolRegistry tools = ToolRegistry::builtins();
    // handler jo throw karta hai
    tools.add("explode", "hamesha fail hota hai",
              [](const Json&) -> Json { throw AiError("boom"); });

    Agent agent(ai, tools);
    agent.memory().setSystem("tum ek assistant ho");
    agent.memory().remember("user ka naam Ravi hai aur wo Pune me rehta hai");

    const AgentResult result = agent.run("mera naam kya hai?");
    NOVA_CHECK_TRUE(result.finished);
    NOVA_CHECK_STR_EQ(result.answer, std::string("wo tool nahi hai, maaf karo"));
    NOVA_CHECK_EQ(result.toolCallCount, 1);

    // unknown tool ka error model ko wapas gaya (loop toota nahi)
    const Json errorResult = result.steps[0].toolResults[0];
    NOVA_CHECK_TRUE(errorResult.contains("error"));
    NOVA_CHECK_TRUE(errorResult["error"].asString().find("kuch_bhi_nahi") != std::string::npos);

    // memory se facts system prompt me inject hue
    const Json body = transport->bodyJson(0);
    NOVA_CHECK_STR_EQ(body["messages"][0]["role"].asString(), std::string("system"));
    const std::string systemText = body["messages"][0]["content"].asString();
    NOVA_CHECK_TRUE(systemText.find("tum ek assistant ho") != std::string::npos);
    NOVA_CHECK_TRUE(systemText.find("Relevant facts") != std::string::npos);
    NOVA_CHECK_TRUE(systemText.find("Ravi") != std::string::npos);

    // memory band -> facts nahi jaate
    AgentConfig noMemory;
    noMemory.useMemory = false;
    Agent agent2(ai, tools);
    agent2.setConfig(noMemory);
    agent2.memory().setSystem("bas system");
    agent2.memory().remember("user ka naam Ravi hai");
    auto t2 = std::make_shared<FakeTransport>();
    t2->replyJson(openAiTextBody("theek"));
    ai.setTransport(t2);
    agent2.run("mera naam kya hai?");
    const std::string plainSystem = t2->bodyJson(0)["messages"][0]["content"].asString();
    NOVA_CHECK_TRUE(plainSystem.find("Ravi") == std::string::npos);
    NOVA_CHECK_STR_EQ(plainSystem, std::string("bas system"));
}

// ============================================================
//  8. Agent::run(plan) — bina LLM ke explicit plan
// ============================================================
{
    // koi reply nahi diya gaya -> agar LLM call hota to error aata
    auto transport = std::make_shared<FakeTransport>();

    AiConfig config;
    config.apiKey = "test-key";
    config.maxRetries = 0;
    AiClient ai(config);
    ai.setTransport(transport);

    Agent agent(ai, ToolRegistry::builtins());

    PlanStep multiply;
    multiply.description = "6 ko 7 se guna karo";
    multiply.tool = "calculator";
    multiply.args = Json{{"expression", "6*7"}};

    PlanStep upper;
    upper.description = "text bada karo";
    upper.tool = "string_upper";
    upper.args = Json{{"text", "nova"}};

    const Plan plan = Plan::fromSteps("6*7 kya hai?", {multiply, upper});

    int callbacks = 0;
    agent.onStep([&callbacks](const AgentStep&) { ++callbacks; });

    const AgentResult result = agent.run(plan);
    NOVA_CHECK_TRUE(result.finished);
    NOVA_CHECK_FALSE(result.stopped);
    NOVA_CHECK_STR_EQ(result.stopReason, std::string("final_answer"));
    NOVA_CHECK_EQ(result.steps.size(), 2u);
    NOVA_CHECK_EQ(result.toolCallCount, 2);
    NOVA_CHECK_EQ(callbacks, 2);
    NOVA_CHECK_TRUE(transport->calls.empty());              // koi LLM call nahi hui
    NOVA_CHECK_STR_EQ(result.steps[0].kind, std::string("tool"));
    NOVA_CHECK_NEAR(result.steps[0].toolResults[0]["result"].toDouble(), 42.0, 1e-9);
    NOVA_CHECK_STR_EQ(result.steps[1].toolResults[0]["text"].asString(), std::string("NOVA"));
    NOVA_CHECK_TRUE(result.answer.find("NOVA") != std::string::npos);

    // tool fail -> error result, plan phir bhi chalta hai
    PlanStep broken;
    broken.description = "galat expression";
    broken.tool = "calculator";
    broken.args = Json{{"expression", "1/0"}};
    const AgentResult partial = agent.run(Plan::fromSteps("galat", {broken}));
    NOVA_CHECK_EQ(partial.steps.size(), 1u);
    NOVA_CHECK_TRUE(partial.steps[0].toolResults[0].contains("error"));
    NOVA_CHECK_TRUE(partial.finished);

    // maxToolCalls plan par bhi lagta hai
    AgentConfig tight;
    tight.maxToolCalls = 1;
    agent.setConfig(tight);
    const AgentResult cut = agent.run(plan);
    NOVA_CHECK_TRUE(cut.stopped);
    NOVA_CHECK_STR_EQ(cut.stopReason, std::string("max_tool_calls"));
    NOVA_CHECK_EQ(cut.steps.size(), 1u);
}

// ============================================================
//  9. Agent::runWithPlan — planner + loop ek saath
// ============================================================
{
    auto transport = std::make_shared<FakeTransport>();
    transport->replyJson(openAiTextBody("final jawab: 9"));

    AiConfig config;
    config.apiKey = "test-key";
    config.maxRetries = 0;
    AiClient ai(config);
    ai.setTransport(transport);

    Agent agent(ai, ToolRegistry::builtins());
    agent.setPlanner(Planner([](const std::string&) {
        return std::string(R"({"steps":[{"tool":"calculator","args":{"expression":"3*3"},)"
                           R"("description":"3 ka square"},{"description":"jawab do"}]})");
    }));

    const AgentResult result = agent.runWithPlan("3*3 kya hai?");
    NOVA_CHECK_TRUE(result.finished);
    NOVA_CHECK_EQ(result.steps.size(), 2u);
    NOVA_CHECK_EQ(result.toolCallCount, 1);
    NOVA_CHECK_STR_EQ(result.steps[0].kind, std::string("tool"));
    NOVA_CHECK_STR_EQ(result.steps[1].kind, std::string("llm"));
    NOVA_CHECK_NEAR(result.steps[0].toolResults[0]["result"].toDouble(), 9.0, 1e-9);
    NOVA_CHECK_STR_EQ(result.answer, std::string("final jawab: 9"));
    NOVA_CHECK_EQ(transport->calls.size(), 1u);             // sirf sochne wala step LLM ko gaya

    // planner se plan nahi bana -> normal loop par gir jaata hai
    auto transport2 = std::make_shared<FakeTransport>();
    transport2->replyJson(openAiTextBody("seedha jawab"));
    ai.setTransport(transport2);

    Agent agent2(ai, ToolRegistry::builtins());
    agent2.setPlanner(Planner([](const std::string&) { return std::string("{\"steps\":[]}"); }));
    const AgentResult fallback = agent2.runWithPlan("kuch bhi");
    NOVA_CHECK_TRUE(fallback.finished);
    NOVA_CHECK_STR_EQ(fallback.answer, std::string("seedha jawab"));
    NOVA_CHECK_EQ(transport2->calls.size(), 1u);
}

// ============================================================
//  10. JSON-RPC 2.0 helpers
// ============================================================
{
    NOVA_CHECK_STR_EQ(std::string(JsonRpc::version()), std::string("2.0"));

    const std::string idA = JsonRpc::nextId();
    const std::string idB = JsonRpc::nextId();
    NOVA_CHECK_TRUE(idA != idB);
    NOVA_CHECK_TRUE(!idA.empty());

    const Json request = JsonRpc::request("7", "tools/list", Json::object());
    NOVA_CHECK_STR_EQ(request["jsonrpc"].asString(), std::string("2.0"));
    NOVA_CHECK_STR_EQ(request["id"].asString(), std::string("7"));
    NOVA_CHECK_STR_EQ(request["method"].asString(), std::string("tools/list"));
    NOVA_CHECK_TRUE(request.contains("params"));

    const Json notification = JsonRpc::notification("notifications/initialized");
    NOVA_CHECK_FALSE(notification.contains("id"));
    NOVA_CHECK_STR_EQ(notification["method"].asString(), std::string("notifications/initialized"));

    const Json result = JsonRpc::result("7", Json{{"ok", true}});
    NOVA_CHECK_TRUE(result["result"]["ok"].toBool());

    const Json error = JsonRpc::errorObject("8", -32601, "Method not found");
    NOVA_CHECK_EQ(error["error"]["code"].toInt(), -32601);
    NOVA_CHECK_STR_EQ(error["error"]["message"].asString(), std::string("Method not found"));

    // JsonRpcRequest
    const JsonRpcRequest parsedRequest = JsonRpcRequest::fromJson(request);
    NOVA_CHECK_STR_EQ(parsedRequest.id, std::string("7"));
    NOVA_CHECK_STR_EQ(parsedRequest.method, std::string("tools/list"));
    NOVA_CHECK_FALSE(parsedRequest.isNotification());
    NOVA_CHECK_TRUE(JsonRpcRequest::fromJson(notification).isNotification());
    NOVA_CHECK_STR_EQ(JsonRpcRequest::fromJson(notification).toJson()["method"].asString(),
                      std::string("notifications/initialized"));

    // JsonRpcResponse — result wala
    const JsonRpcResponse okResponse = JsonRpcResponse::fromJson(result);
    NOVA_CHECK_TRUE(okResponse.ok());
    NOVA_CHECK_FALSE(okResponse.hasError());
    NOVA_CHECK_STR_EQ(okResponse.id, std::string("7"));
    NOVA_CHECK_TRUE(okResponse.result["ok"].toBool());

    // error wala
    const JsonRpcResponse errResponse = JsonRpcResponse::fromJson(error);
    NOVA_CHECK_FALSE(errResponse.ok());
    NOVA_CHECK_TRUE(errResponse.hasError());
    NOVA_CHECK_EQ(errResponse.error.code, -32601);
    NOVA_CHECK_STR_EQ(errResponse.error.message, std::string("Method not found"));
    NOVA_CHECK_EQ(errResponse.error.toJson()["code"].toInt(), -32601);
    NOVA_CHECK_STR_EQ(errResponse.toJson()["error"]["message"].asString(),
                      std::string("Method not found"));

    // numeric id bhi chalega
    const Json numericId = JsonRpc::result("42", Json::object());
    NOVA_CHECK_STR_EQ(JsonRpcResponse::fromJson(numericId).id, std::string("42"));
}

// ============================================================
//  11. MemoryTransport
// ============================================================
{
    MemoryTransport transport;
    transport.pushJson(JsonRpc::result("1", Json{{"pong", true}}));

    const std::string reply = transport.send(JsonRpc::request("1", "ping").dump());
    NOVA_CHECK_TRUE(reply.find("pong") != std::string::npos);
    NOVA_CHECK_EQ(transport.sent().size(), 1u);
    NOVA_CHECK_EQ(transport.pendingReplies(), 0u);

    // notification ka jawab nahi maangta aur inbox nahi kharch karta
    transport.pushJson(JsonRpc::result("2", Json::object()));
    NOVA_CHECK_STR_EQ(transport.send(JsonRpc::notification("notifications/initialized").dump()),
                      std::string(""));
    NOVA_CHECK_EQ(transport.pendingReplies(), 1u);

    // inbox khali -> error
    transport.clear();
    NOVA_CHECK_THROWS(transport.send(JsonRpc::request("3", "ping").dump()));
    NOVA_CHECK_EQ(transport.unmatched().size(), 1u);

    // galat JSON bhi error
    NOVA_CHECK_THROWS(McpTransport::parseMessage("ye json nahi hai"));
}

// ============================================================
//  12. McpClient — handshake
// ============================================================
{
    auto transport = std::make_shared<MemoryTransport>();
    transport->pushJson(rpcOk("1", initResult()));

    McpConfig config;
    config.protocolVersion = "2024-11-05";
    config.clientInfo.name = "nova-test";
    config.clientInfo.version = "0.1";
    config.autoInitialize = true;

    McpClient client(transport, config);
    NOVA_CHECK_FALSE(client.connected());

    const McpServerInfo server = client.connect();
    NOVA_CHECK_TRUE(client.connected());
    NOVA_CHECK_STR_EQ(server.name, std::string("fake-mcp-server"));
    NOVA_CHECK_STR_EQ(server.version, std::string("0.9"));
    NOVA_CHECK_STR_EQ(server.protocolVersion, std::string("2024-11-05"));
    NOVA_CHECK_TRUE(server.capabilities.contains("tools"));

    // do message gaye: initialize request + notifications/initialized
    NOVA_CHECK_EQ(transport->sent().size(), 2u);
    const Json initMessage = transport->sentJson()[0];
    NOVA_CHECK_STR_EQ(initMessage["jsonrpc"].asString(), std::string("2.0"));
    NOVA_CHECK_STR_EQ(initMessage["method"].asString(), std::string("initialize"));
    NOVA_CHECK_TRUE(initMessage.contains("id"));
    NOVA_CHECK_STR_EQ(initMessage["params"]["protocolVersion"].asString(),
                      std::string("2024-11-05"));
    NOVA_CHECK_STR_EQ(initMessage["params"]["clientInfo"]["name"].asString(),
                      std::string("nova-test"));
    NOVA_CHECK_TRUE(initMessage["params"]["capabilities"].isObject());

    const Json initNotification = transport->sentJson()[1];
    NOVA_CHECK_STR_EQ(initNotification["method"].asString(),
                      std::string("notifications/initialized"));
    NOVA_CHECK_FALSE(initNotification.contains("id"));

    // ping
    transport->pushJson(rpcOk("2", Json::object()));
    const Json pong = client.ping();
    NOVA_CHECK_TRUE(pong.isObject());
    NOVA_CHECK_STR_EQ(transport->sentJson().back()["method"].asString(), std::string("ping"));
    NOVA_CHECK_STR_EQ(transport->sentJson().back()["id"].asString(), std::string("2"));

    // null transport -> error
    // Brace-init zaroori hai: `McpClient(nullTransport);` ko C++ ek function/variable
    // declaration samajh leta hai (most vexing parse) -> MSVC C2063 / clang error.
    std::shared_ptr<McpTransport> nullTransport;
    NOVA_CHECK_THROWS(McpClient{nullTransport});
}

// ============================================================
//  13. McpClient — tools/list aur tools/call
// ============================================================
{
    auto transport = std::make_shared<MemoryTransport>();
    transport->pushJson(rpcOk("1", initResult()));
    transport->pushJson(rpcOk("2", toolsListResult()));

    McpClient client(transport);
    client.connect();

    const std::vector<McpTool> tools = client.listTools();
    NOVA_CHECK_EQ(tools.size(), 2u);
    NOVA_CHECK_STR_EQ(tools[0].name, std::string("read_file"));
    NOVA_CHECK_STR_EQ(tools[0].description, std::string("file padho"));
    NOVA_CHECK_TRUE(tools[0].inputSchema.contains("properties"));
    NOVA_CHECK_STR_EQ(tools[1].name, std::string("ping_server"));

    // ToolDef me mapping
    const ToolDef def = tools[0].toToolDef();
    NOVA_CHECK_STR_EQ(def.name, std::string("read_file"));
    NOVA_CHECK_EQ(def.requiredFields.size(), 1u);
    NOVA_CHECK_STR_EQ(def.requiredFields[0], std::string("path"));
    NOVA_CHECK_TRUE(def.properties.contains("path"));

    // tools/call — text content jud jaata hai
    Json callResult = Json::object();
    Json block1 = Json::object();
    block1["type"] = "text";
    block1["text"] = "line one";
    Json block2 = Json::object();
    block2["type"] = "text";
    block2["text"] = "line two";
    callResult["content"] = Json::array({block1, block2});
    callResult["isError"] = false;
    transport->pushJson(rpcOk("3", callResult));

    const McpToolResult called = client.callTool("read_file", Json{{"path", "/tmp/a.txt"}});
    NOVA_CHECK_FALSE(called.isError);
    NOVA_CHECK_STR_EQ(called.text, std::string("line one\nline two"));
    NOVA_CHECK_EQ(called.content.size(), 2u);

    const Json sentCall = transport->sentJson().back();
    NOVA_CHECK_STR_EQ(sentCall["method"].asString(), std::string("tools/call"));
    NOVA_CHECK_STR_EQ(sentCall["params"]["name"].asString(), std::string("read_file"));
    NOVA_CHECK_STR_EQ(sentCall["params"]["arguments"]["path"].asString(),
                      std::string("/tmp/a.txt"));

    // isError wala jawab
    Json errorResult = Json::object();
    Json errorBlock = Json::object();
    errorBlock["type"] = "text";
    errorBlock["text"] = "file nahi mila";
    errorResult["content"] = Json::array({errorBlock});
    errorResult["isError"] = true;
    transport->pushJson(rpcOk("4", errorResult));

    const McpToolResult failed = client.callTool("read_file", Json{{"path", "/nope"}});
    NOVA_CHECK_TRUE(failed.isError);
    NOVA_CHECK_STR_EQ(failed.text, std::string("file nahi mila"));
}

// ============================================================
//  14. McpClient — JSON-RPC error aur galat jawab
// ============================================================
{
    auto transport = std::make_shared<MemoryTransport>();
    transport->pushJson(rpcOk("1", initResult()));

    McpClient client(transport);
    client.connect();

    transport->pushJson(JsonRpc::errorObject("2", -32601, "Method not found"));
    NOVA_CHECK_THROWS(client.request("resources/list"));
    NOVA_CHECK_EQ(client.lastError().code, -32601);
    NOVA_CHECK_STR_EQ(client.lastError().message, std::string("Method not found"));

    // error ke baad dobara error aaye to bhi lastError update hota hai
    transport->pushJson(JsonRpc::errorObject("3", -32602, "Invalid params"));
    NOVA_CHECK_THROWS(client.request("tools/call", Json{{"name", "x"}}));
    NOVA_CHECK_EQ(client.lastError().code, -32602);

    // safal request ke baad lastError saaf ho jaata hai
    transport->pushJson(rpcOk("4", Json::object()));
    NOVA_CHECK_NO_THROW(client.ping());
    NOVA_CHECK_TRUE(client.lastError().ok());
}

// ============================================================
//  15. McpClient — resources aur prompts
// ============================================================
{
    auto transport = std::make_shared<MemoryTransport>();
    transport->pushJson(rpcOk("1", initResult()));

    McpClient client(transport);
    client.connect();

    // resources/list
    Json resource = Json::object();
    resource["uri"] = "file:///tmp/a.txt";
    resource["name"] = "a.txt";
    resource["description"] = "ek file";
    resource["mimeType"] = "text/plain";
    Json resourcesResult = Json::object();
    resourcesResult["resources"] = Json::array({resource});
    transport->pushJson(rpcOk("2", resourcesResult));

    const std::vector<McpResource> resources = client.listResources();
    NOVA_CHECK_EQ(resources.size(), 1u);
    NOVA_CHECK_STR_EQ(resources[0].uri, std::string("file:///tmp/a.txt"));
    NOVA_CHECK_STR_EQ(resources[0].mimeType, std::string("text/plain"));
    NOVA_CHECK_STR_EQ(transport->sentJson().back()["method"].asString(),
                      std::string("resources/list"));

    // resources/read
    Json content = Json::object();
    content["uri"] = "file:///tmp/a.txt";
    content["mimeType"] = "text/plain";
    content["text"] = "hello nova";
    Json readResult = Json::object();
    readResult["contents"] = Json::array({content});
    transport->pushJson(rpcOk("3", readResult));

    const std::vector<McpResourceContent> contents = client.readResource("file:///tmp/a.txt");
    NOVA_CHECK_EQ(contents.size(), 1u);
    NOVA_CHECK_STR_EQ(contents[0].text, std::string("hello nova"));
    NOVA_CHECK_STR_EQ(transport->sentJson().back()["method"].asString(),
                      std::string("resources/read"));
    NOVA_CHECK_STR_EQ(transport->sentJson().back()["params"]["uri"].asString(),
                      std::string("file:///tmp/a.txt"));

    // prompts/list
    Json argument = Json::object();
    argument["name"] = "topic";
    argument["description"] = "kis baare me";
    argument["required"] = true;
    Json prompt = Json::object();
    prompt["name"] = "summary";
    prompt["description"] = "chhota summary banao";
    prompt["arguments"] = Json::array({argument});
    Json promptsResult = Json::object();
    promptsResult["prompts"] = Json::array({prompt});
    transport->pushJson(rpcOk("4", promptsResult));

    const std::vector<McpPrompt> prompts = client.listPrompts();
    NOVA_CHECK_EQ(prompts.size(), 1u);
    NOVA_CHECK_STR_EQ(prompts[0].name, std::string("summary"));
    NOVA_CHECK_EQ(prompts[0].arguments.size(), 1u);
    NOVA_CHECK_STR_EQ(prompts[0].arguments[0].name, std::string("topic"));
    NOVA_CHECK_TRUE(prompts[0].arguments[0].required);

    // prompts/get
    Json promptContent = Json::object();
    promptContent["type"] = "text";
    promptContent["text"] = "nova ke baare me summary do";
    Json promptMessage = Json::object();
    promptMessage["role"] = "user";
    promptMessage["content"] = promptContent;
    Json getPromptResult = Json::object();
    getPromptResult["description"] = "summary prompt";
    getPromptResult["messages"] = Json::array({promptMessage});
    transport->pushJson(rpcOk("5", getPromptResult));

    const McpPromptResult got = client.getPrompt("summary", Json{{"topic", "nova"}});
    NOVA_CHECK_STR_EQ(got.description, std::string("summary prompt"));
    NOVA_CHECK_EQ(got.messages.size(), 1u);
    NOVA_CHECK_STR_EQ(got.messages[0].role, std::string("user"));
    NOVA_CHECK_STR_EQ(got.messages[0].text, std::string("nova ke baare me summary do"));
    NOVA_CHECK_STR_EQ(transport->sentJson().back()["method"].asString(),
                      std::string("prompts/get"));
    NOVA_CHECK_STR_EQ(transport->sentJson().back()["params"]["arguments"]["topic"].asString(),
                      std::string("nova"));
}

// ============================================================
//  16. MCP tools -> agent ke ToolRegistry me
// ============================================================
{
    auto transport = std::make_shared<MemoryTransport>();
    transport->pushJson(rpcOk("1", initResult()));

    McpClient client(transport);
    client.connect();

    // toolDefs()
    transport->pushJson(rpcOk("2", toolsListResult()));
    const std::vector<ToolDef> defs = client.toolDefs();
    NOVA_CHECK_EQ(defs.size(), 2u);
    NOVA_CHECK_STR_EQ(defs[0].name, std::string("read_file"));

    // registerTools(): listTools + tools/call dono canned
    ToolRegistry registry = ToolRegistry::builtins();
    const std::size_t before = registry.size();

    transport->pushJson(rpcOk("3", toolsListResult()));
    transport->pushJson(rpcOk("4", Json{{"content",
                                        Json::array({Json{{"type", "text"},
                                                          {"text", R"({"lines":3})"}}})},
                                   {"isError", false}}));
    const std::size_t added = client.registerTools(registry);
    NOVA_CHECK_EQ(added, 2u);
    NOVA_CHECK_EQ(registry.size(), before + 2u);
    NOVA_CHECK_TRUE(registry.has("read_file"));
    NOVA_CHECK_TRUE(registry.has("ping_server"));
    NOVA_CHECK_TRUE(registry.find("read_file")->properties.contains("path"));

    // registry se call -> MCP tools/call chala
    const Json toolOutput = registry.call("read_file", Json{{"path", "/tmp/a.txt"}});
    NOVA_CHECK_EQ(toolOutput["lines"].toInt(), 3);
    NOVA_CHECK_STR_EQ(transport->sentJson().back()["method"].asString(),
                      std::string("tools/call"));

    // MCP tool ka error -> handler throw karta hai
    transport->pushJson(rpcOk("5", Json{{"content",
                                        Json::array({Json{{"type", "text"},
                                                          {"text", "permission denied"}}})},
                                   {"isError", true}}));
    NOVA_CHECK_THROWS(registry.call("read_file", Json{{"path", "/root/x"}}));

    // plain text (JSON nahi) -> {"text": ...} me wrap hota hai
    transport->pushJson(rpcOk("6", Json{{"content",
                                        Json::array({Json{{"type", "text"}, {"text", "pong"}}})},
                                   {"isError", false}}));
    const Json wrapped = registry.call("ping_server", Json::object());
    NOVA_CHECK_STR_EQ(wrapped["text"].asString(), std::string("pong"));
}

// ============================================================
//  17. Transports — jo bina network/process ke test ho sakte hain
// ============================================================
{
    // StdioTransport: khali command -> start() par error (koi spawn nahi)
    StdioTransport::Config empty;
    StdioTransport stdioTransport(empty);
    NOVA_CHECK_FALSE(stdioTransport.started());
    NOVA_CHECK_THROWS(stdioTransport.start());
    NOVA_CHECK_FALSE(stdioTransport.started());
    stdioTransport.stop();                       // safe no-op

    // McpHttpTransport: khali url -> error (koi request nahi jaati)
    McpHttpTransport::Config httpConfig;
    McpHttpTransport httpTransport(httpConfig);
    NOVA_CHECK_THROWS(httpTransport.send(JsonRpc::request("1", "ping").dump()));

    // MemoryTransport default started() true
    MemoryTransport memoryTransport;
    NOVA_CHECK_TRUE(memoryTransport.started());
    memoryTransport.start();
    memoryTransport.stop();

    // McpClient ka start/stop transport ko aage bhejta hai
    auto shared = std::make_shared<MemoryTransport>();
    shared->pushJson(rpcOk("1", initResult()));
    McpClient client(shared);
    client.start();
    client.connect();
    client.disconnect();
    NOVA_CHECK_FALSE(client.connected());
    client.stop();
}

// ============================================================
//  18. End-to-end: MCP tool + agent loop + fake LLM, sab offline
// ============================================================
{
    auto mcpTransport = std::make_shared<MemoryTransport>();
    mcpTransport->pushJson(rpcOk("1", initResult()));

    McpClient mcp(mcpTransport);
    mcp.connect();

    ToolRegistry registry = ToolRegistry::builtins();
    mcpTransport->pushJson(rpcOk("2", toolsListResult()));
    NOVA_CHECK_EQ(mcp.registerTools(registry), 2u);

    // agent ka tool call -> MCP tools/call ka canned jawab
    Json callReply = Json::object();
    Json textBlock = Json::object();
    textBlock["type"] = "text";
    textBlock["text"] = R"({"lines":3})";
    callReply["content"] = Json::array({textBlock});
    callReply["isError"] = false;
    mcpTransport->pushJson(rpcOk("3", callReply));

    // agent ka LLM: pehle read_file maangta hai, phir final jawab
    auto llm = std::make_shared<FakeTransport>();
    llm->replyJson(openAiToolBody("call-9", "read_file", R"({"path":"/tmp/a.txt"})"));
    llm->replyJson(openAiTextBody("file me 3 lines hain"));

    AiConfig config;
    config.apiKey = "test-key";
    config.maxRetries = 0;
    AiClient ai(config);
    ai.setTransport(llm);

    Agent agent(ai, registry);
    const AgentResult result = agent.run("file me kya hai?");

    NOVA_CHECK_TRUE(result.finished);
    NOVA_CHECK_STR_EQ(result.answer, std::string("file me 3 lines hain"));
    NOVA_CHECK_EQ(result.toolCallCount, 1);
    NOVA_CHECK_STR_EQ(result.toolCalls[0].name, std::string("read_file"));
    NOVA_CHECK_EQ(result.steps[0].toolResults[0]["lines"].toInt(), 3);
    NOVA_CHECK_STR_EQ(mcpTransport->sentJson().back()["method"].asString(),
                      std::string("tools/call"));
}

NOVA_TEST_END()
