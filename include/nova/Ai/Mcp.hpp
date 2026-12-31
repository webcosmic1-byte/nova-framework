#pragma once

// ============================================================
//  nova::Ai::McpClient — Model Context Protocol (JSON-RPC 2.0) client
//
//  MCP server se baat karne ka client: initialize handshake, tools/list,
//  tools/call, resources/list, resources/read, prompts/list, prompts/get
//  aur ping. Sab JSON-RPC 2.0 messages hain (id wale request, aur
//  id-less notification).
//
//  Transport pluggable hai:
//      MemoryTransport  -> queue of messages (tests, offline)
//      StdioTransport   -> child process, stdin/stdout par JSON-RPC
//      McpHttpTransport -> ek HTTP endpoint par POST (streamable HTTP ka
//                          simple roop)
//
//  Usage:
//      auto transport = std::make_shared<nova::Ai::StdioTransport>(
//          nova::Ai::StdioTransport::Config{{"npx", "-y", "@modelcontextprotocol/server-filesystem", "/tmp"}});
//      nova::Ai::McpClient mcp(transport);
//      mcp.connect();                                   // initialize + initialized
//      for (const auto& tool : mcp.listTools()) { ... }
//      nova::Ai::McpToolResult res = mcp.callTool("read_file", {{"path", "/tmp/a.txt"}});
//
//  Agent ke saath:
//      nova::Ai::ToolRegistry tools = nova::Ai::ToolRegistry::builtins();
//      mcp.registerTools(tools);                        // MCP tools agent ke paas
//
//  Tests bilkul offline hain: MemoryTransport me canned JSON-RPC jawab
//  pehle se daal dete hain, koi process spawn nahi hota.
// ============================================================

#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nova/Ai/Agent.hpp>
#include <nova/Ai/Types.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  JsonRpc — JSON-RPC 2.0 ke chhote helpers
// ============================================================
namespace JsonRpc {

const char* version();                                   // "2.0"

// naya unique id ("1", "2", ...)
std::string nextId();

Json request(const std::string& id, const std::string& method,
             const Json& params = Json::object());
Json notification(const std::string& method, const Json& params = Json::object());
Json result(const std::string& id, const Json& value);
Json errorObject(const std::string& id, int code, const std::string& message,
                 const Json& data = Json());

} // namespace JsonRpc

// ============================================================
//  JsonRpcError — response ka error object
// ============================================================
struct JsonRpcError {
    int code = 0;
    std::string message;
    Json data = Json();

    bool ok() const { return code == 0 && message.empty(); }
    Json toJson() const;
    static JsonRpcError fromJson(const Json& json);
};

// ============================================================
//  JsonRpcRequest / JsonRpcResponse
// ============================================================
struct JsonRpcRequest {
    std::string id;                                      // khali -> notification
    std::string method;
    Json params = Json::object();

    bool isNotification() const { return id.empty(); }
    Json toJson() const;
    static JsonRpcRequest fromJson(const Json& json);
};

struct JsonRpcResponse {
    std::string id;
    Json result = Json();
    JsonRpcError error;
    Json raw = Json();

    bool ok() const { return error.ok(); }
    bool hasError() const { return !error.ok(); }
    Json toJson() const;
    static JsonRpcResponse fromJson(const Json& json);
};

// ============================================================
//  McpError — JSON-RPC error object ka exception roop
//
//  AiError se hi banta hai, saath me protocol ka code bhi rakhta hai
//  (-32601 = method not found, -32602 = invalid params, ...).
// ============================================================
class McpError : public AiError {
public:
    McpError(const std::string& message, int code = 0);
    int code() const { return code_; }

private:
    int code_ = 0;
};

// ============================================================
//  McpTransport — message bhejo, jawab lo
//
//  send(): ek JSON-RPC message ka text lo, jawab ka text do.
//          Notification (id nahi) par khali string wapas karo.
//  start()/stop(): child process wale transport ke liye.
// ============================================================
class McpTransport {
public:
    virtual ~McpTransport() = default;

    virtual void start() {}
    virtual void stop() {}
    virtual bool started() const { return true; }

    virtual std::string send(const std::string& message) = 0;

    // ek line ka JSON parse karo (kuch transports ise reuse karte hain)
    static Json parseMessage(const std::string& text);
};

// ============================================================
//  MemoryTransport — queue based transport (tests / offline)
//
//  sent  : jo messages bheje gaye (poore text ke saath)
//  inbox : pehle se bhare hue jawab — send() unme se ek nikalta hai
// ============================================================
class MemoryTransport : public McpTransport {
public:
    MemoryTransport() = default;

    void push(const std::string& message);
    void pushJson(const Json& message);
    // aage ke requests ke liye canned JSON-RPC error jawab
    void pushError(const std::string& id, int code, const std::string& message);

    std::string send(const std::string& message) override;

    const std::vector<std::string>& sent() const { return sent_; }
    std::vector<Json> sentJson() const;
    std::size_t pendingReplies() const { return inbox_.size(); }
    void clear();
    void clearSent();

    // jo bhi aaya par jawab nahi tha use yahan rakha jaata hai (debug)
    const std::vector<std::string>& unmatched() const { return unmatched_; }

private:
    std::vector<std::string> sent_;
    std::deque<std::string> inbox_;
    std::vector<std::string> unmatched_;
};

// ============================================================
//  StdioTransport — child process ke stdin/stdout par JSON-RPC
//
//  Ek line = ek message (MCP ka stdio framing yahi hai).
//  POSIX par posix_spawnp + pipe.
//  Windows par CreateProcessA + CreatePipe (same API, same framing).
//  Child process stop()/destructor me band hota hai.
// ============================================================
class StdioTransport : public McpTransport {
public:
    struct Config {
        std::vector<std::string> command;     // argv, khali nahi
        Json env = Json::object();            // extra env vars (string -> string)
        int timeoutSeconds = 30;              // jawab ka intezaar
    };

    explicit StdioTransport(Config config);
    ~StdioTransport() override;

    void start() override;
    void stop() override;
    bool started() const override { return child_ != -1; }
    std::string send(const std::string& message) override;

    const Config& config() const { return config_; }
    long long pid() const { return child_; }   // POSIX pid / Windows process id

private:
    bool writeLine(const std::string& line);
    bool readLine(std::string& line, int timeoutSeconds);

    Config config_;
    long long child_ = -1;                     // -1 = child nahi chal raha
#if defined(_WIN32)
    void* process_ = nullptr;                  // HANDLE (CreateProcess se)
    void* stdinWrite_ = nullptr;               // HANDLE: child ka stdin (hum likhte hain)
    void* stdoutRead_ = nullptr;               // HANDLE: child ka stdout (hum padhte hain)
#else
    int inFd_ = -1;      // child ka stdout (hum padhte hain)
    int outFd_ = -1;     // child ka stdin (hum likhte hain)
#endif
    std::string readBuffer_;   // adhura padha hua line
};

// ============================================================
//  McpHttpTransport — JSON-RPC ko HTTP POST par bhejo
//
//  Har message ek POST hai (Content-Type: application/json). Response
//  ka body JSON-RPC jawab hota hai; 202/204 aaya to koi jawab nahi
//  (notification).
// ============================================================
class McpHttpTransport : public McpTransport {
public:
    struct Config {
        std::string url;
        std::string bearerToken;              // khali = Authorization header nahi
        int timeoutSeconds = 30;
        bool verifyTls = true;
    };

    explicit McpHttpTransport(Config config);

    std::string send(const std::string& message) override;
    const Config& config() const { return config_; }

private:
    Config config_;
};

// ============================================================
//  MCP ke data types
// ============================================================
struct McpClientInfo {
    std::string name = "nova";
    std::string version = "1.0.0";
};

struct McpServerInfo {
    std::string name;
    std::string version;
    std::string protocolVersion;
    Json capabilities = Json::object();
    Json raw = Json::object();

    Json toJson() const;
};

struct McpTool {
    std::string name;
    std::string description;
    Json inputSchema = Json::object();
    Json raw = Json::object();

    // agent ke liye ToolDef (name + description + inputSchema -> properties)
    ToolDef toToolDef() const;
    Json toJson() const;
};

struct McpToolResult {
    std::string text;                       // saare text content jod ke
    bool isError = false;
    Json content = Json::array();           // raw content array
    Json raw = Json::object();

    Json toJson() const;
};

struct McpResource {
    std::string uri;
    std::string name;
    std::string description;
    std::string mimeType;
    Json raw = Json::object();
};

struct McpResourceContent {
    std::string uri;
    std::string mimeType;
    std::string text;                       // text content (blob ho to khali)
    Json raw = Json::object();
};

struct McpPromptArgument {
    std::string name;
    std::string description;
    bool required = false;
};

struct McpPrompt {
    std::string name;
    std::string description;
    std::vector<McpPromptArgument> arguments;
    Json raw = Json::object();
};

struct McpPromptMessage {
    std::string role;                       // "user" | "assistant"
    std::string text;
    Json raw = Json::object();
};

struct McpPromptResult {
    std::string description;
    std::vector<McpPromptMessage> messages;
    Json raw = Json::object();
};

// ============================================================
//  McpConfig
// ============================================================
struct McpConfig {
    std::string protocolVersion = "2024-11-05";
    McpClientInfo clientInfo;
    int timeoutSeconds = 30;
    bool autoInitialize = true;             // listTools() se pehle khud connect kar le?
};

// ============================================================
//  McpClient
//
//  connect():      initialize request + notifications/initialized
//  request():      koi bhi JSON-RPC method (error -> McpError)
//  notify():       notification (jawab nahi maangta)
//  ping(), listTools(), callTool(), listResources(), readResource(),
//  listPrompts(), getPrompt()
//  toolDefs() / registerTools(): MCP tools ko agent ke registry me
// ============================================================
class McpClient {
public:
    explicit McpClient(std::shared_ptr<McpTransport> transport, McpConfig config = McpConfig());
    ~McpClient();

    // ---- config / state ----
    McpClient& setProtocolVersion(const std::string& version);
    McpClient& setClientInfo(const McpClientInfo& info);
    McpClient& setTimeoutSeconds(int seconds);
    McpConfig& config() { return config_; }
    const McpConfig& config() const { return config_; }

    bool connected() const { return connected_; }
    const McpServerInfo& serverInfo() const { return server_; }
    std::shared_ptr<McpTransport> transport() const { return transport_; }

    // ---- lifecycle ----
    void start();                            // transport.start() (agar ho)
    void stop();                             // transport.stop()
    McpServerInfo connect();                 // initialize + initialized
    void disconnect();                       // connected_ = false

    // ---- JSON-RPC core ----
    Json request(const std::string& method, const Json& params = Json::object());
    void notify(const std::string& method, const Json& params = Json::object());
    Json requestRaw(const Json& requestJson);       // poora message bhejo

    // ---- MCP methods ----
    Json ping();
    std::vector<McpTool> listTools();
    McpToolResult callTool(const std::string& name, const Json& args = Json::object());
    std::vector<McpResource> listResources();
    std::vector<McpResourceContent> readResource(const std::string& uri);
    std::vector<McpPrompt> listPrompts();
    McpPromptResult getPrompt(const std::string& name, const Json& args = Json::object());

    // ---- agent integration ----
    std::vector<ToolDef> toolDefs();
    // har MCP tool ko registry me daal do; handler callTool() karta hai aur
    // text content JSON ho to parse karke wapas deta hai
    std::size_t registerTools(ToolRegistry& registry);

    // ---- last error (request() ke baad) ----
    const JsonRpcError& lastError() const { return lastError_; }

private:
    std::shared_ptr<McpTransport> transport_;
    McpConfig config_;
    McpServerInfo server_;
    bool connected_ = false;
    bool started_ = false;
    JsonRpcError lastError_;
    std::size_t idCounter_ = 0;

    std::string nextId();
    Json sendRequest(const std::string& method, const Json& params, bool isNotification);
};

} // namespace Ai
} // namespace nova
