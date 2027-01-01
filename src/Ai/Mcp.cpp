// ============================================================
//  src/Ai/Mcp.cpp — MCP client (JSON-RPC 2.0) + transports
//
//  MemoryTransport tests ke liye, StdioTransport asli child process ke
//  liye (POSIX: posix_spawnp, Windows: CreateProcessA), aur
//  McpHttpTransport HTTP POST wale MCP servers ke liye.
// ============================================================

#include <nova/Ai/Mcp.hpp>

#include <nova/Ai/Types.hpp>
#include <nova/Http/Client.hpp>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <sstream>
#include <utility>

#if !defined(_WIN32)
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#else
// min/max macros windows.h se aate hain — wo std::min/max tod dete hain
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace nova {
namespace Ai {

// ============================================================
//  JsonRpc
// ============================================================
namespace JsonRpc {

const char* version()
{
    return "2.0";
}

std::string nextId()
{
    static std::atomic<long long> counter{0};
    return std::to_string(++counter);
}

Json request(const std::string& id, const std::string& method, const Json& params)
{
    Json out = Json::object();
    out["jsonrpc"] = "2.0";
    out["id"] = id;
    out["method"] = method;
    if (!params.isNull()) out["params"] = params;
    return out;
}

Json notification(const std::string& method, const Json& params)
{
    Json out = Json::object();
    out["jsonrpc"] = "2.0";
    out["method"] = method;
    if (!params.isNull()) out["params"] = params;
    return out;
}

Json result(const std::string& id, const Json& value)
{
    Json out = Json::object();
    out["jsonrpc"] = "2.0";
    out["id"] = id;
    out["result"] = value.isNull() ? Json::object() : value;
    return out;
}

Json errorObject(const std::string& id, int code, const std::string& message, const Json& data)
{
    Json error = Json::object();
    error["code"] = code;
    error["message"] = message;
    if (!data.isNull()) error["data"] = data;

    Json out = Json::object();
    out["jsonrpc"] = "2.0";
    out["id"] = id;
    out["error"] = error;
    return out;
}

} // namespace JsonRpc

// ============================================================
//  JsonRpcError
// ============================================================

Json JsonRpcError::toJson() const
{
    Json out = Json::object();
    out["code"] = code;
    out["message"] = message;
    if (!data.isNull()) out["data"] = data;
    return out;
}

JsonRpcError JsonRpcError::fromJson(const Json& json)
{
    JsonRpcError error;
    if (!json.isObject()) return error;
    error.code = json.value("code", Json(0)).toInt();
    error.message = json.value("message", Json("")).asString();
    if (json.contains("data")) error.data = json["data"];
    return error;
}

// ============================================================
//  JsonRpcRequest / JsonRpcResponse
// ============================================================

Json JsonRpcRequest::toJson() const
{
    if (isNotification()) return JsonRpc::notification(method, params);
    return JsonRpc::request(id, method, params);
}

JsonRpcRequest JsonRpcRequest::fromJson(const Json& json)
{
    JsonRpcRequest out;
    out.method = json.value("method", Json("")).asString();
    if (json.contains("id")) {
        const Json id = json["id"];
        if (id.isString()) {
            out.id = id.asString();
        } else if (id.isNumber()) {
            out.id = id.dump();
        }
    }
    if (json.contains("params")) out.params = json["params"];
    return out;
}

Json JsonRpcResponse::toJson() const
{
    if (hasError()) return JsonRpc::errorObject(id, error.code, error.message, error.data);
    return JsonRpc::result(id, result);
}

JsonRpcResponse JsonRpcResponse::fromJson(const Json& json)
{
    JsonRpcResponse out;
    out.raw = json;
    if (json.contains("id")) {
        const Json id = json["id"];
        if (id.isString()) {
            out.id = id.asString();
        } else if (id.isNumber()) {
            out.id = id.dump();
        }
    }
    if (json.contains("error") && json["error"].isObject()) {
        out.error = JsonRpcError::fromJson(json["error"]);
    } else if (json.contains("result")) {
        out.result = json["result"];
    }
    return out;
}

// ============================================================
//  McpError
// ============================================================

McpError::McpError(const std::string& message, int code)
    : AiError(message, 0, false), code_(code)
{
}

// ============================================================
//  McpTransport
// ============================================================

Json McpTransport::parseMessage(const std::string& text)
{
    Json parsed;
    if (!Json::tryParse(text, parsed)) {
        throw AiError("MCP: message valid JSON nahi hai: " + text.substr(0, 80));
    }
    return parsed;
}

// ============================================================
//  MemoryTransport
// ============================================================

void MemoryTransport::push(const std::string& message)
{
    inbox_.push_back(message);
}

void MemoryTransport::pushJson(const Json& message)
{
    inbox_.push_back(message.dump());
}

void MemoryTransport::pushError(const std::string& id, int code, const std::string& message)
{
    inbox_.push_back(JsonRpc::errorObject(id, code, message).dump());
}

std::string MemoryTransport::send(const std::string& message)
{
    sent_.push_back(message);

    const Json parsed = McpTransport::parseMessage(message);
    const bool isNotification = !parsed.contains("id") || parsed["id"].isNull();

    if (isNotification) return "";             // notification ka jawab nahi hota

    if (inbox_.empty()) {
        unmatched_.push_back(message);
        throw AiError("MemoryTransport: inbox khali hai — koi canned jawab nahi");
    }
    const std::string reply = inbox_.front();
    inbox_.pop_front();
    return reply;
}

std::vector<Json> MemoryTransport::sentJson() const
{
    std::vector<Json> out;
    out.reserve(sent_.size());
    for (const std::string& item : sent_) out.push_back(parseMessage(item));
    return out;
}

void MemoryTransport::clear()
{
    sent_.clear();
    inbox_.clear();
    unmatched_.clear();
}

void MemoryTransport::clearSent()
{
    sent_.clear();
}

// ============================================================
//  StdioTransport
// ============================================================

StdioTransport::StdioTransport(Config config) : config_(std::move(config)) {}

StdioTransport::~StdioTransport()
{
    stop();
}

#if defined(_WIN32)

namespace {

// GetLastError ka code readable text me
std::string windowsErrorText(unsigned long code)
{
    char* message = nullptr;
    const unsigned long n = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<LPSTR>(&message), 0, nullptr);
    std::string text = (n != 0 && message != nullptr) ? std::string(message, n)
                                                      : ("error " + std::to_string(code));
    if (message != nullptr) LocalFree(message);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

// ek argv item ko Windows command line ke liye quote karo
// (MSVC ke quoting rules: backslash aur quote ka jodha hisaab)
std::string quoteWindowsArg(const std::string& arg)
{
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) return arg;
    std::string out = "\"";
    std::size_t backslashes = 0;
    for (const char c : arg) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        if (c == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
            backslashes = 0;
            continue;
        }
        out.append(backslashes, '\\');
        backslashes = 0;
        out.push_back(c);
    }
    out.append(backslashes * 2, '\\');
    out.push_back('"');
    return out;
}

// argv -> ek command line string (CreateProcessA isi ko leta hai)
std::string buildWindowsCommandLine(const std::vector<std::string>& argv)
{
    std::string line;
    for (const std::string& item : argv) {
        if (!line.empty()) line.push_back(' ');
        line += quoteWindowsArg(item);
    }
    return line;
}

// current environment + config_.env ka override, "A=B\0C=D\0\0" roop me
std::string buildWindowsEnvBlock(const Json& extra)
{
    std::string block;
    LPCH current = GetEnvironmentStringsA();
    if (current != nullptr) {
        for (LPCH p = current; *p != '\0'; p += std::strlen(p) + 1) {
            const std::string entry(p);
            const std::size_t eq = entry.find('=');
            const std::string key = eq == std::string::npos ? entry : entry.substr(0, eq);
            if (extra.isObject() && extra.contains(key)) continue;   // override neeche
            block += entry;
            block.push_back('\0');
        }
        FreeEnvironmentStringsA(current);
    }
    if (extra.isObject()) {
        for (const auto& item : extra.items()) {
            if (!item.second.isString()) continue;
            block += item.first + "=" + item.second.asString();
            block.push_back('\0');
        }
    }
    block.push_back('\0');                                          // block ka ant
    return block;
}

} // namespace

void StdioTransport::start()
{
    if (child_ != -1) return;                      // pehle se chal raha hai
    if (config_.command.empty()) {
        throw AiError("StdioTransport: command khali hai");
    }

    const std::string commandLine = buildWindowsCommandLine(config_.command);

    SECURITY_ATTRIBUTES security;
    ZeroMemory(&security, sizeof security);
    security.nLength = sizeof security;
    security.lpSecurityDescriptor = nullptr;
    security.bInheritHandle = TRUE;                // child ko pipe ends chahiye

    HANDLE childStdinRead = nullptr;               // child ka stdin (read end)
    HANDLE childStdinWrite = nullptr;              // hum yahan likhte hain
    HANDLE childStdoutRead = nullptr;              // hum yahan se padhte hain
    HANDLE childStdoutWrite = nullptr;             // child ka stdout (write end)

    if (CreatePipe(&childStdinRead, &childStdinWrite, &security, 0) == FALSE) {
        throw AiError("StdioTransport: stdin pipe nahi bana: " +
                      windowsErrorText(static_cast<unsigned long>(GetLastError())));
    }
    // parent ke paas wale ends inherit nahi hone chahiye
    SetHandleInformation(childStdinWrite, HANDLE_FLAG_INHERIT, 0);

    if (CreatePipe(&childStdoutRead, &childStdoutWrite, &security, 0) == FALSE) {
        const unsigned long code = static_cast<unsigned long>(GetLastError());
        CloseHandle(childStdinRead);
        CloseHandle(childStdinWrite);
        throw AiError("StdioTransport: stdout pipe nahi bana: " + windowsErrorText(code));
    }
    SetHandleInformation(childStdoutRead, HANDLE_FLAG_INHERIT, 0);

    // child ki stderr parent ki stderr par (na ho to NUL par)
    HANDLE childStderr = GetStdHandle(STD_ERROR_HANDLE);
    HANDLE nulHandle = nullptr;
    if (childStderr == nullptr || childStderr == INVALID_HANDLE_VALUE) {
        nulHandle = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        childStderr = nulHandle;
    }

    STARTUPINFOA startup;
    ZeroMemory(&startup, sizeof startup);
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = childStdinRead;
    startup.hStdOutput = childStdoutWrite;
    startup.hStdError = childStderr;

    const std::string envBlock = buildWindowsEnvBlock(config_.env);
    std::vector<char> cmdBuffer(commandLine.begin(), commandLine.end());
    cmdBuffer.push_back('\0');
    std::vector<char> envBuffer(envBlock.begin(), envBlock.end());

    PROCESS_INFORMATION process;
    ZeroMemory(&process, sizeof process);

    // lpApplicationName null = PATH par dhoondo (posix_spawnp jaisa hi)
    const BOOL ok = CreateProcessA(nullptr, cmdBuffer.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW, envBuffer.data(), nullptr, &startup, &process);
    const unsigned long code = ok != FALSE ? 0ul : static_cast<unsigned long>(GetLastError());

    // child ke ends parent ke paas nahi rehte
    CloseHandle(childStdinRead);
    CloseHandle(childStdoutWrite);
    if (nulHandle != nullptr) CloseHandle(nulHandle);

    if (ok == FALSE) {
        CloseHandle(childStdinWrite);
        CloseHandle(childStdoutRead);
        throw AiError(std::string("StdioTransport: '") + config_.command[0] +
                      "' spawn nahi hua: " + windowsErrorText(code));
    }

    CloseHandle(process.hThread);                  // thread handle ki zaroorat nahi
    process_ = process.hProcess;
    stdinWrite_ = childStdinWrite;
    stdoutRead_ = childStdoutRead;
    child_ = static_cast<long long>(process.dwProcessId);
    readBuffer_.clear();
}

void StdioTransport::stop()
{
    // pehle child ka stdin band: usko EOF milta hai aur wo khud nikal sakta hai
    if (stdinWrite_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(stdinWrite_));
        stdinWrite_ = nullptr;
    }
    if (stdoutRead_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(stdoutRead_));
        stdoutRead_ = nullptr;
    }
    if (child_ != -1) {
        HANDLE process = static_cast<HANDLE>(process_);
        if (process != nullptr) {
            // 500ms ka mauka, phir zabardasti band
            if (WaitForSingleObject(process, 500) == WAIT_TIMEOUT) {
                TerminateProcess(process, 1);
                WaitForSingleObject(process, 2000);
            }
            CloseHandle(process);
            process_ = nullptr;
        }
        child_ = -1;
    }
    readBuffer_.clear();
}

bool StdioTransport::writeLine(const std::string& line)
{
    HANDLE handle = static_cast<HANDLE>(stdinWrite_);
    if (handle == nullptr) return false;
    std::string payload = line;
    if (payload.empty() || payload.back() != '\n') payload.push_back('\n');

    std::size_t written = 0;
    while (written < payload.size()) {
        DWORD n = 0;
        const DWORD want = static_cast<DWORD>(payload.size() - written);
        if (WriteFile(handle, payload.data() + written, want, &n, nullptr) == FALSE) return false;
        if (n == 0) return false;
        written += static_cast<std::size_t>(n);
    }
    return true;
}

bool StdioTransport::readLine(std::string& line, int timeoutSeconds)
{
    HANDLE handle = static_cast<HANDLE>(stdoutRead_);
    if (handle == nullptr) return false;

    const ULONGLONG waitMs = timeoutSeconds <= 0 ? 30000ull
                                                 : static_cast<ULONGLONG>(timeoutSeconds) * 1000ull;
    const ULONGLONG deadline = GetTickCount64() + waitMs;

    for (;;) {
        const std::size_t newline = readBuffer_.find('\n');
        if (newline != std::string::npos) {
            line = readBuffer_.substr(0, newline);
            readBuffer_.erase(0, newline + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return true;
        }

        // anonymous pipe par poll nahi hota — PeekNamedPipe se dekho
        DWORD available = 0;
        if (PeekNamedPipe(handle, nullptr, 0, nullptr, &available, nullptr) == FALSE) {
            // pipe toot gaya: ho sakta hai child ne aakhri line likh ke band kiya ho
            char tail[4096];
            DWORD got = 0;
            if (ReadFile(handle, tail, sizeof tail, &got, nullptr) != FALSE && got > 0) {
                readBuffer_.append(tail, static_cast<std::size_t>(got));
                continue;
            }
            return false;                          // EOF / child band
        }

        if (available == 0) {
            if (GetTickCount64() >= deadline) return false;   // timeout
            Sleep(5);
            continue;
        }

        char buffer[4096];
        const DWORD want = available > sizeof buffer ? static_cast<DWORD>(sizeof buffer) : available;
        DWORD got = 0;
        if (ReadFile(handle, buffer, want, &got, nullptr) == FALSE || got == 0) return false;
        readBuffer_.append(buffer, static_cast<std::size_t>(got));
    }
}

std::string StdioTransport::send(const std::string& message)
{
    if (!started()) start();

    const Json parsed = McpTransport::parseMessage(message);
    const bool isNotification = !parsed.contains("id") || parsed["id"].isNull();

    if (!writeLine(message)) {
        throw AiError("StdioTransport: child ke stdin par likh nahi paye");
    }
    if (isNotification) return "";                 // jawab nahi aayega

    std::string line;
    if (!readLine(line, config_.timeoutSeconds)) {
        throw AiError("StdioTransport: jawab ka timeout / child band ho gaya");
    }
    return line;
}

#else

void StdioTransport::start()
{
    if (child_ > 0) return;                    // pehle se chal raha hai
    if (config_.command.empty()) {
        throw AiError("StdioTransport: command khali hai");
    }

    int inPipe[2] = {-1, -1};                  // parent -> child (child ka stdin)
    int outPipe[2] = {-1, -1};                 // child -> parent (child ka stdout)
    if (pipe(inPipe) != 0) {
        throw AiError(std::string("StdioTransport: pipe nahi bana: ") + std::strerror(errno));
    }
    if (pipe(outPipe) != 0) {
        // doosra pipe fail (EMFILE/ENFILE) — pehle bane ends leak na hon
        const std::string reason = std::strerror(errno);
        ::close(inPipe[0]);
        ::close(inPipe[1]);
        throw AiError("StdioTransport: pipe nahi bana: " + reason);
    }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, inPipe[0], STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&actions, outPipe[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, inPipe[1]);
    posix_spawn_file_actions_addclose(&actions, outPipe[0]);
    // argv
    std::vector<std::string> args = config_.command;
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& item : args) argv.push_back(item.data());
    argv.push_back(nullptr);

    // envp: environ + config_.env ke extra/override
    std::vector<std::string> envStore;
    for (char** item = environ; item != nullptr && *item != nullptr; ++item) {
        const std::string entry(*item);
        const std::size_t eq = entry.find('=');
        const std::string key = eq == std::string::npos ? entry : entry.substr(0, eq);
        if (config_.env.isObject() && config_.env.contains(key)) continue;   // override neeche
        envStore.push_back(entry);
    }
    if (config_.env.isObject()) {
        for (const auto& item : config_.env.items()) {
            if (item.second.isString()) envStore.push_back(item.first + "=" + item.second.asString());
        }
    }
    std::vector<char*> envp;
    envp.reserve(envStore.size() + 1);
    for (std::string& item : envStore) envp.push_back(item.data());
    envp.push_back(nullptr);

    pid_t pid = 0;
    const int rc = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&actions);

    if (rc != 0) {
        ::close(inPipe[0]);
        ::close(inPipe[1]);
        ::close(outPipe[0]);
        ::close(outPipe[1]);
        throw AiError(std::string("StdioTransport: '") + config_.command[0] +
                      "' spawn nahi hua: " + std::strerror(rc));
    }

    ::close(inPipe[0]);                        // child ka stdin parent ke paas nahi
    ::close(outPipe[1]);

    child_ = static_cast<long long>(pid);
    inFd_ = outPipe[0];
    outFd_ = inPipe[1];
    readBuffer_.clear();
}

void StdioTransport::stop()
{
    if (outFd_ >= 0) {
        ::close(outFd_);
        outFd_ = -1;
    }
    if (inFd_ >= 0) {
        ::close(inFd_);
        inFd_ = -1;
    }
    if (child_ > 0) {
        const pid_t pid = static_cast<pid_t>(child_);
        int status = 0;
        if (waitpid(pid, &status, WNOHANG) == 0) {
            ::kill(pid, SIGTERM);
            if (waitpid(pid, &status, 0) < 0) {
                ::kill(pid, SIGKILL);
                waitpid(pid, &status, 0);
            }
        }
        child_ = -1;
    }
    readBuffer_.clear();
}

bool StdioTransport::writeLine(const std::string& line)
{
    if (outFd_ < 0) return false;
    std::string payload = line;
    if (payload.empty() || payload.back() != '\n') payload.push_back('\n');

    std::size_t written = 0;
    while (written < payload.size()) {
        const ssize_t n = ::write(outFd_, payload.data() + written, payload.size() - written);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        written += static_cast<std::size_t>(n);
    }
    return true;
}

bool StdioTransport::readLine(std::string& line, int timeoutSeconds)
{
    if (inFd_ < 0) return false;

    for (;;) {
        const std::size_t newline = readBuffer_.find('\n');
        if (newline != std::string::npos) {
            line = readBuffer_.substr(0, newline);
            readBuffer_.erase(0, newline + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return true;
        }

        struct pollfd pfd;
        pfd.fd = inFd_;
        pfd.events = POLLIN;
        pfd.revents = 0;
        const int ready = ::poll(&pfd, 1, timeoutSeconds <= 0 ? 30000 : timeoutSeconds * 1000);
        if (ready <= 0) return false;

        char buffer[4096];
        const ssize_t n = ::read(inFd_, buffer, sizeof(buffer));
        if (n <= 0) return false;
        readBuffer_.append(buffer, static_cast<std::size_t>(n));
    }
}

std::string StdioTransport::send(const std::string& message)
{
    if (!started()) start();

    const Json parsed = McpTransport::parseMessage(message);
    const bool isNotification = !parsed.contains("id") || parsed["id"].isNull();

    if (!writeLine(message)) {
        throw AiError("StdioTransport: child ke stdin par likh nahi paye");
    }
    if (isNotification) return "";             // jawab nahi aayega

    std::string line;
    if (!readLine(line, config_.timeoutSeconds)) {
        throw AiError("StdioTransport: jawab ka timeout / child band ho gaya");
    }
    return line;
}

#endif

// ============================================================
//  McpHttpTransport
// ============================================================

McpHttpTransport::McpHttpTransport(Config config) : config_(std::move(config)) {}

std::string McpHttpTransport::send(const std::string& message)
{
    if (config_.url.empty()) throw AiError("McpHttpTransport: url khali hai");

    Http::Client client("");
    client.timeout(config_.timeoutSeconds > 0 ? config_.timeoutSeconds : 30);
    client.connectTimeout(std::min(config_.timeoutSeconds > 0 ? config_.timeoutSeconds : 30, 10));
    client.verifyTls(config_.verifyTls);
    client.retry(0);
    client.keepAlive(false);
    if (!config_.bearerToken.empty()) {
        client.withHeader("Authorization", "Bearer " + config_.bearerToken);
    }

    const Http::ClientResponse response =
        client.request("POST", config_.url, message, "application/json");

    if (response.status() == 202 || response.status() == 204) return "";   // notification
    if (response.status() == 0) {
        throw AiError("McpHttpTransport: network error: " + response.error());
    }
    if (response.status() < 200 || response.status() >= 300) {
        throw AiError("McpHttpTransport: HTTP " + std::to_string(response.status()),
                      response.status(), response.status() >= 500 || response.status() == 429);
    }
    return response.body();
}

// ============================================================
//  MCP data types
// ============================================================

Json McpServerInfo::toJson() const
{
    Json out = Json::object();
    out["name"] = name;
    out["version"] = version;
    out["protocol_version"] = protocolVersion;
    out["capabilities"] = capabilities;
    return out;
}

ToolDef McpTool::toToolDef() const
{
    return ToolRegistry::toolDefFromSchema(name, description, inputSchema);
}

Json McpTool::toJson() const
{
    Json out = Json::object();
    out["name"] = name;
    out["description"] = description;
    out["input_schema"] = inputSchema;
    return out;
}

Json McpToolResult::toJson() const
{
    Json out = Json::object();
    out["text"] = text;
    out["is_error"] = isError;
    out["content"] = content;
    return out;
}

// ============================================================
//  McpClient
// ============================================================

McpClient::McpClient(std::shared_ptr<McpTransport> transport, McpConfig config)
    : transport_(std::move(transport)), config_(std::move(config))
{
    if (!transport_) {
        throw AiError("McpClient: transport null hai");
    }
}

McpClient::~McpClient() = default;

McpClient& McpClient::setProtocolVersion(const std::string& version)
{
    config_.protocolVersion = version;
    return *this;
}

McpClient& McpClient::setClientInfo(const McpClientInfo& info)
{
    config_.clientInfo = info;
    return *this;
}

McpClient& McpClient::setTimeoutSeconds(int seconds)
{
    config_.timeoutSeconds = seconds;
    return *this;
}

void McpClient::start()
{
    transport_->start();
    started_ = true;
}

void McpClient::stop()
{
    transport_->stop();
    started_ = false;
    connected_ = false;
}

void McpClient::disconnect()
{
    connected_ = false;
}

std::string McpClient::nextId()
{
    ++idCounter_;
    return std::to_string(idCounter_);
}

Json McpClient::requestRaw(const Json& requestJson)
{
    if (!started_) start();

    const std::string reply = transport_->send(requestJson.dump());
    if (reply.empty()) return Json();

    const Json parsed = McpTransport::parseMessage(reply);
    if (parsed.contains("error") && parsed["error"].isObject()) {
        lastError_ = JsonRpcError::fromJson(parsed["error"]);
        throw McpError("MCP error " + std::to_string(lastError_.code) + ": " + lastError_.message,
                       lastError_.code);
    }
    lastError_ = JsonRpcError();
    if (parsed.contains("result")) return parsed["result"];
    return parsed;
}

Json McpClient::sendRequest(const std::string& method, const Json& params, bool isNotification)
{
    // auto-initialize: pehli asli request se pehle handshake khud kar lo
    if (config_.autoInitialize && !connected_ && method != "initialize") {
        connect();
    }

    if (isNotification) {
        Json message = JsonRpc::notification(method, params);
        if (!started_) start();
        transport_->send(message.dump());
        return Json();
    }

    const std::string id = nextId();
    Json message = JsonRpc::request(id, method, params);
    return requestRaw(message);
}

Json McpClient::request(const std::string& method, const Json& params)
{
    return sendRequest(method, params, false);
}

void McpClient::notify(const std::string& method, const Json& params)
{
    sendRequest(method, params, true);
}

McpServerInfo McpClient::connect()
{
    Json params = Json::object();
    params["protocolVersion"] = config_.protocolVersion;

    Json clientInfo = Json::object();
    clientInfo["name"] = config_.clientInfo.name;
    clientInfo["version"] = config_.clientInfo.version;
    params["clientInfo"] = clientInfo;

    Json capabilities = Json::object();
    capabilities["roots"] = Json{{"listChanged", false}};
    params["capabilities"] = capabilities;

    const Json result = sendRequest("initialize", params, false);

    server_ = McpServerInfo();
    server_.raw = result;
    if (result.isObject()) {
        server_.protocolVersion = result.value("protocolVersion", Json("")).asString();
        server_.capabilities = result.value("capabilities", Json::object());
        const Json info = result.value("serverInfo", Json::object());
        if (info.isObject()) {
            server_.name = info.value("name", Json("")).asString();
            server_.version = info.value("version", Json("")).asString();
        }
    }

    connected_ = true;

    // handshake ka doosra hissa: notification (jawab nahi aata)
    notify("notifications/initialized", Json::object());
    return server_;
}

Json McpClient::ping()
{
    return request("ping", Json::object());
}

std::vector<McpTool> McpClient::listTools()
{
    std::vector<McpTool> out;
    const Json result = request("tools/list", Json::object());
    const Json tools = result.isObject() ? result.value("tools", Json::array()) : Json::array();
    if (!tools.isArray()) return out;

    for (const Json& item : tools.getArray()) {
        if (!item.isObject()) continue;
        McpTool tool;
        tool.name = item.value("name", Json("")).asString();
        tool.description = item.value("description", Json("")).asString();
        tool.inputSchema = item.value("inputSchema", Json::object());
        tool.raw = item;
        if (!tool.name.empty()) out.push_back(std::move(tool));
    }
    return out;
}

McpToolResult McpClient::callTool(const std::string& name, const Json& args)
{
    Json params = Json::object();
    params["name"] = name;
    params["arguments"] = args.isObject() ? args : Json::object();

    const Json result = request("tools/call", params);

    McpToolResult out;
    out.raw = result;
    if (!result.isObject()) return out;

    out.isError = result.value("isError", Json(false)).toBool();
    out.content = result.value("content", Json::array());

    if (out.content.isArray()) {
        for (const Json& block : out.content.getArray()) {
            if (!block.isObject()) continue;
            if (block.value("type", Json("text")).asString() == "text") {
                if (!out.text.empty()) out.text += "\n";
                out.text += block.value("text", Json("")).asString();
            }
        }
    }
    return out;
}

std::vector<McpResource> McpClient::listResources()
{
    std::vector<McpResource> out;
    const Json result = request("resources/list", Json::object());
    const Json list = result.isObject() ? result.value("resources", Json::array()) : Json::array();
    if (!list.isArray()) return out;

    for (const Json& item : list.getArray()) {
        if (!item.isObject()) continue;
        McpResource resource;
        resource.uri = item.value("uri", Json("")).asString();
        resource.name = item.value("name", Json("")).asString();
        resource.description = item.value("description", Json("")).asString();
        resource.mimeType = item.value("mimeType", Json("")).asString();
        resource.raw = item;
        out.push_back(std::move(resource));
    }
    return out;
}

std::vector<McpResourceContent> McpClient::readResource(const std::string& uri)
{
    std::vector<McpResourceContent> out;
    Json params = Json::object();
    params["uri"] = uri;

    const Json result = request("resources/read", params);
    const Json list = result.isObject() ? result.value("contents", Json::array()) : Json::array();
    if (!list.isArray()) return out;

    for (const Json& item : list.getArray()) {
        if (!item.isObject()) continue;
        McpResourceContent content;
        content.uri = item.value("uri", Json(uri)).asString();
        content.mimeType = item.value("mimeType", Json("")).asString();
        content.text = item.value("text", Json("")).asString();
        content.raw = item;
        out.push_back(std::move(content));
    }
    return out;
}

std::vector<McpPrompt> McpClient::listPrompts()
{
    std::vector<McpPrompt> out;
    const Json result = request("prompts/list", Json::object());
    const Json list = result.isObject() ? result.value("prompts", Json::array()) : Json::array();
    if (!list.isArray()) return out;

    for (const Json& item : list.getArray()) {
        if (!item.isObject()) continue;
        McpPrompt prompt;
        prompt.name = item.value("name", Json("")).asString();
        prompt.description = item.value("description", Json("")).asString();
        prompt.raw = item;

        const Json args = item.value("arguments", Json::array());
        if (args.isArray()) {
            for (const Json& arg : args.getArray()) {
                if (!arg.isObject()) continue;
                McpPromptArgument entry;
                entry.name = arg.value("name", Json("")).asString();
                entry.description = arg.value("description", Json("")).asString();
                entry.required = arg.value("required", Json(false)).toBool();
                prompt.arguments.push_back(std::move(entry));
            }
        }
        if (!prompt.name.empty()) out.push_back(std::move(prompt));
    }
    return out;
}

McpPromptResult McpClient::getPrompt(const std::string& name, const Json& args)
{
    Json params = Json::object();
    params["name"] = name;
    if (args.isObject()) params["arguments"] = args;

    const Json result = request("prompts/get", params);

    McpPromptResult out;
    out.raw = result;
    if (!result.isObject()) return out;

    out.description = result.value("description", Json("")).asString();
    const Json messages = result.value("messages", Json::array());
    if (messages.isArray()) {
        for (const Json& item : messages.getArray()) {
            if (!item.isObject()) continue;
            McpPromptMessage message;
            message.role = item.value("role", Json("user")).asString();
            message.raw = item;

            const Json content = item.value("content", Json(""));
            if (content.isString()) {
                message.text = content.asString();
            } else if (content.isObject()) {
                message.text = content.value("text", Json("")).asString();
            } else if (content.isArray()) {
                for (const Json& block : content.getArray()) {
                    if (!block.isObject()) continue;
                    if (!message.text.empty()) message.text += "\n";
                    message.text += block.value("text", Json("")).asString();
                }
            }
            out.messages.push_back(std::move(message));
        }
    }
    return out;
}

std::vector<ToolDef> McpClient::toolDefs()
{
    std::vector<ToolDef> out;
    for (const McpTool& tool : listTools()) out.push_back(tool.toToolDef());
    return out;
}

std::size_t McpClient::registerTools(ToolRegistry& registry)
{
    std::size_t count = 0;
    for (const McpTool& tool : listTools()) {
        const std::string name = tool.name;
        registry.add(tool.toToolDef(), [this, name](const Json& args) -> Json {
            const McpToolResult result = callTool(name, args);
            if (result.isError) {
                throw McpError("MCP tool '" + name + "' error: " + result.text, 0);
            }
            Json parsed;
            if (Json::tryParse(result.text, parsed)) return parsed;
            Json wrapped = Json::object();
            wrapped["text"] = result.text;
            return wrapped;
        });
        ++count;
    }
    return count;
}

} // namespace Ai
} // namespace nova
