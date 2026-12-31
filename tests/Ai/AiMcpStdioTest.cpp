// ============================================================
//  tests/Ai/AiMcpStdioTest.cpp — Section F, part 4 (live stdio transport)
//
//  Ye test asli child process ke saath chalta hai: ek chhota python MCP
//  echo server spawn hota hai aur uske upar real McpClient +
//  StdioTransport chalta hai (initialize handshake, tools/list,
//  tools/call, error response, timeout, EOF).
//
//  Agar python3 PATH par nahi mila to test SKIP ho jata hai (pass, fail
//  nahi) — koi network nahi, koi bada setup nahi.
// ============================================================

#include <nova/Ai/Mcp.hpp>
#include <nova/Test.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <process.h>
#else
#include <unistd.h>
#endif

using namespace nova;
using namespace nova::Ai;

namespace {

// ============================================================
//  Helper server ka python source
//
//  Stdin par ek line = ek JSON-RPC message; stdout par jawab.
//  initialize / tools/list / tools/call / ping handle karta hai.
//  "slow" tool 5 second so kar jawab deta hai (timeout test ke liye).
//  "nova/shutdown" method par jawab diye bina exit — EOF test ke liye.
// ============================================================
const char* kEchoServerSource = R"PY(import json
import os
import sys
import time

def send(obj):
    sys.stdout.write(json.dumps(obj) + "\n")
    sys.stdout.flush()

def reply(mid, result):
    send({"jsonrpc": "2.0", "id": mid, "result": result})

def fail(mid, code, message):
    send({"jsonrpc": "2.0", "id": mid, "error": {"code": code, "message": message}})

TOOLS = [
    {"name": "echo", "description": "text wapas bhejta hai",
     "inputSchema": {"type": "object",
                     "properties": {"text": {"type": "string"}},
                     "required": ["text"]}},
    {"name": "slow", "description": "5 second baad jawab",
     "inputSchema": {"type": "object", "properties": {}}},
]

VERSION = "1.0.0-" + os.environ.get("NOVA_MCP_TEST", "none")

for raw in sys.stdin:
    line = raw.strip()
    if not line:
        continue
    try:
        msg = json.loads(line)
    except ValueError:
        continue
    method = msg.get("method")
    mid = msg.get("id")
    params = msg.get("params") or {}
    if method == "nova/shutdown":
        break                      # jawab nahi, seedha band
    if mid is None:
        continue                   # notification (notifications/initialized)
    if method == "initialize":
        reply(mid, {"protocolVersion": "2024-11-05",
                    "capabilities": {"tools": {}},
                    "serverInfo": {"name": "nova-echo", "version": VERSION}})
    elif method == "tools/list":
        reply(mid, {"tools": TOOLS})
    elif method == "tools/call":
        name = params.get("name")
        args = params.get("arguments") or {}
        if name == "echo":
            reply(mid, {"content": [{"type": "text",
                                     "text": "echo: " + str(args.get("text", ""))}]})
        elif name == "slow":
            time.sleep(5)
            reply(mid, {"content": [{"type": "text", "text": "late"}]})
        else:
            fail(mid, -32602, "unknown tool: " + str(name))
    elif method == "ping":
        reply(mid, {})
    else:
        fail(mid, -32601, "method nahi mila: " + str(method))
)PY";

// ============================================================
//  chhote helpers
// ============================================================
std::string tempDir()
{
#if defined(_WIN32)
    const char* value = std::getenv("TEMP");
    if (value == nullptr || *value == '\0') value = std::getenv("TMP");
    return (value != nullptr && *value != '\0') ? std::string(value) : std::string(".");
#else
    const char* value = std::getenv("TMPDIR");
    return (value != nullptr && *value != '\0') ? std::string(value) : std::string("/tmp");
#endif
}

long long currentPid()
{
#if defined(_WIN32)
    return static_cast<long long>(_getpid());
#else
    return static_cast<long long>(getpid());
#endif
}

// python3 (ya Windows par python) PATH par hai kya — ek chhoti child
// process se check karte hain; na mile to khali string.
std::string findPython()
{
    for (const std::string& candidate : {"python3", "python"}) {
        try {
            StdioTransport::Config config;
            config.command = {candidate, "-c", "pass"};
            StdioTransport probe(config);
            probe.start();
            probe.stop();
            return candidate;
        } catch (const std::exception&) {
            // ye candidate nahi mila — agla try karo
        }
    }
    return "";
}

// helper server ka script file me likho, path wapas do
std::string writeServerScript()
{
    const std::string path =
        tempDir() + "/nova_mcp_echo_server_" + std::to_string(currentPid()) + ".py";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return "";
    out << kEchoServerSource;
    out.close();
    return path;
}

StdioTransport::Config serverConfig(const std::string& python, const std::string& script, int timeoutSeconds)
{
    StdioTransport::Config config;
    config.command = {python, script};
    config.timeoutSeconds = timeoutSeconds;
    config.env = Json{{"NOVA_MCP_TEST", "haan"}};      // env pass hota hai ya nahi, wahi check
    return config;
}

} // namespace

NOVA_TEST_MAIN("nova::Ai::StdioTransport (live)")

    // ---- 0. python dhoondo; na mile to gracefully skip ----
    const std::string python = findPython();
    if (python.empty()) {
        std::printf("[skip] python3 nahi mila — live stdio test chhoda\n");
        return Test::finish();
    }

    const std::string script = writeServerScript();
    NOVA_CHECK_FALSE(script.empty());
    if (script.empty()) {
        std::printf("[skip] helper script likh nahi paye\n");
        return Test::finish();
    }

    // ============================================================
    //  1. handshake + tools/list + tools/call + error response
    // ============================================================
    {
        auto transport = std::make_shared<StdioTransport>(serverConfig(python, script, 15));
        NOVA_CHECK_FALSE(transport->started());

        McpClient mcp(transport);
        const McpServerInfo server = mcp.connect();

        NOVA_CHECK_TRUE(mcp.connected());
        NOVA_CHECK_TRUE(transport->started());
        NOVA_CHECK_GT(transport->pid(), 0ll);
        NOVA_CHECK_STR_EQ(server.name, std::string("nova-echo"));
        NOVA_CHECK_STR_EQ(server.protocolVersion, std::string("2024-11-05"));
        // Config::env child tak pahuncha (server version me dikhta hai)
        NOVA_CHECK_STR_EQ(server.version, std::string("1.0.0-haan"));

        // ---- tools/list ----
        const std::vector<McpTool> tools = mcp.listTools();
        NOVA_CHECK_EQ(tools.size(), static_cast<std::size_t>(2));
        if (tools.size() == 2) {
            NOVA_CHECK_STR_EQ(tools[0].name, std::string("echo"));
            NOVA_CHECK_STR_EQ(tools[0].description, std::string("text wapas bhejta hai"));
            NOVA_CHECK_TRUE(tools[0].inputSchema.contains("properties"));
            NOVA_CHECK_STR_EQ(tools[1].name, std::string("slow"));
        }

        // ---- tools/call (normal jawab) ----
        const McpToolResult echoed = mcp.callTool("echo", Json{{"text", "namaste"}});
        NOVA_CHECK_FALSE(echoed.isError);
        NOVA_CHECK_STR_EQ(echoed.text, std::string("echo: namaste"));

        // ---- tools/call (unknown tool -> JSON-RPC error -> McpError) ----
        bool threw = false;
        int errorCode = 0;
        std::string errorMessage;
        try {
            mcp.callTool("aisa_tool_nahi_hai", Json::object());
        } catch (const McpError& e) {
            threw = true;
            errorCode = e.code();
            errorMessage = e.what();
        } catch (const std::exception& e) {
            threw = true;
            errorMessage = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_EQ(errorCode, -32602);
        NOVA_CHECK_TRUE(errorMessage.find("unknown tool") != std::string::npos);
        NOVA_CHECK_EQ(mcp.lastError().code, -32602);

        // ---- error ke baad stream saaf hai: agla call phir se chalta hai ----
        const McpToolResult again = mcp.callTool("echo", Json{{"text", "phir se"}});
        NOVA_CHECK_STR_EQ(again.text, std::string("echo: phir se"));

        // ---- ping (notification nahi, jawab aata hai) ----
        NOVA_CHECK_NO_THROW(mcp.ping());

        // ---- stop() child ko band karta hai ----
        mcp.stop();
        NOVA_CHECK_FALSE(transport->started());
        NOVA_CHECK_EQ(transport->pid(), -1ll);
    }

    // ============================================================
    //  2. timeout — server "slow" tool par 5s leta hai, hum 1s me hi
    //     haar maan lete hain (AiError, crash nahi)
    // ============================================================
    {
        auto transport = std::make_shared<StdioTransport>(serverConfig(python, script, 1));
        McpClient mcp(transport);
        mcp.connect();

        const auto start = std::chrono::steady_clock::now();
        bool timedOut = false;
        try {
            mcp.callTool("slow", Json::object());
        } catch (const AiError& e) {
            timedOut = true;
            NOVA_CHECK_TRUE(std::string(e.what()).find("timeout") != std::string::npos);
        } catch (const std::exception&) {
            timedOut = true;
        }
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - start)
                                   .count();
        NOVA_CHECK_TRUE(timedOut);
        NOVA_CHECK_LT(elapsedMs, 4000);        // 5s wale jawab se pehle hi laut aaye
    }

    // ============================================================
    //  3. EOF — child jawab diye bina band ho jata hai
    // ============================================================
    {
        auto transport = std::make_shared<StdioTransport>(serverConfig(python, script, 5));
        McpClient mcp(transport);
        mcp.connect();

        bool closed = false;
        try {
            mcp.request("nova/shutdown", Json::object());
        } catch (const AiError&) {
            closed = true;
        } catch (const std::exception&) {
            closed = true;
        }
        NOVA_CHECK_TRUE(closed);
    }

    // ============================================================
    //  4. failure path — aisa command jo hai hi nahi: saaf AiError
    // ============================================================
    {
        StdioTransport::Config missing;
        missing.command = {"nova-command-jo-hai-nahi-xyz"};
        missing.timeoutSeconds = 2;
        StdioTransport transport(missing);

        bool threw = false;
        std::string message;
        try {
            transport.start();
        } catch (const AiError& e) {
            threw = true;
            message = e.what();
        } catch (const std::exception& e) {
            threw = true;
            message = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_TRUE(message.find("nova-command-jo-hai-nahi-xyz") != std::string::npos);
        NOVA_CHECK_FALSE(transport.started());
        NOVA_CHECK_EQ(transport.pid(), -1ll);
    }

    // ---- khali command bhi saaf error deta hai ----
    {
        StdioTransport::Config empty;
        StdioTransport transport(empty);
        bool threw = false;
        try {
            transport.start();
        } catch (const AiError&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
    }

    // ---- helper script saaf karo ----
    std::remove(script.c_str());

NOVA_TEST_END()
