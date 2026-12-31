// ============================================================
//  examples/ai_agent.cpp — nova::Ai ka agent + MCP example
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_ai_agent
//
//  Chalao (bina API key ke bhi chalta hai — sab offline demo hai):
//      ./build/example_ai_agent
//
//  Asli LLM ke saath:
//      export NOVA_AI_KEY=sk-...
//      ./build/example_ai_agent "Pune ka mausam kaisa hai?" --live
//
//  Ollama (local, bina key) ke saath:
//      ./build/example_ai_agent --base http://127.0.0.1:11434/v1 --model llama3 "hello"
// ============================================================

#include <nova/Ai/Agent.hpp>
#include <nova/Ai/Client.hpp>
#include <nova/Ai/Mcp.hpp>
#include <nova/Config.hpp>

#include <iostream>
#include <string>

namespace {

// ---------- demo 1: tool registry + explicit plan (bina LLM ke) ----------
void demoTools()
{
    nova::Ai::ToolRegistry tools = nova::Ai::ToolRegistry::builtins();

    // apna tool jodo — schema JSON Schema hota hai
    tools.add("greet", "kisi ka naam le kar namaste bolta hai",
              nova::Json{{"type", "object"},
                         {"properties", nova::Json{{"name", nova::Json{{"type", "string"}}}}},
                         {"required", nova::Json::array({"name"})}},
              [](const nova::Json& args) {
                  nova::Json out = nova::Json::object();
                  out["greeting"] = "namaste " + args.value("name", nova::Json("dost")).asString();
                  return out;
              });

    std::cout << "Tools: ";
    for (const std::string& name : tools.names()) std::cout << name << " ";
    std::cout << "\n\n";

    std::cout << "calculator(2+3*4) -> "
              << tools.call("calculator", nova::Json{{"expression", "2+3*4"}}).dump() << "\n";
    std::cout << "word_count(...)   -> "
              << tools.call("word_count", nova::Json{{"text", "nova ek cpp framework hai"}}).dump()
              << "\n";
    std::cout << "greet(Ravi)       -> "
              << tools.call("greet", nova::Json{{"name", "Ravi"}}).dump() << "\n\n";
}

// ---------- demo 2: memory ----------
void demoMemory()
{
    nova::Ai::Memory memory("tum ek helpful assistant ho");

    memory.addUser("mera naam Ravi hai");
    memory.addAssistant("theek hai Ravi");

    memory.remember("user ka naam Ravi hai aur wo Pune me rehta hai", "user-name");
    memory.remember("project ka naam nova hai", "project");

    const std::vector<nova::Ai::MemoryFact> hits = memory.recall("user ka naam kya hai", 2);
    std::cout << "recall('user ka naam kya hai') -> " << hits.size() << " hit(s)\n";
    for (const nova::Ai::MemoryFact& fact : hits) {
        std::cout << "  [" << fact.score << "] " << fact.text << "\n";
    }

    std::cout << "\nSystem prompt with memory:\n"
              << memory.buildSystemPrompt("user ka naam kya hai") << "\n\n";
}

// ---------- demo 3: planner ----------
void demoPlanner()
{
    const nova::Ai::ToolRegistry tools = nova::Ai::ToolRegistry::builtins();

    // fake "think" function — asli LLM ki jagah ek lambda (offline demo)
    nova::Ai::Planner planner([](const std::string& prompt) {
        std::cout << "(think prompt me " << prompt.size() << " characters gaye)\n";
        return std::string(R"({"steps":[{"tool":"calculator","args":{"expression":"6*7"},)"
                           R"("description":"6 ko 7 se guna karo"},)"
                           R"({"description":"final jawab likho"}]})");
    });

    const nova::Ai::Plan plan = planner.plan("6*7 kya hai?", tools, 4);
    std::cout << "Plan (" << plan.size() << " steps):\n";
    for (const nova::Ai::PlanStep& step : plan.steps) {
        std::cout << "  " << step.id << " tool='" << step.tool << "' -> " << step.description << "\n";
    }
    std::cout << "\n";
}

// ---------- demo 4: MCP client (memory transport, offline) ----------
void demoMcp()
{
    // asli server ke liye:
    //   auto transport = std::make_shared<nova::Ai::StdioTransport>(
    //       nova::Ai::StdioTransport::Config{{"npx", "-y", "@modelcontextprotocol/server-filesystem", "/tmp"}});
    //   nova::Ai::McpClient mcp(transport);
    //   mcp.connect();

    auto transport = std::make_shared<nova::Ai::MemoryTransport>();

    // canned handshake + tools/list (jaise server bhejta hai)
    nova::Json serverInfo = nova::Json::object();
    serverInfo["name"] = "demo-server";
    serverInfo["version"] = "1.0";
    nova::Json init = nova::Json::object();
    init["protocolVersion"] = "2024-11-05";
    init["capabilities"] = nova::Json{{"tools", nova::Json::object()}};
    init["serverInfo"] = serverInfo;
    transport->pushJson(nova::Ai::JsonRpc::result("1", init));

    nova::Json tool = nova::Json::object();
    tool["name"] = "add_numbers";
    tool["description"] = "do numbers jodo";
    tool["inputSchema"] = nova::Json{{"type", "object"},
                                     {"properties",
                                      nova::Json{{"a", nova::Json{{"type", "number"}}},
                                                 {"b", nova::Json{{"type", "number"}}}}},
                                     {"required", nova::Json::array({"a", "b"})}};
    nova::Json toolList = nova::Json::object();
    toolList["tools"] = nova::Json::array({tool});
    transport->pushJson(nova::Ai::JsonRpc::result("2", toolList));

    nova::Ai::McpClient mcp(transport);
    const nova::Ai::McpServerInfo server = mcp.connect();
    std::cout << "MCP server: " << server.name << " " << server.version
              << " (protocol " << server.protocolVersion << ")\n";

    for (const nova::Ai::McpTool& item : mcp.listTools()) {
        std::cout << "  tool: " << item.name << " — " << item.description << "\n";
    }

    // MCP tools ko agent ke registry me daal do
    nova::Ai::ToolRegistry registry = nova::Ai::ToolRegistry::builtins();
    const std::size_t added = mcp.registerTools(registry);
    std::cout << "MCP tools registry me: " << added << "\n\n";
}

// ---------- demo 5: poora agent loop (live LLM) ----------
void demoAgent(const std::string& question, const std::string& model, const std::string& baseUrl)
{
    nova::Ai::AiConfig config;
    config.apiKey = nova::Config::env("NOVA_AI_KEY", "");
    config.model = model;
    if (!baseUrl.empty()) config.baseUrl = baseUrl;
    if (config.apiKey.empty() && baseUrl.empty()) {
        std::cout << "NOVA_AI_KEY nahi mila — live agent demo chhod diya (offline demos upar hain).\n";
        return;
    }

    nova::Ai::AiClient ai(config);

    nova::Ai::ToolRegistry tools = nova::Ai::ToolRegistry::builtins();

    nova::Ai::Agent agent(ai, tools);
    nova::Ai::AgentConfig agentConfig;
    agentConfig.maxSteps = 5;
    agentConfig.maxToolCalls = 8;
    agentConfig.timeoutSeconds = 60;
    agent.setConfig(agentConfig);

    agent.memory().setSystem("tum ek concise assistant ho. tools zaroorat par use karo.");
    agent.onStep([](const nova::Ai::AgentStep& step) {
        std::cout << "  step " << step.index << " [" << step.kind << "]";
        if (!step.toolCalls.empty()) std::cout << " tools=" << step.toolCalls.size();
        std::cout << " (" << step.elapsedMs << " ms)\n";
    });

    const nova::Ai::AgentResult result = agent.run(question);
    std::cout << "Answer: " << result.answer << "\n";
    std::cout << "stop: " << result.stopReason << ", tool calls: " << result.toolCallCount
              << ", tokens: " << result.usage.totalTokens << "\n";
}

} // namespace

int main(int argc, char** argv)
{
    std::string question = "6*7 kya hai?";
    std::string model = "gpt-4o-mini";
    std::string baseUrl;
    bool live = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--live") {
            live = true;
        } else if (arg == "--model" && i + 1 < argc) {
            model = argv[++i];
        } else if (arg == "--base" && i + 1 < argc) {
            baseUrl = argv[++i];
            live = true;
        } else {
            question = arg;
        }
    }

    std::cout << "==== 1. Tool registry ====\n";
    demoTools();
    std::cout << "==== 2. Memory ====\n";
    demoMemory();
    std::cout << "==== 3. Planner ====\n";
    demoPlanner();
    std::cout << "==== 4. MCP client ====\n";
    demoMcp();
    std::cout << "==== 5. Agent loop ====\n";
    if (live) {
        demoAgent(question, model, baseUrl);
    } else {
        std::cout << "(--live ke saath chalao to asli LLM par agent loop dekh sakte ho)\n";
    }
    return 0;
}
