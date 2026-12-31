#pragma once

// ============================================================
//  nova::Ai::Agent — chhota agent framework (Section F, part 4)
//
//  Char hisse:
//    ToolRegistry  -> tool kaun-kaun se hain, unka handler kya hai
//    Memory        -> short-term (Conversation) + long-term (keyword store)
//    Planner       -> goal se step list (khud ka diya hua ya LLM se)
//    Agent         -> loop: LLM ko bhejo, tools chalao, jawab mile tak
//
//  Usage:
//      nova::Ai::ToolRegistry tools = nova::Ai::ToolRegistry::builtins();
//      tools.add("get_weather", "mausam batao",
//                nova::Json{{"type", "object"},
//                           {"properties", nova::Json{{"city", nova::Json{{"type", "string"}}}}}},
//                [](const nova::Json& args) {
//                    return nova::Json{{"city", args.value("city", nova::Json("Pune")).asString()}};
//                });
//
//      nova::Ai::Agent agent(aiClient, tools);
//      agent.config().maxSteps = 6;
//      agent.memory().remember("user ka shehar Pune hai");
//      agent.onStep([](const nova::Ai::AgentStep& step) { /* trace */ });
//
//      nova::Ai::AgentResult res = agent.run("Pune ka mausam kaisa hai?");
//      std::cout << res.answer;          // final jawab
//      res.steps;                        // har step ka trace
//      res.usage.totalTokens;            // is run ke tokens
//
//  Sab LLM calls nova::Ai::AiClient ke through jaate hain, aur AiClient ka
//  Transport inject kiya ja sakta hai -> poora loop bina internet ke test
//  ho jaata hai.
// ============================================================

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <nova/Ai/Client.hpp>
#include <nova/Ai/Conversation.hpp>
#include <nova/Ai/Types.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

// tool ka handler: parsed args lo, Json result do
using AgentToolHandler = std::function<Json(const Json& args)>;

// ============================================================
//  ToolRegistry — tool ka naam, description, schema aur handler
//
//  Registry ko seedha ChatRequest ke ToolDef list me badla ja sakta hai
//  (toolDefs()), aur ToolCall ko chala kar Json result liya ja sakta hai
//  (invoke()).
// ============================================================
class ToolRegistry {
public:
    struct Entry {
        ToolDef def;
        AgentToolHandler handler;
        bool builtin = false;
    };

    ToolRegistry() = default;

    // ---- register ----
    // ToolDef + handler (schema pehle se bana hua ToolDef me)
    ToolRegistry& add(const ToolDef& def, AgentToolHandler handler);

    // naam + description + raw JSON Schema + handler
    // schema: {"type":"object","properties":{...},"required":[...]}
    ToolRegistry& add(const std::string& name, const std::string& description,
                      const Json& schema, AgentToolHandler handler);

    // schema ke bina (sirf naam + description)
    ToolRegistry& add(const std::string& name, const std::string& description,
                      AgentToolHandler handler);

    bool remove(const std::string& name);
    void clear();
    bool empty() const { return entries_.empty(); }
    std::size_t size() const { return entries_.size(); }
    bool has(const std::string& name) const;

    // ---- read ----
    std::vector<std::string> names() const;
    std::vector<ToolDef> toolDefs() const;            // AiClient ke tools me daalne ke liye
    const ToolDef* find(const std::string& name) const;
    const Entry* entry(const std::string& name) const;

    // ---- run ----
    // naam se chalao; unknown tool -> AiError
    Json call(const std::string& name, const Json& args) const;
    // ToolCall (model ka maanga hua) ko chalao
    Json invoke(const ToolCall& toolCall) const;

    // ---- builtin set (sab offline) ----
    // calculator, current_time, string_upper, string_lower, word_count
    static ToolRegistry builtins();

    // JSON Schema -> ToolDef (MCP ke inputSchema ke liye bhi yahi chalta hai)
    static ToolDef toolDefFromSchema(const std::string& name, const std::string& description,
                                     const Json& schema);

private:
    std::vector<Entry> entries_;
};

// ============================================================
//  MemoryFact — long-term memory ka ek tukda
// ============================================================
struct MemoryFact {
    std::string id;
    std::string text;
    std::map<std::string, std::string> metadata;
    double score = 0.0;                  // recall() me bhara jaata hai

    Json toJson() const;
    static MemoryFact fromJson(const Json& json);
};

// ============================================================
//  Memory — short-term (Conversation) + long-term (keyword store)
//
//  Short-term: pichhle turns (Conversation) — LLM ko wahi jaata hai.
//  Long-term : "fact" list, keyword overlap se search hoti hai (koi
//              embedding/network nahi chahiye). recallContext() se
//              facts prompt me inject hote hain.
//
//  Usage:
//      nova::Ai::Memory mem("tum helpful assistant ho");
//      mem.remember("user ka naam Ravi hai", "user-name");
//      mem.addUser("mera naam kya hai?");
//      auto hits = mem.recall("naam kya hai", 2);
//      std::string sys = mem.buildSystemPrompt("naam kya hai");   // facts ke saath
// ============================================================
class Memory {
public:
    Memory() = default;
    explicit Memory(const std::string& systemPrompt);

    // ---- short-term ----
    Conversation& shortTerm() { return short_; }
    const Conversation& shortTerm() const { return short_; }
    Memory& setSystem(const std::string& prompt);
    Memory& addUser(const std::string& text);
    Memory& addAssistant(const std::string& text);
    Memory& addMessage(const Message& message);
    Memory& trim(std::size_t maxMessages, std::size_t maxTokens = 0);
    Memory& clearShortTerm();

    // ---- long-term ----
    // id khali -> "fact-1", "fact-2"... Wahi id dobara -> replace
    Memory& remember(const std::string& text, const std::string& id = "",
                     std::map<std::string, std::string> metadata = {});
    bool forget(const std::string& id);
    void clearLongTerm();
    std::size_t factCount() const { return facts_.size(); }
    const std::vector<MemoryFact>& facts() const { return facts_; }

    // keyword overlap se top-k (score 0 wale nahi aate)
    std::vector<MemoryFact> recall(const std::string& query, std::size_t k = 3) const;

    // "Relevant facts:\n- ...\n- ..." (maxChars me kata hua)
    std::string recallContext(const std::string& query, std::size_t k = 3,
                              std::size_t maxChars = 600) const;

    // system prompt + recalled facts ek saath
    std::string buildSystemPrompt(const std::string& query, std::size_t k = 3,
                                  std::size_t maxChars = 600) const;

    // ---- persistence ----
    Json toJson() const;
    std::string dump() const;
    static Memory fromJson(const Json& json);

    // keyword tokens (lowercase, alnum se todo) — tests ke liye public
    static std::vector<std::string> tokenize(const std::string& text);

private:
    Conversation short_;
    std::vector<MemoryFact> facts_;
    std::size_t factCounter_ = 0;

    MemoryFact* findFact(const std::string& id);
};

// ============================================================
//  PlanStep / Plan — planner ka output
//
//  Step me tool khali ho to wo "sochne wala" step hai: agent uske
//  description ko LLM ko bhejta hai aur uska text jawab banata hai.
// ============================================================
struct PlanStep {
    std::string id;
    std::string description;
    std::string tool;
    Json args = Json::object();
    bool done = false;

    Json toJson() const;
    static PlanStep fromJson(const Json& json);
};

struct Plan {
    std::string goal;
    std::vector<PlanStep> steps;

    bool empty() const { return steps.empty(); }
    std::size_t size() const { return steps.size(); }
    Plan& add(const PlanStep& step);
    Json toJson() const;
    static Plan fromJson(const Json& json);

    // caller ka diya hua seedha plan
    static Plan fromSteps(const std::string& goal, const std::vector<PlanStep>& steps);
};

// "think" function: prompt lo, text/JSON jawab do
using ThinkFn = std::function<std::string(const std::string& prompt)>;

// ============================================================
//  Planner — goal + tools se plan
//
//  (a) fromSteps()/explicit: caller pehle se steps deta hai
//  (b) plan(): think function (LLM) se JSON plan maangta hai
//
//  Usage (LLM se plan):
//      nova::Ai::Planner planner(nova::Ai::Planner::clientThink(ai, "gpt-4o-mini"));
//      nova::Ai::Plan plan = planner.plan("Pune ka mausam batao", tools);
//
//  Usage (fake, test me):
//      nova::Ai::Planner planner([](const std::string&) {
//          return R"({"steps":[{"tool":"calculator","args":{"expression":"2+2"}}]})";
//      });
// ============================================================
class Planner {
public:
    Planner() = default;
    explicit Planner(ThinkFn think);

    void setThink(ThinkFn think) { think_ = std::move(think); }
    bool hasThink() const { return static_cast<bool>(think_); }

    // LLM se plan maango (think_ zaroori, warna AiError)
    Plan plan(const std::string& goal, const ToolRegistry& tools,
              std::size_t maxSteps = 6) const;
    Plan plan(const std::string& goal, const std::vector<ToolDef>& tools,
              std::size_t maxSteps = 6) const;

    // model ke text jawab se plan banao (JSON, ```json fence, ya text ke
    // beech me pada JSON — teeno chalte hain)
    static Plan parsePlan(const std::string& goal, const std::string& modelText,
                          std::size_t maxSteps = 6);

    // LLM ko bhejne wala prompt
    static std::string planPrompt(const std::string& goal, const std::vector<ToolDef>& tools,
                                  std::size_t maxSteps = 6);

    // AiClient ke upar bana think function (Transport inject ho to offline bhi)
    static ThinkFn clientThink(AiClient& client, const std::string& model = "");

private:
    ThinkFn think_;
};

// ============================================================
//  AgentConfig — loop ke guard rails
// ============================================================
struct AgentConfig {
    std::string model;              // khali -> AiClient ka default model
    double temperature = -1.0;      // <0 -> request me bhejo hi nahi
    int maxSteps = 8;               // LLM ke kitne round
    int maxToolCalls = 16;          // kul tool calls ki limit
    int timeoutSeconds = 0;         // 0 = koi timeout nahi (deadline check)
    std::size_t memoryTopK = 3;     // long-term memory se kitne facts
    bool useMemory = true;          // recall facts system prompt me daalo?
    std::string toolChoice;         // khali -> provider default
};

// ============================================================
//  AgentStep — ek step ka trace (callback me bhi yahi jaata hai)
// ============================================================
struct AgentStep {
    int index = 0;
    std::string kind;                       // "llm" | "tool" | "plan"
    std::string text;                       // LLM ka text / step ka description
    std::vector<ToolCall> toolCalls;
    std::vector<Json> toolResults;
    Usage usage;
    long long elapsedMs = 0;

    Json toJson() const;
};

// ============================================================
//  AgentResult — poore run ka nateeja
// ============================================================
struct AgentResult {
    std::string answer;                     // final jawab
    bool finished = false;                  // final jawab mil gaya?
    bool stopped = false;                   // guard rail ne roka?
    std::string stopReason;                 // "final_answer" | "max_steps" |
                                            // "max_tool_calls" | "timeout"
    std::vector<AgentStep> steps;
    std::vector<ToolCall> toolCalls;        // jo calls hui
    int toolCallCount = 0;
    Usage usage;

    Json toJson() const;
};

using AgentStepCallback = std::function<void(const AgentStep& step)>;

// ============================================================
//  Agent — LLM + tools ka loop
//
//  run(goal):  conversation + tools LLM ko bhejo -> jo tool maange wo
//              registry se chalao -> result wapas -> jab tak final text
//              na mile ya guard rail na lag jaye.
//  run(plan):  planner ka diya hua plan seedha chalao (deterministic).
//  runWithPlan(goal): pehle plan banao, phir chalao.
//
//  AgentResult me: answer, steps (trace), toolCalls, usage, stopReason.
// ============================================================
class Agent {
public:
    Agent(AiClient& client, ToolRegistry tools = ToolRegistry(),
          AgentConfig config = AgentConfig());

    // ---- setters ----
    Agent& setConfig(const AgentConfig& config);
    Agent& setTools(ToolRegistry tools);
    Agent& setPlanner(Planner planner);
    Agent& setMemory(Memory memory);
    Agent& onStep(AgentStepCallback callback);
    Agent& setCallback(AgentStepCallback callback);        // onStep ka alias
    Agent& setMaxSteps(int steps);
    Agent& setTimeoutSeconds(int seconds);

    // ---- getters ----
    AiClient& client() { return client_; }
    ToolRegistry& tools() { return tools_; }
    const ToolRegistry& tools() const { return tools_; }
    Memory& memory() { return memory_; }
    const Memory& memory() const { return memory_; }
    Planner& planner() { return planner_; }
    AgentConfig& config() { return config_; }
    const AgentConfig& config() const { return config_; }

    // ---- run ----
    AgentResult run(const std::string& goal);
    AgentResult run(const Plan& plan);
    AgentResult runWithPlan(const std::string& goal, std::size_t maxPlanSteps = 0);

private:
    ChatRequest buildRequest(const std::string& goal) const;
    void recordStep(AgentResult& result, const AgentStep& step) const;
    static long long elapsedMs(long long startNs);
    bool timedOut(long long startNs) const;

    AiClient& client_;
    ToolRegistry tools_;
    AgentConfig config_;
    Memory memory_;
    Planner planner_;
    AgentStepCallback callback_;
};

} // namespace Ai
} // namespace nova
