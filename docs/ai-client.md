# AI client core (Section F, part 1)

Nova ka AI layer: OpenAI-compatible chat client, Anthropic aur Gemini ka
mapping, SSE streaming, tool calling, retry/timeout/rate-limit, token
accounting, prompt templates aur conversation manager.

`#include <nova/Ai/Client.hpp>` (ya poora umbrella `<nova/Ai.hpp>`).

> Poora module bina internet ke test hota hai: `Transport` pluggable hai aur
> `baseUrl` settable — tests `127.0.0.1:0` par fake server chalate hain.

---

## 1. Quick start

```cpp
#include <nova/Ai/Client.hpp>

nova::Ai::AiConfig config;
config.apiKey = "sk-...";              // ya NOVA_AI_KEY env se padho
config.model  = "gpt-4o-mini";

nova::Ai::AiClient ai(config);

nova::Ai::ChatRequest req;
req.withSystem("tum Hindi me jawab do").withUser("2+2?");
nova::Ai::ChatResponse res = ai.chat(req);

std::cout << res.text;                 // "4"
std::cout << res.usage.totalTokens;    // is request ke tokens
```

Har galti `nova::Ai::AiError` (jo `std::runtime_error` hai) me aati hai:

```cpp
try {
    ai.chat(req);
} catch (const nova::Ai::AiError& e) {
    e.what();       // message
    e.status();     // HTTP status (0 = network problem)
    e.retryable();  // 429 / 5xx / network -> true
}
```

---

## 2. `nova::Ai::AiConfig` — setting

| field | default | matlab |
|---|---|---|
| `provider` | `Provider::OpenAI` | `OpenAI` / `Anthropic` / `Gemini` |
| `baseUrl` | khali -> `defaultBaseUrl(provider)` | `https://api.openai.com/v1` wagaira; test me `http://127.0.0.1:PORT/v1` |
| `apiKey` | khali | OpenAI: `Authorization: Bearer`, Anthropic: `x-api-key`, Gemini: `x-goog-api-key` |
| `organization` | khali | OpenAI ka `OpenAI-Organization` header |
| `model` | `gpt-4o-mini` | request me model na diya ho to yahi |
| `anthropicVersion` | `2023-06-01` | Anthropic ka `anthropic-version` header |
| `temperature` | `-1` | `< 0` = bhejo hi nahi (provider ka default) |
| `maxTokens` | `0` | `0` = bhejo hi nahi (Anthropic par 1024 chala jaata hai) |
| `extraBody` | `{}` | har request ke body me jod diye jaate hain — `chat()`, `chatStream()` aur `complete()` teeno par |
| `timeoutSeconds` | `60` | ek HTTP call ka timeout |
| `maxRetries` | `2` | 429 / 5xx / network error par kitni baar aur |
| `retryBaseDelayMs` | `200` | exponential backoff ka base (200, 400, 800...) |
| `retryMaxDelayMs` | `5000` | backoff ki deewar; `Retry-After` header bhi isi me cap hota hai |
| `requestsPerSecond` | `0` | `0` = rate limit off; warna client-side token bucket |
| `rateBurst` | `0` | `0` = jitna rps utna burst |

Chaining bhi hai: `ai.setApiKey("...").setModel("...").setTimeoutSeconds(30)`.

---

## 3. `nova::Ai::Client` — calls

```cpp
ChatResponse chat(const ChatRequest&);                            // POST /chat/completions
ChatResponse chat(const std::vector<Message>&, const std::string& model = "");
ChatResponse chat(const std::string& userText);                   // ek hi user message
ChatResponse complete(const std::string& prompt, const std::string& model = "");  // legacy /completions (sirf OpenAI)
std::vector<std::string> models();                                // GET /models
ChatResponse chatStream(const ChatRequest&, const DeltaHandler& onDelta);
std::string  chatStreamText(const std::string& userText, const DeltaHandler& = nullptr, ...);
ChatResponse chatWithTools(const ChatRequest&, const ToolHandler&, int maxRounds = 8);
```

### `ChatRequest`

```cpp
nova::Ai::ChatRequest req;
req.withModel("gpt-4o-mini")
   .withSystem("tum helpful ho")
   .withUser("2+2?")
   .withTemperature(0.2)
   .withMaxTokens(256)
   .withTopP(0.9)
   .withStop("\n\n")
   .withTool(weatherTool)
   .withToolChoice("auto")          // "auto" | "none" | "required" | tool ka naam
   .withExtra(nova::Json{{"seed", 7}});
req.addMessage(nova::Ai::Message::assistant("4"));   // multi-turn
```

`ChatResponse`: `text`, `id`, `model`, `finishReason`, `toolCalls`, `usage`, `raw`
(poora provider JSON), plus `hasToolCalls()`, `hasText()`, `findToolCall(name)`.

### Messages

```cpp
Message::system("...");
Message::user("...");
Message::assistant("...");
Message::tool(toolCallId, content, name);            // tool ka jawab
Message::assistantCalls(toolCalls, content = "");    // assistant ne tool maanga
```

---

## 4. Providers — ek hi call, teen backend

`Provider::OpenAI`, `Provider::Anthropic`, `Provider::Gemini` (ya string se
`providerFromName("claude")`, `providerFromName("gemini")`,
`providerFromName("openai-compatible")`).

`nova::Ai::ProviderMapper` mapping karta hai — user ko provider ke fields se
nahi khelna padta:

| Nova | OpenAI | Anthropic | Gemini |
|---|---|---|---|
| chat path | `/chat/completions` | `/messages` | `/models/{model}:generateContent` |
| stream path | `/chat/completions` (stream:true) | `/messages` (stream:true) | `/models/{model}:streamGenerateContent?alt=sse` |
| system message | messages me ek turn | top-level `system` | `systemInstruction` |
| assistant role | `assistant` | `assistant` | `model` |
| tool definition | `tools[].function` | `tools[].input_schema` | `tools[].functionDeclarations` |
| tool choice | `tool_choice` string | `tool_choice.type` | `toolConfig.functionCallingConfig` |
| tool result | `role:"tool"` | user ka `tool_result` block | `functionResponse` part |
| usage | `prompt_tokens` / `completion_tokens` | `input_tokens` / `output_tokens` | `promptTokenCount` / `candidatesTokenCount` |
| auth header | `Authorization: Bearer` | `x-api-key` + `anthropic-version` | `x-goog-api-key` |

Anthropic par `max_tokens` dena zaroori hai — Nova `maxTokens` na ho to 1024
bhej deta hai. Legacy `/completions` sirf OpenAI (ya OpenAI-compatible) par
chalta hai; baaki par `AiError` throw hota hai.

---

## 5. Streaming (SSE)

```cpp
nova::Ai::ChatResponse res = ai.chatStream(req, [](const std::string& delta) {
    std::cout << delta;              // tukda-tukda text
});

// ya bas poora text
std::string poora = ai.chatStreamText("ek kahani sunao");

// ya khud SSE parse karo (tests/tools ke liye)
auto events = nova::Ai::SseParser::parseAll(body);
```

`SseParser` line-buffered hai: `feed()` me koi bhi tukda daal do, aadhi line
buffer me reh jaati hai, event tab fire hota hai jab blank line aaye. Support:
`data:` (multi-line, `\n` se juda), `event:`, `id:`, `retry:`, `:` comments,
`[DONE]`, CRLF.

`StreamAssembler` deltas ko jod ke poora `ChatResponse` deta hai — text,
tool calls (tukdon me aate hain, index se jude rehte hain) aur usage.

> `config.extraBody` (`setExtraBody()` se set kiya hua `seed`,
> `reasoning_effort`, `response_format` waghairah) `chatStream()` aur
> `complete()` me bhi jaata hai — pehle sirf `chat()` me merge hota tha aur
> streaming path par chup-chaap drop ho jata tha. Request ka apna
> `ChatRequest::extraBody` config ke upar bhaari padta hai.

> Note: streaming ab asli (incremental) hai. `nova::Http::Client::postStream()`
> (ya generic `requestStream()`) httplib ke content-receiver se body tukdon me
> padhta hai, aur `nova::Ai::HttpTransport::sendStream()` POST requests isi par
> bhejta hai — isliye `chatStream()` ke `onDelta` callbacks bytes aate-aate hi
> chalte hain, jawab poora aane ka intezaar nahi karna padta. Non-POST methods
> aur doosre transports ke liye `Transport::sendStream()` ka purana default
> (poora body ek chunk me) hi chalta hai. Sink `false` return karke transfer
> beech me rok sakta hai — tab bhi status/headers mil jaate hain.

---

## 6. Tool / function calling

```cpp
nova::Ai::ToolDef weather("get_weather", "Shehar ka mausam batao");
weather.param("city", "string", "shehar ka naam")
       .param("units", "string", "metric ya imperial", false);   // false = optional

req.withTool(weather);

nova::Ai::ChatResponse res = ai.chatWithTools(req, [](const nova::Ai::ToolCall& call) {
    // call.name, call.id, call.arguments (JSON text), call.argumentsJson()
    nova::Json result = nova::Json::object();
    result["temp"] = 31;
    return result;                       // string return karo to waisa hi chala jaata hai
});
```

Loop kaise chalta hai: model tool maange to assistant ka message (tool calls ke
saath) aur har call ka result (`role:"tool"`) request me jud jaate hain, phir
dobara call hota hai — jab tak model seedha jawab na de de, ya `maxRounds`
khatam na ho jaaye. Handler na diya ho to `AiError`.

---

## 7. Retry, timeout, rate limit, usage

- **Retry**: 429, 5xx aur network error (status 0) par exponential backoff —
  `retryBaseDelayMs * 2^attempt`, `retryMaxDelayMs` par cap. Server ne
  `Retry-After` diya ho to wahi (cap ke andar) use hota hai. 4xx (429 chhod ke)
  par retry nahi. Streaming me data aana shuru ho gaya ho to retry nahi hota.
- **Timeout**: `timeoutSeconds` transport tak jaata hai.
- **Rate limit**: client-side token bucket, `requestsPerSecond` + `rateBurst`.
- **Usage**:

```cpp
res.usage;              // is request ke prompt/completion/total tokens
ai.totalUsage();        // client ke sab requests ka jod
ai.lastUsage();         // aakhri request
ai.requestCount();      // kitni HTTP calls gayi (retry ke saath)
ai.retryCount();        // unme se kitni retry thi
ai.resetUsage();        // sab counter zero
```

---

## 8. `PromptTemplate` — `{{variable}}` engine

```cpp
nova::Ai::PromptTemplate tpl("Tum {{role}} ho, naam {{name}}.");
tpl.set("role", "teacher").set("name", "Nova");
tpl.render();                       // "Tum teacher ho, naam Nova."
```

| syntax | matlab |
|---|---|
| `{{name}}` | value, HTML-escaped (`& < > " '`) |
| `{{{name}}}` | raw value, bina escape |
| `{{ user.city }}` | dotted path, object ke andar |
| `{{name \| default:"anon"}}` | filter: `default:"x"`, `upper`, `lower`, `trim`, `json` |
| `{{! comment }}` | comment, output me nahi |
| `{{#if flag}}...{{else}}...{{/if}}` | truthy check (`!flag` bhi chalta hai) |
| `{{#unless flag}}...{{/unless}}` | ulta check |
| `{{#each items}}...{{else}}...{{/each}}` | loop; andar `{{this}}`, `{{@index}}`, `{{@key}}`, aur object ke fields |

```cpp
tpl.setEscapeMode(PromptTemplate::EscapeMode::None);   // prompt me escape nahi chahiye to
tpl.setDefault("name", "guest");                        // value na di ho to
tpl.strict();                                           // missing variable par throw
tpl.variables();                                        // template me jo maanga gaya
tpl.missingVariables();                                 // jo diya hi nahi

nova::Ai::PromptTemplate::renderString("hi {{a}}", nova::Json{{"a", "Nova"}});
nova::Ai::PromptTemplate::htmlEscape("<b>");
```

### `ChatPromptBuilder` — template se chat messages

```cpp
nova::Ai::ChatPromptBuilder builder;
builder.system("Tum {{lang}} me jawab do")
       .example("2+2?", "4")          // few-shot (user + assistant ka joda)
       .user("{{question}}")
       .set("lang", "Hindi")
       .set("question", "5+5?");

std::vector<nova::Ai::Message> messages = builder.build();
nova::Ai::ChatRequest req = builder.toRequest("gpt-4o-mini");
```

---

## 9. `Conversation` — chat history

```cpp
nova::Ai::Conversation chat("tum helpful ho");       // system prompt alag rehta hai
chat.addUser("2+2?");
nova::Ai::ChatResponse res = ai.chat(chat.toRequest());
chat.addResponse(res);                              // assistant ka jawab (tool calls ke saath)

chat.messageCount();         // turns (system message count me nahi)
chat.requestMessages();      // system + saare turns
chat.approximateTokens();    // 4 chars ~ 1 token ka andaza
chat.trim(20, 4000);         // 20 messages / ~4000 tokens ka budget
chat.dump();                 // JSON string
nova::Ai::Conversation back = nova::Ai::Conversation::parse(json);
```

`trim()` purane messages front se kaatta hai — system prompt kabhi nahi katta,
aur jis assistant message ke tool calls kat gaye uske `tool` results bhi saath
jaate hain (orphan tool message provider ko nahi jaata).

Tool wale turns:

```cpp
chat.addAssistantToolCalls(res.toolCalls, res.text);
chat.addToolResult(call.id, result.dump(), call.name);
```

---

## 10. Transport — network pluggable hai

```cpp
class MyTransport : public nova::Ai::Transport {
public:
    nova::Ai::TransportResponse send(const nova::Ai::TransportRequest& req) override;
};

ai.setTransport(std::make_shared<MyTransport>());     // tests/mock
```

Default `HttpTransport` `nova::Http::Client` (cpp-httplib) ke upar hai; httplib
ka koi header public API me nahi aata. `TransportResponse` me `status`
(0 = network fail), `body`, `headers`, `error` hote hain.

---

## 11. Files

| file | kya hai |
|---|---|
| `include/nova/Ai/Types.hpp` | `Provider`, `Role`, `Message`, `ToolCall`, `ToolDef`, `Usage`, `ChatRequest`, `ChatResponse`, `AiError` |
| `include/nova/Ai/Client.hpp` | `AiConfig`, `AiClient` |
| `include/nova/Ai/Provider.hpp` | `ProviderMapper` (request/response mapping) |
| `include/nova/Ai/Sse.hpp` | `SseEvent`, `SseParser` |
| `include/nova/Ai/Stream.hpp` | `StreamDelta`, `StreamAssembler` |
| `include/nova/Ai/PromptTemplate.hpp` | `PromptTemplate`, `ChatPromptBuilder` |
| `include/nova/Ai/Conversation.hpp` | `Conversation` |
| `include/nova/Ai/Transport.hpp` | `Transport`, `HttpTransport` |
| `tests/Ai/AiClientTest.cpp` | poora offline test suite |
| `examples/ai_chat.cpp` | chalta-phirta example |

## 12. Test

```bash
cmake --build build --target AiClientTest -j8
./build/AiClientTest        # ALL CHECKS PASSED
```

Test me internet nahi chahiye: mapping/streaming/retry/usage/template/
conversation sab `FakeTransport` se, aur ek round trip `nova::Http::Server` ke
fake OpenAI endpoint (`127.0.0.1:0`) par.
