# AI agent framework + MCP client (Section F, part 4)

`nova::Ai` ka agent layer: tool registry, memory (short-term + long-term),
planner aur ek agent loop. Saath me `nova::Ai::McpClient` — Model Context
Protocol ka JSON-RPC 2.0 client, jisse MCP server ke tools agent ke tools ban
jaate hain.

```cpp
#include <nova/Ai/Agent.hpp>     // ToolRegistry, Memory, Planner, Agent
#include <nova/Ai/Mcp.hpp>       // McpClient, JsonRpc, transports
```

> Poora module bina internet ke test hota hai: LLM calls `AiClient` ke
> injectable `Transport` se jaati hain, aur MCP client `MemoryTransport`
> (queue of messages) par chalta hai. Tests me koi process spawn nahi hota.

---

## 1. Quick start

```cpp
nova::Ai::AiConfig config;
config.apiKey = "sk-...";
config.model  = "gpt-4o-mini";
nova::Ai::AiClient ai(config);

// builtin tools: calculator, current_time, string_upper, string_lower, word_count
nova::Ai::ToolRegistry tools = nova::Ai::ToolRegistry::builtins();

nova::Ai::Agent agent(ai, tools);
agent.config().maxSteps = 6;
agent.memory().setSystem("tum ek concise assistant ho");
agent.memory().remember("user ka naam Ravi hai");

agent.onStep([](const nova::Ai::AgentStep& step) {
    std::cout << step.index << " " << step.kind << "\n";
});

nova::Ai::AgentResult res = agent.run("mera naam kya hai aur 6*7 kitna hai?");
std::cout << res.answer;              // final jawab
std::cout << res.toolCallCount;       // kitne tools chale
std::cout << res.usage.totalTokens;   // is run ke tokens
```

`Agent::run()` ka flow:

1. goal ko short-term memory me user turn ki tarah daalo
2. conversation + tools + (recalled facts) LLM ko bhejo
3. model ne tool maanga? -> registry se chalao -> result `role: tool` message
   ban ke conversation me wapas -> phir se LLM
4. koi tool call nahi aaya -> wahi text final answer hai
5. guard rail lagne par loop ruk jaata hai (`maxSteps`, `maxToolCalls`,
   `timeoutSeconds`)

---

## 2. ToolRegistry

Tool = naam + description + JSON Schema + handler
(`std::function<nova::Json(const nova::Json& args)>`).

```cpp
nova::Ai::ToolRegistry tools;

// (a) ToolDef + handler
nova::Ai::ToolDef weather("get_weather", "shehar ka mausam batao");
weather.param("city", "string", "shehar ka naam");
tools.add(weather, [](const nova::Json& args) {
    return nova::Json{{"city", args.value("city", nova::Json("Pune")).asString()},
                      {"temp_c", 31}};
});

// (b) raw JSON Schema + handler
tools.add("greet", "namaste bolta hai",
          nova::Json{{"type", "object"},
                     {"properties", nova::Json{{"name", nova::Json{{"type", "string"}}}}},
                     {"required", nova::Json::array({"name"})}},
          [](const nova::Json& args) {
              return nova::Json{{"greeting", "namaste " +
                                                 args.value("name", nova::Json("dost")).asString()}};
          });

// (c) bina schema
tools.add("noop", "kuch nahi karta", [](const nova::Json&) { return nova::Json::object(); });
```

| Method | Kya karta hai |
|---|---|
| `add(def, handler)` / `add(name, desc, schema, handler)` / `add(name, desc, handler)` | tool jodo; same naam dobara -> replace |
| `remove(name)` | hataya (true = hata) |
| `clear()` / `empty()` / `size()` | poora registry |
| `has(name)` / `find(name)` | dhoondho (`find` -> `const ToolDef*`, na mile to `nullptr`) |
| `names()` | saare naam (registration order) |
| `toolDefs()` | `std::vector<ToolDef>` — `ChatRequest::withTools()` me daalne ke liye |
| `call(name, args)` | handler chalao; unknown tool -> `AiError` |
| `invoke(ToolCall)` | model ke `ToolCall` se (arguments string parse hoti hai) |
| `builtins()` | offline builtin set (neeche) |
| `toolDefFromSchema(name, desc, schema)` | JSON Schema -> `ToolDef` (MCP ke `inputSchema` ke liye bhi) |

**Builtin tools** (`ToolRegistry::builtins()`, sab offline):

| Tool | Args | Result |
|---|---|---|
| `calculator` | `expression` (`"2+3*4"`, brackets, `%`) | `{"expression":..,"result":14}` |
| `current_time` | `format` (`iso`/`unix`/`epoch_ms`), `offset_minutes` | `{"value":..}` |
| `string_upper` | `text` | `{"text":..,"mode":"upper","length":..}` |
| `string_lower` | `text` | `{"text":..,"mode":"lower","length":..}` |
| `word_count` | `text` | `{"words":..,"characters":..}` |

Handler jo exception throw kare, agent loop me `{"error": "..."}` ban ke
model ko wapas jaata hai — loop tootta nahi.

---

## 3. Memory

`nova::Ai::Memory` me do hisse hain:

* **short-term** — ek `nova::Ai::Conversation` (system prompt + turns). Yahi
  LLM ko jaata hai.
* **long-term** — `MemoryFact` list (id + text + metadata). Search keyword
  overlap se hoti hai (koi embedding/network nahi chahiye).

```cpp
nova::Ai::Memory memory("tum ek helpful assistant ho");

memory.addUser("mera naam Ravi hai");        // short-term turns
memory.addAssistant("theek hai Ravi");

memory.remember("user ka naam Ravi hai aur wo Pune me rehta hai", "user-name");
memory.remember("project ka naam nova hai");                  // id auto: fact-1

auto hits = memory.recall("user ka naam kya hai", 2);         // top-k, score ke saath
std::string ctx  = memory.recallContext("user ka naam", 2);   // "Relevant facts:\n- ..."
std::string sys  = memory.buildSystemPrompt("user ka naam");  // system + facts
```

| Method | Kya karta hai |
|---|---|
| `shortTerm()` | andar ka `Conversation` (addUser/addAssistant/toRequest...) |
| `setSystem(prompt)` / `addUser` / `addAssistant` / `addMessage` | short-term me likho |
| `trim(maxMessages, maxTokens)` | purane turns kaato |
| `clearShortTerm()` | system rehne do, turns saaf |
| `remember(text, id="", metadata={})` | fact jodo; id diya aur pehle se hai -> replace |
| `forget(id)` | ek fact hatao |
| `recall(query, k)` | `std::vector<MemoryFact>` — score = matched query tokens / total query tokens, score 0 wale nahi aate |
| `recallContext(query, k, maxChars)` | prompt me daalne layak text (`maxChars` par word boundary se kata) |
| `buildSystemPrompt(query, k, maxChars)` | system prompt + recalled facts |
| `factCount()` / `facts()` / `clearLongTerm()` | long-term ka hisaab |
| `tokenize(text)` | keyword tokens (lowercase, alnum + UTF-8 bytes) |
| `toJson()` / `dump()` / `fromJson(json)` | save/load |

Agent run karte waqt `AgentConfig::useMemory` (default true) aur
`memoryTopK` (default 3) se decide hota hai ki facts system prompt me jaayein
ya nahi.

---

## 4. Planner

Do tarah se plan banta hai:

**(a) caller ka diya hua plan** — koi LLM nahi:

```cpp
nova::Ai::PlanStep step;
step.description = "6 ko 7 se guna karo";
step.tool = "calculator";
step.args = nova::Json{{"expression", "6*7"}};

nova::Ai::Plan plan = nova::Ai::Plan::fromSteps("6*7 kya hai?", {step});
nova::Ai::AgentResult res = agent.run(plan);        // seedha execute
```

**(b) model-driven** — `Planner` ek `ThinkFn` leta hai
(`std::function<std::string(const std::string& prompt)>`):

```cpp
// asli LLM ke saath (Transport inject ho to offline bhi)
nova::Ai::Planner planner(nova::Ai::Planner::clientThink(ai, "gpt-4o-mini"));
nova::Ai::Plan plan = planner.plan("6*7 kya hai?", tools, 6);

// ya fake think function se — test me isi tarah
nova::Ai::Planner fake([](const std::string&) {
    return std::string(R"({"steps":[{"tool":"calculator","args":{"expression":"6*7"}}]})");
});
```

`Planner::parsePlan(goal, modelText, maxSteps)` model ke text se plan nikalta
hai — teeno shapes chalte hain: seedha JSON, ```` ```json ```` fence ke andar,
ya prose ke beech me pada JSON. `{"steps":[...]}`, `{"plan":[...]}`, bare
array aur ek akela step object bhi. JSON na mile to `AiError`.

`PlanStep` me `tool` khali ho to wo **sochne wala step** hai: agent uske
`description` ko LLM ko bhejta hai aur uska text answer banata hai.

| API | Kya karta hai |
|---|---|
| `Plan::fromSteps(goal, steps)` | explicit plan (ids auto `step-1`, `step-2`...) |
| `Planner::plan(goal, tools, maxSteps)` | think function se plan |
| `Planner::parsePlan(goal, text, maxSteps)` | text -> `Plan` (static, testable) |
| `Planner::planPrompt(goal, tools, maxSteps)` | jo prompt LLM ko jaata hai |
| `Planner::clientThink(client, model)` | `AiClient` ke upar bana `ThinkFn` |
| `Plan::toJson()` / `fromJson()` | save/load |

---

## 5. Agent loop

```cpp
nova::Ai::AgentConfig cfg;
cfg.model = "";                 // khali -> AiClient ka default
cfg.maxSteps = 8;               // LLM ke rounds
cfg.maxToolCalls = 16;          // kul tool calls
cfg.timeoutSeconds = 0;         // 0 = deadline check off
cfg.memoryTopK = 3;
cfg.useMemory = true;
cfg.toolChoice = "";            // "auto" / "required" / tool ka naam
```

`AgentResult` kya deta hai:

| Field | Matlab |
|---|---|
| `answer` | final jawab (text) |
| `finished` | final jawab mil gaya? |
| `stopped` | guard rail ne roka? |
| `stopReason` | `final_answer` / `max_steps` / `max_tool_calls` / `timeout` |
| `steps` | har step ka trace (`AgentStep`) |
| `toolCalls` / `toolCallCount` | kaun-kaun se tools chale |
| `usage` | is run ke tokens (jod) |
| `toJson()` | poora result JSON me |

`AgentStep`: `index`, `kind` (`llm` / `tool`), `text`, `toolCalls`,
`toolResults`, `usage`, `elapsedMs`.

```cpp
agent.onStep([](const nova::Ai::AgentStep& step) { ... });   // per-step trace
```

Teen run modes:

| Method | Kab |
|---|---|
| `run(goal)` | normal loop — LLM khud decide karta hai kaun sa tool chale |
| `run(plan)` | explicit plan, deterministic (tool steps bina LLM ke chalte hain) |
| `runWithPlan(goal, maxPlanSteps)` | pehle planner se plan, phir execute; plan khali aaya to `run(goal)` par gir jaata hai |

Guard rails:

* `maxSteps` — LLM ke itne round ke baad `stopReason = "max_steps"`
* `maxToolCalls` — itne tool calls ke baad `stopReason = "max_tool_calls"`
* `timeoutSeconds` — deadline nikal gayi to `stopReason = "timeout"`

---

## 6. MCP client

`nova::Ai::McpClient` JSON-RPC 2.0 par MCP server se baat karta hai.

```cpp
auto transport = std::make_shared<nova::Ai::StdioTransport>(
    nova::Ai::StdioTransport::Config{{"npx", "-y", "@modelcontextprotocol/server-filesystem", "/tmp"}});

nova::Ai::McpClient mcp(transport);
const nova::Ai::McpServerInfo server = mcp.connect();   // initialize + notifications/initialized

for (const nova::Ai::McpTool& tool : mcp.listTools()) {
    std::cout << tool.name << " — " << tool.description << "\n";
}

const nova::Ai::McpToolResult res = mcp.callTool("read_file",
                                                 nova::Json{{"path", "/tmp/a.txt"}});
std::cout << res.text;         // saare text content jod ke
std::cout << res.isError;      // server ne error bola?
```

### Methods

| Method | JSON-RPC | Kya deta hai |
|---|---|---|
| `connect()` | `initialize` + `notifications/initialized` | `McpServerInfo` (name, version, protocolVersion, capabilities) |
| `ping()` | `ping` | `Json` |
| `listTools()` | `tools/list` | `std::vector<McpTool>` (name, description, inputSchema) |
| `callTool(name, args)` | `tools/call` | `McpToolResult` (text, isError, content) |
| `listResources()` | `resources/list` | `std::vector<McpResource>` (uri, name, description, mimeType) |
| `readResource(uri)` | `resources/read` | `std::vector<McpResourceContent>` (uri, mimeType, text) |
| `listPrompts()` | `prompts/list` | `std::vector<McpPrompt>` (name, description, arguments) |
| `getPrompt(name, args)` | `prompts/get` | `McpPromptResult` (description, messages) |
| `request(method, params)` | koi bhi | `Json` result |
| `notify(method, params)` | koi bhi (bina id) | kuch nahi |
| `toolDefs()` | `tools/list` | `std::vector<ToolDef>` — agent ke liye |
| `registerTools(registry)` | `tools/list` | MCP tools registry me daal deta hai (count wapas) |

Error aane par `McpError` (jo `AiError` se bana hai) throw hota hai aur
`lastError()` me JSON-RPC error object (code + message) mil jaata hai:

```cpp
try {
    mcp.request("resources/list");
} catch (const nova::Ai::McpError& e) {
    e.code();        // -32601 (method not found) ...
    e.what();        // "MCP error -32601: Method not found"
}
```

### Agent ke saath MCP

```cpp
nova::Ai::ToolRegistry tools = nova::Ai::ToolRegistry::builtins();
mcp.registerTools(tools);                 // MCP tools ab agent ke paas bhi hain

nova::Ai::Agent agent(ai, tools);
nova::Ai::AgentResult res = agent.run("file me kya likha hai?");
```

`registerTools()` har MCP tool ke liye ek handler banata hai jo `tools/call`
karta hai. Text content JSON ho to parse ho kar wapas jaata hai, warna
`{"text": "..."}` me wrap hota hai; `isError` true ho to handler throw karta
hai (agent use `{"error": ...}` bana deta hai).

### Transports

| Transport | Kab | Note |
|---|---|---|
| `MemoryTransport` | tests / offline | `push()` se canned jawab, `sent()` me bheje gaye messages |
| `StdioTransport` | asli MCP server (child process) | POSIX: `posix_spawnp` + pipes; Windows: `CreateProcessA` + `CreatePipe`; ek line = ek message |
| `McpHttpTransport` | HTTP POST wala server | har message ek `POST`, `Authorization: Bearer` optional; 202/204 = koi jawab nahi |

```cpp
// MemoryTransport — tests
auto transport = std::make_shared<nova::Ai::MemoryTransport>();
transport->pushJson(nova::Ai::JsonRpc::result("1", initializeResult));
nova::Ai::McpClient mcp(transport);
mcp.connect();
```

`StdioTransport::Config`: `command` (argv), `env` (extra env vars),
`timeoutSeconds`. `McpHttpTransport::Config`: `url`, `bearerToken`,
`timeoutSeconds`, `verifyTls`.

### StdioTransport — child process par JSON-RPC

`StdioTransport` ek child process spawn karta hai aur uske stdin/stdout par
line-framed JSON-RPC bhejta hai (MCP ka stdio framing: ek line = ek message).

```cpp
#include <nova/Ai/Mcp.hpp>

nova::Ai::StdioTransport::Config config;
config.command = {"npx", "-y", "@modelcontextprotocol/server-filesystem", "/tmp"};
config.env = nova::Ai::Json{{"LOG_LEVEL", "debug"}};   // optional
config.timeoutSeconds = 30;                            // jawab ka intezaar

auto transport = std::make_shared<nova::Ai::StdioTransport>(config);
nova::Ai::McpClient mcp(transport);
mcp.connect();                                          // start() + initialize
for (const auto& tool : mcp.listTools()) { /* ... */ }
```

- `command` khali ho to `start()` `AiError` throw karta hai.
- Command PATH par nahi mila to bhi saaf `AiError` aata hai (crash nahi).
- `timeoutSeconds` se jawab ka intezaar tay hota hai; time par jawab na
aaye ya child band ho jaye to `send()` `AiError` throw karta hai.
- Notifications (`id` ke bina, jaise `notifications/initialized`) par jawab
ka intezaar nahi hota — `send()` khali string lautata hai.
- `send()` khud `start()` kar deta hai, isliye pehle se `mcp.connect()`
call karna zaroori nahi.

**Platform ke hisaab se:**

| | POSIX | Windows |
|---|---|---|
| Spawn | `posix_spawnp` (PATH par dhoondta hai) | `CreateProcessA` (PATH par dhoondta hai) |
| Pipes | `pipe()` + `dup2` (file actions) | `CreatePipe` + `SetHandleInformation(HANDLE_FLAG_INHERIT)` |
| Jawab ka wait | `poll()` + `read()` | `PeekNamedPipe` + `ReadFile` (5ms polling) |
| Env | `environ` + `Config::env` ka override | `GetEnvironmentStringsA` + `Config::env` ka override |
| Child band | `SIGTERM`, phir `SIGKILL` | `TerminateProcess`, phir `WaitForSingleObject` |

Windows par `Config::env` ke keys case-sensitive match hote hain (jaisa
bheje gaye hain). Child ki stderr parent ki stderr par jaati hai (na ho to
`NUL` par) — stdout kabhi mix nahi hota, warna JSON-RPC lines tootti hain.

**Cleanup:** `stop()` pehle child ka stdin band karta hai (child ko EOF
milta hai aur wo khud nikal sakta hai), phir thoda wait karke process
zabardasti band karta hai aur handles `CloseHandle` / `close()` ho jaate
hain. `~StdioTransport()` khud `stop()` call karta hai, isliye scope se
bahar nikalte hi child mar jata hai — alag se kuch karna nahi padta.

`started()` batata hai ki child chal raha hai kya, aur `pid()` uski pid
(Windows par process id) deta hai.

### JSON-RPC 2.0 helpers

`nova::Ai::JsonRpc` namespace:

| Function | Kya banata hai |
|---|---|
| `JsonRpc::version()` | `"2.0"` |
| `JsonRpc::nextId()` | naya unique id string |
| `JsonRpc::request(id, method, params)` | request object |
| `JsonRpc::notification(method, params)` | notification (koi `id` nahi) |
| `JsonRpc::result(id, value)` | success response |
| `JsonRpc::errorObject(id, code, message, data)` | error response |

Structs: `JsonRpcRequest`, `JsonRpcResponse`, `JsonRpcError` — sab me
`toJson()` / `fromJson()` hai.

---

## 7. Testing (offline)

Do fake cheezein kaafi hain:

```cpp
// 1. LLM ke liye — AiClient ka transport
class FakeTransport : public nova::Ai::Transport {
    nova::Ai::TransportResponse send(const nova::Ai::TransportRequest&) override;
};
ai.setTransport(std::make_shared<FakeTransport>());

// 2. MCP server ke liye — MemoryTransport
auto transport = std::make_shared<nova::Ai::MemoryTransport>();
transport->pushJson(nova::Ai::JsonRpc::result("1", initResult));
```

`Planner` ke liye ek lambda (`ThinkFn`) ya `MemoryTransport` jaisa canned
jawab kaafi hai. Example test: `tests/Ai/AiAgentTest.cpp`.

### Live stdio test

`tests/Ai/AiMcpStdioTest.cpp` asli child process ke saath chalta hai: ek
chhota python MCP echo server spawn hota hai (`python3` PATH par hona
chahiye) aur uske upar real `McpClient` + `StdioTransport`:

- `initialize` handshake (server ka `serverInfo`, `protocolVersion`)
- `tools/list`, `tools/call` ka normal jawab
- unknown tool -> JSON-RPC error -> `McpError` (aur uske baad stream phir
bhi saaf)
- `timeoutSeconds` se timeout, aur child band ho jaye to EOF wala `AiError`
- aisa command jo hai hi nahi -> saaf `AiError`, crash nahi

`python3` na mile to test `[skip] python3 nahi mila` print karke pass ho
jata hai — CI me python ke bina bhi fail nahi hota.

---

## 8. Files

| File | Kya |
|---|---|
| `include/nova/Ai/Agent.hpp`, `src/Ai/Agent.cpp` | `ToolRegistry`, `Memory`, `Planner`, `Agent` |
| `include/nova/Ai/Mcp.hpp`, `src/Ai/Mcp.cpp` | `McpClient`, `JsonRpc`, transports |
| `tests/Ai/AiAgentTest.cpp` | offline test suite |
| `tests/Ai/AiMcpStdioTest.cpp` | live stdio test (python echo server) |
| `examples/ai_agent.cpp` | chalta hua example (registry, memory, planner, MCP, loop) |

Related: `docs/ai-client.md` (client, tool calling, streaming),
`docs/ai-local.md` (tensor, tokenizer, vector store, RAG).
