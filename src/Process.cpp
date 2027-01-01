#include <nova/Process.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <direct.h>
#else
#if defined(__APPLE__)
#include <crt_externs.h>
#endif
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace nova {
namespace Process {

namespace {

#if !defined(_WIN32)
#if defined(__APPLE__)
inline char*** environPtr() { return _NSGetEnviron(); }
#else
inline char*** environPtr() { return &environ; }
#endif
#endif

const char* const kPathSeparator =
#if defined(_WIN32)
    ";";
#else
    ":";
#endif

std::vector<std::string> splitPath(const std::string& value)
{
    std::vector<std::string> parts;
    std::string current;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == kPathSeparator[0]) {
            if (!current.empty()) {
                parts.push_back(current);
            }
            current.clear();
            continue;
        }
        current.push_back(value[i]);
    }
    if (!current.empty()) {
        parts.push_back(current);
    }
    return parts;
}

bool hasPathSeparator(const std::string& name)
{
    if (name.find('/') != std::string::npos) {
        return true;
    }
#if defined(_WIN32)
    if (name.find('\\') != std::string::npos) {
        return true;
    }
    if (name.size() > 1 && name[1] == ':') {
        return true;
    }
#endif
    return false;
}

#if defined(_WIN32)

// Windows command line quoting (MSVC runtime ke rules ke hisaab se).
std::string quoteArgWin(const std::string& arg)
{
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) {
        return arg;
    }
    std::string out = "\"";
    for (std::size_t i = 0; i < arg.size(); ++i) {
        std::size_t backslashes = 0;
        while (i < arg.size() && arg[i] == '\\') {
            ++backslashes;
            ++i;
        }
        if (i == arg.size()) {
            out.append(backslashes * 2, '\\');
            break;
        }
        if (arg[i] == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
        } else {
            out.append(backslashes, '\\');
            out.push_back(arg[i]);
        }
    }
    out.push_back('"');
    return out;
}

bool fileExistsWin(const std::string& path)
{
    const DWORD attrs = GetFileAttributesA(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    return (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

#else

bool isExecutable(const std::string& path)
{
    return access(path.c_str(), X_OK) == 0;
}

#endif

// ------------------------------------------------------------
//  Output capture helpers
// ------------------------------------------------------------

#if defined(_WIN32)

void readPipeWin(HANDLE handle, std::string* out, std::size_t maxBytes)
{
    char buffer[4096];
    DWORD got = 0;
    for (;;) {
        const BOOL ok = ReadFile(handle, buffer, static_cast<DWORD>(sizeof buffer), &got, nullptr);
        if (!ok || got == 0) {
            break;
        }
        if (out != nullptr && out->size() < maxBytes) {
            const std::size_t room = maxBytes - out->size();
            const std::size_t take = std::min<std::size_t>(room, static_cast<std::size_t>(got));
            out->append(buffer, take);
        }
    }
    CloseHandle(handle);
}

std::string buildEnvBlockWin(const Options& options)
{
    std::map<std::string, std::string> merged;
    if (options.inheritEnv) {
        LPCH block = GetEnvironmentStringsA();
        if (block != nullptr) {
            const char* p = block;
            while (*p != '\0') {
                const std::string entry(p);
                const std::size_t eq = entry.find('=');
                if (eq != std::string::npos && eq > 0) {
                    merged[entry.substr(0, eq)] = entry.substr(eq + 1);
                }
                p += entry.size() + 1;
            }
            FreeEnvironmentStringsA(block);
        }
    }
    for (const auto& kv : options.env) {
        merged[kv.first] = kv.second;
    }
    std::string block;
    for (const auto& kv : merged) {
        block += kv.first + "=" + kv.second;
        block.push_back('\0');
    }
    block.push_back('\0');
    return block;
}

#else

void readPipePosix(int fd, std::string* out, std::size_t maxBytes)
{
    char buffer[4096];
    for (;;) {
        const ssize_t n = ::read(fd, buffer, sizeof buffer);
        if (n > 0) {
            if (out != nullptr && out->size() < maxBytes) {
                const std::size_t room = maxBytes - out->size();
                const std::size_t take = std::min<std::size_t>(room, static_cast<std::size_t>(n));
                out->append(buffer, take);
            }
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    ::close(fd);
}

// Parent me hi PATH resolve kar lete hain taaki child me execve chal sake.
std::string resolveProgramPosix(const std::string& program, const std::string& pathEnv)
{
    if (program.empty()) {
        return "";
    }
    if (hasPathSeparator(program)) {
        return isExecutable(program) ? program : std::string();
    }
    const std::vector<std::string> dirs = splitPath(pathEnv);
    for (const auto& dir : dirs) {
        std::string candidate = dir;
        if (!candidate.empty() && candidate[candidate.size() - 1] != '/') {
            candidate += "/";
        }
        candidate += program;
        if (isExecutable(candidate)) {
            return candidate;
        }
    }
    return "";
}

#endif

std::string envText(const std::string& name, const std::string& fallback)
{
    if (name.empty()) {
        return fallback;
    }
    const char* value = std::getenv(name.c_str());
    if (value == nullptr) {
        return fallback;
    }
    return std::string(value);
}

} // namespace

// ------------------------------------------------------------
//  Quoting
// ------------------------------------------------------------

std::string shellQuote(const std::string& arg)
{
    if (arg.empty()) {
        return "''";
    }
    bool safe = true;
    for (std::size_t i = 0; i < arg.size(); ++i) {
        const char c = arg[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '_' || c == '@' || c == '%' || c == '+' || c == '=' || c == ':' ||
                        c == ',' || c == '.' || c == '/' || c == '-';
        if (!ok) {
            safe = false;
            break;
        }
    }
    if (safe) {
        return arg;
    }
    std::string out = "'";
    for (std::size_t i = 0; i < arg.size(); ++i) {
        if (arg[i] == '\'') {
            out += "'\\''";
        } else {
            out.push_back(arg[i]);
        }
    }
    out += "'";
    return out;
}

std::string quote(const std::string& arg)
{
#if defined(_WIN32)
    return quoteArgWin(arg);
#else
    return shellQuote(arg);
#endif
}

std::string joinCommand(const std::string& command, const std::vector<std::string>& args)
{
    std::string line = quote(command);
    for (const auto& arg : args) {
        line += " ";
        line += quote(arg);
    }
    return line;
}

namespace {

// Shell ke liye: command ko quote NAHI karte (wo poori line hai),
// sirf extra args quote hote hain.
std::string shellLine(const std::string& command, const std::vector<std::string>& args)
{
    std::string line = command;
    for (const auto& arg : args) {
        line += " ";
        line += quote(arg);
    }
    return line;
}

} // namespace

// ------------------------------------------------------------
//  which / env / cwd
// ------------------------------------------------------------

std::string which(const std::string& name)
{
    if (name.empty()) {
        return "";
    }
#if defined(_WIN32)
    const std::string pathEnv = envText("PATH", "");
    const std::vector<std::string> dirs = splitPath(pathEnv);
    const std::vector<std::string> extensions = {".exe", ".bat", ".cmd", ".com"};

    auto tryPath = [&](const std::string& base) -> std::string {
        if (fileExistsWin(base)) {
            return base;
        }
        for (const auto& ext : extensions) {
            const std::string candidate = base + ext;
            if (fileExistsWin(candidate)) {
                return candidate;
            }
        }
        return "";
    };

    if (hasPathSeparator(name)) {
        return tryPath(name);
    }
    for (const auto& dir : dirs) {
        std::string base = dir;
        if (!base.empty() && base[base.size() - 1] != '\\' && base[base.size() - 1] != '/') {
            base += "\\";
        }
        base += name;
        const std::string found = tryPath(base);
        if (!found.empty()) {
            return found;
        }
    }
    return "";
#else
    if (hasPathSeparator(name)) {
        return isExecutable(name) ? name : std::string();
    }
    const std::string pathEnv = envText("PATH", "");
    const std::vector<std::string> dirs = splitPath(pathEnv);
    for (const auto& dir : dirs) {
        std::string candidate = dir;
        if (!candidate.empty() && candidate[candidate.size() - 1] != '/') {
            candidate += "/";
        }
        candidate += name;
        if (isExecutable(candidate)) {
            return candidate;
        }
    }
    return "";
#endif
}

bool exists(const std::string& name)
{
    return !which(name).empty();
}

std::string env(const std::string& name, const std::string& fallback)
{
    return envText(name, fallback);
}

bool setEnv(const std::string& name, const std::string& value)
{
    if (name.empty()) {
        return false;
    }
#if defined(_WIN32)
    return _putenv_s(name.c_str(), value.c_str()) == 0;
#else
    return setenv(name.c_str(), value.c_str(), 1) == 0;
#endif
}

bool unsetEnv(const std::string& name)
{
    if (name.empty()) {
        return false;
    }
#if defined(_WIN32)
    return _putenv_s(name.c_str(), "") == 0;
#else
    return unsetenv(name.c_str()) == 0;
#endif
}

std::string cwd()
{
#if defined(_WIN32)
    char buffer[MAX_PATH + 1];
    std::memset(buffer, 0, sizeof buffer);
    if (GetCurrentDirectoryA(MAX_PATH, buffer) > 0) {
        return std::string(buffer);
    }
    return "";
#else
    char buffer[4096];
    std::memset(buffer, 0, sizeof buffer);
    if (getcwd(buffer, sizeof buffer - 1) != nullptr) {
        return std::string(buffer);
    }
    return "";
#endif
}

bool chdir(const std::string& path)
{
    if (path.empty()) {
        return false;
    }
#if defined(_WIN32)
    return SetCurrentDirectoryA(path.c_str()) != 0;
#else
    return ::chdir(path.c_str()) == 0;
#endif
}

long currentPid()
{
#if defined(_WIN32)
    return static_cast<long>(GetCurrentProcessId());
#else
    return static_cast<long>(getpid());
#endif
}

// ------------------------------------------------------------
//  run()
// ------------------------------------------------------------

#if defined(_WIN32)

Result run(const std::string& command, const std::vector<std::string>& args, const Options& options)
{
    Result result;
    if (command.empty()) {
        return result;
    }

    const std::string commandLine =
        options.shell ? ("cmd /C " + shellLine(command, args)) : joinCommand(command, args);

    SECURITY_ATTRIBUTES sa;
    std::memset(&sa, 0, sizeof sa);
    sa.nLength = static_cast<DWORD>(sizeof sa);
    sa.bInheritHandle = TRUE;

    HANDLE outRead = nullptr;
    HANDLE outWrite = nullptr;
    HANDLE errRead = nullptr;
    HANDLE errWrite = nullptr;

    const bool wantOut = options.captureStdout;
    const bool wantErr = options.captureStderr && !options.mergeStderr;

    if (wantOut && !CreatePipe(&outRead, &outWrite, &sa, 0)) {
        return result;
    }
    if (wantOut) {
        SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    }
    if (wantErr && !CreatePipe(&errRead, &errWrite, &sa, 0)) {
        if (wantOut) {
            CloseHandle(outRead);
            CloseHandle(outWrite);
        }
        return result;
    }
    if (wantErr) {
        SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);
    }

    STARTUPINFOA startup;
    std::memset(&startup, 0, sizeof startup);
    startup.cb = static_cast<DWORD>(sizeof startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = wantOut ? outWrite : GetStdHandle(STD_OUTPUT_HANDLE);
    if (wantErr) {
        startup.hStdError = errWrite;
    } else if (options.mergeStderr) {
        startup.hStdError = startup.hStdOutput;
    } else {
        startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    }

    std::string envBlock;
    // CreateProcessA ka lpEnvironment LPVOID leta hai (MSVC const char* nahi maanta,
    // error C2664) — isliye void* rakh kar &envBlock[0] dete hain.
    void* envPtr = nullptr;
    if (!options.env.empty() || !options.inheritEnv) {
        envBlock = buildEnvBlockWin(options);
        envPtr = &envBlock[0];
    }

    std::vector<char> mutableLine(commandLine.begin(), commandLine.end());
    mutableLine.push_back('\0');

    PROCESS_INFORMATION processInfo;
    std::memset(&processInfo, 0, sizeof processInfo);

    const char* workDir = options.workingDir.empty() ? nullptr : options.workingDir.c_str();
    const BOOL created = CreateProcessA(nullptr, mutableLine.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW, envPtr, workDir, &startup, &processInfo);

    if (wantOut) {
        CloseHandle(outWrite);
    }
    if (wantErr) {
        CloseHandle(errWrite);
    }
    if (!created) {
        if (wantOut) {
            CloseHandle(outRead);
        }
        if (wantErr) {
            CloseHandle(errRead);
        }
        return result;
    }

    std::string outText;
    std::string errText;
    std::thread outThread;
    std::thread errThread;
    if (wantOut) {
        outThread = std::thread([handle = outRead, &outText, &options]() {
            readPipeWin(handle, &outText, options.maxOutputBytes);
        });
    }
    if (wantErr) {
        errThread = std::thread([handle = errRead, &errText, &options]() {
            readPipeWin(handle, &errText, options.maxOutputBytes);
        });
    }

    const DWORD waitMs = options.timeoutSeconds > 0.0
                             ? static_cast<DWORD>(options.timeoutSeconds * 1000.0)
                             : INFINITE;
    const DWORD waited = WaitForSingleObject(processInfo.hProcess, waitMs);
    if (waited == WAIT_TIMEOUT) {
        result.timedOut = true;
        TerminateProcess(processInfo.hProcess, 1);
        WaitForSingleObject(processInfo.hProcess, 5000);
    }

    DWORD code = 0;
    if (GetExitCodeProcess(processInfo.hProcess, &code)) {
        result.exitCode = static_cast<int>(code);
    }

    if (outThread.joinable()) {
        outThread.join();
    }
    if (errThread.joinable()) {
        errThread.join();
    }
    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);

    if (options.captureStdout) {
        result.stdoutText = outText;
    }
    if (options.captureStderr && !options.mergeStderr) {
        result.stderrText = errText;
    }
    if (options.mergeStderr && options.captureStdout) {
        result.stderrText.clear();
    }
    return result;
}

#else

Result run(const std::string& command, const std::vector<std::string>& args, const Options& options)
{
    Result result;
    if (command.empty()) {
        return result;
    }

    // ---- argv taiyaar karo ----
    std::vector<std::string> argv;
    if (options.shell) {
        argv.push_back("sh");
        argv.push_back("-c");
        argv.push_back(shellLine(command, args));
    } else {
        argv.push_back(command);
        for (const auto& arg : args) {
            argv.push_back(arg);
        }
    }

    // ---- env taiyaar karo (child me setenv nahi karte — envp seedha execve ko) ----
    std::vector<std::string> envEntries;
    bool customEnv = !options.env.empty() || !options.inheritEnv;
    std::string pathForSearch = envText("PATH", "");
    if (customEnv) {
        if (options.inheritEnv) {
            char** source = *environPtr();
            for (char** p = source; p != nullptr && *p != nullptr; ++p) {
                const std::string entry(*p);
                const std::size_t eq = entry.find('=');
                if (eq != std::string::npos && options.env.find(entry.substr(0, eq)) != options.env.end()) {
                    continue;      // override neeche aayega
                }
                envEntries.push_back(entry);
            }
        }
        for (const auto& kv : options.env) {
            envEntries.push_back(kv.first + "=" + kv.second);
            if (kv.first == "PATH") {
                pathForSearch = kv.second;
            }
        }
    }

    // shell: PATH me "sh" dhoondho, na mile to /bin/sh (dono platform-safe)
    const std::string program = options.shell ? std::string("sh") : command;
    std::string resolved = resolveProgramPosix(program, pathForSearch);
    if (resolved.empty() && options.shell) {
        resolved = resolveProgramPosix("/bin/sh", pathForSearch);
    }

    // ---- pipes ----
    const bool wantOut = options.captureStdout;
    const bool wantErr = options.captureStderr && !options.mergeStderr;

    int outPipe[2] = {-1, -1};
    int errPipe[2] = {-1, -1};
    if (wantOut && pipe(outPipe) != 0) {
        return result;
    }
    if (wantErr && pipe(errPipe) != 0) {
        if (wantOut) {
            ::close(outPipe[0]);
            ::close(outPipe[1]);
        }
        return result;
    }

    std::vector<char*> argvPtrs;
    argvPtrs.reserve(argv.size() + 1);
    for (auto& item : argv) {
        argvPtrs.push_back(&item[0]);
    }
    argvPtrs.push_back(nullptr);

    std::vector<char*> envPtrs;
    if (customEnv) {
        envPtrs.reserve(envEntries.size() + 1);
        for (auto& item : envEntries) {
            envPtrs.push_back(&item[0]);
        }
        envPtrs.push_back(nullptr);
    }

    const pid_t pid = fork();
    if (pid < 0) {
        if (wantOut) {
            ::close(outPipe[0]);
            ::close(outPipe[1]);
        }
        if (wantErr) {
            ::close(errPipe[0]);
            ::close(errPipe[1]);
        }
        return result;
    }

    if (pid == 0) {
        // ---- child ----
        if (!options.workingDir.empty() && ::chdir(options.workingDir.c_str()) != 0) {
            _exit(127);
        }
        if (wantOut) {
            dup2(outPipe[1], STDOUT_FILENO);
            ::close(outPipe[0]);
            ::close(outPipe[1]);
        }
        if (wantErr) {
            dup2(errPipe[1], STDERR_FILENO);
            ::close(errPipe[0]);
            ::close(errPipe[1]);
        } else if (options.mergeStderr) {
            dup2(STDOUT_FILENO, STDERR_FILENO);
        }

        if (customEnv) {
            if (!resolved.empty()) {
                execve(resolved.c_str(), argvPtrs.data(), envPtrs.data());
            } else {
                execve(argv[0].c_str(), argvPtrs.data(), envPtrs.data());
            }
        } else if (!resolved.empty()) {
            execv(resolved.c_str(), argvPtrs.data());
        } else {
            execvp(argv[0].c_str(), argvPtrs.data());
        }
        _exit(127);
    }

    // ---- parent ----
    if (wantOut) {
        ::close(outPipe[1]);
    }
    if (wantErr) {
        ::close(errPipe[1]);
    }

    std::string outText;
    std::string errText;
    std::thread outThread;
    std::thread errThread;
    if (wantOut) {
        outThread = std::thread([fd = outPipe[0], &outText, &options]() {
            readPipePosix(fd, &outText, options.maxOutputBytes);
        });
    }
    if (wantErr) {
        errThread = std::thread([fd = errPipe[0], &errText, &options]() {
            readPipePosix(fd, &errText, options.maxOutputBytes);
        });
    }

    int status = 0;
    bool reaped = false;
    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() +
        std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(options.timeoutSeconds > 0.0 ? options.timeoutSeconds : 0.0));

    for (;;) {
        const pid_t waited = waitpid(pid, &status, WNOHANG);
        if (waited == pid) {
            reaped = true;
            break;
        }
        if (waited < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (options.timeoutSeconds > 0.0 && std::chrono::steady_clock::now() >= deadline) {
            result.timedOut = true;
            ::kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
                // retry
            }
            reaped = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    if (outThread.joinable()) {
        outThread.join();
    }
    if (errThread.joinable()) {
        errThread.join();
    }

    if (reaped) {
        if (WIFEXITED(status)) {
            result.exitCode = WEXITSTATUS(status);
        } else if (WIFSIGNALED(status)) {
            result.exitCode = 128 + WTERMSIG(status);
        }
    }
    if (options.captureStdout) {
        result.stdoutText = outText;
    }
    if (options.captureStderr && !options.mergeStderr) {
        result.stderrText = errText;
    }
    return result;
}

#endif

Result runShell(const std::string& commandLine, const Options& options)
{
    Options local = options;
    local.shell = true;
    return run(commandLine, {}, local);
}

// ------------------------------------------------------------
//  Child
// ------------------------------------------------------------

struct Child::Impl {
    long pid = 0;
    bool waited = false;
    int code = -1;
#if defined(_WIN32)
    HANDLE process = nullptr;
#endif
};

Child::Child() = default;

Child::Child(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

void Child::release()
{
    if (!impl_) {
        return;
    }
#if defined(_WIN32)
    if (impl_->process != nullptr) {
        if (!impl_->waited) {
            if (WaitForSingleObject(impl_->process, 0) == WAIT_OBJECT_0) {
                DWORD code = 0;
                if (GetExitCodeProcess(impl_->process, &code)) {
                    impl_->code = static_cast<int>(code);
                }
                impl_->waited = true;
            }
        }
        CloseHandle(impl_->process);
        impl_->process = nullptr;
    }
#else
    if (impl_->pid > 0 && !impl_->waited) {
        int status = 0;
        const pid_t r = waitpid(static_cast<pid_t>(impl_->pid), &status, WNOHANG);
        if (r == static_cast<pid_t>(impl_->pid)) {
            impl_->waited = true;
            impl_->code = WIFEXITED(status) ? WEXITSTATUS(status) : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1);
        }
    }
#endif
    impl_.reset();
}

Child::~Child()
{
    release();
}

Child::Child(Child&& other) noexcept : impl_(std::move(other.impl_)) {}

Child& Child::operator=(Child&& other) noexcept
{
    if (this != &other) {
        release();
        impl_ = std::move(other.impl_);
    }
    return *this;
}

bool Child::valid() const
{
    return impl_ != nullptr && impl_->pid > 0;
}

long Child::pid() const
{
    return impl_ ? impl_->pid : 0;
}

bool Child::running()
{
    if (!impl_ || impl_->pid <= 0 || impl_->waited) {
        return false;
    }
#if defined(_WIN32)
    if (impl_->process == nullptr) {
        return false;
    }
    if (WaitForSingleObject(impl_->process, 0) == WAIT_TIMEOUT) {
        return true;
    }
    DWORD code = 0;
    if (GetExitCodeProcess(impl_->process, &code)) {
        impl_->code = static_cast<int>(code);
    }
    impl_->waited = true;
    return false;
#else
    int status = 0;
    const pid_t r = waitpid(static_cast<pid_t>(impl_->pid), &status, WNOHANG);
    if (r == 0) {
        return true;
    }
    if (r == static_cast<pid_t>(impl_->pid)) {
        impl_->waited = true;
        impl_->code = WIFEXITED(status) ? WEXITSTATUS(status) : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1);
    }
    return false;
#endif
}

int Child::wait()
{
    if (!impl_ || impl_->pid <= 0) {
        return -1;
    }
    if (impl_->waited) {
        return impl_->code;
    }
#if defined(_WIN32)
    if (impl_->process != nullptr) {
        WaitForSingleObject(impl_->process, INFINITE);
        DWORD code = 0;
        if (GetExitCodeProcess(impl_->process, &code)) {
            impl_->code = static_cast<int>(code);
        }
    }
    impl_->waited = true;
    return impl_->code;
#else
    int status = 0;
    for (;;) {
        const pid_t r = waitpid(static_cast<pid_t>(impl_->pid), &status, 0);
        if (r < 0 && errno == EINTR) {
            continue;
        }
        if (r < 0) {
            impl_->waited = true;
            return -1;
        }
        break;
    }
    impl_->waited = true;
    if (WIFEXITED(status)) {
        impl_->code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        impl_->code = 128 + WTERMSIG(status);
    }
    return impl_->code;
#endif
}

int Child::exitCode() const
{
    if (!impl_ || !impl_->waited) {
        return -1;
    }
    return impl_->code;
}

bool Child::kill(int signal)
{
    if (!impl_ || impl_->pid <= 0) {
        return false;
    }
#if defined(_WIN32)
    (void)signal;
    if (impl_->process == nullptr) {
        return false;
    }
    return TerminateProcess(impl_->process, 1) != 0;
#else
    return ::kill(static_cast<pid_t>(impl_->pid), signal == 0 ? SIGTERM : signal) == 0;
#endif
}

bool Child::killHard()
{
#if defined(_WIN32)
    return kill(0);
#else
    return kill(SIGKILL);
#endif
}

void Child::close()
{
    impl_.reset();
}

// ------------------------------------------------------------
//  spawn()
// ------------------------------------------------------------

#if defined(_WIN32)

Child spawn(const std::string& command, const std::vector<std::string>& args, const Options& options)
{
    if (command.empty()) {
        return Child();
    }
    const std::string commandLine =
        options.shell ? ("cmd /C " + shellLine(command, args)) : joinCommand(command, args);

    STARTUPINFOA startup;
    std::memset(&startup, 0, sizeof startup);
    startup.cb = static_cast<DWORD>(sizeof startup);

    std::string envBlock;
    // CreateProcessA ka lpEnvironment LPVOID leta hai (MSVC const char* nahi maanta,
    // error C2664) — isliye void* rakh kar &envBlock[0] dete hain.
    void* envPtr = nullptr;
    if (!options.env.empty() || !options.inheritEnv) {
        envBlock = buildEnvBlockWin(options);
        envPtr = &envBlock[0];
    }

    std::vector<char> mutableLine(commandLine.begin(), commandLine.end());
    mutableLine.push_back('\0');

    PROCESS_INFORMATION processInfo;
    std::memset(&processInfo, 0, sizeof processInfo);
    const char* workDir = options.workingDir.empty() ? nullptr : options.workingDir.c_str();

    if (!CreateProcessA(nullptr, mutableLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, envPtr,
                        workDir, &startup, &processInfo)) {
        return Child();
    }
    CloseHandle(processInfo.hThread);

    std::unique_ptr<Child::Impl> impl(new Child::Impl());
    impl->pid = static_cast<long>(processInfo.dwProcessId);
    impl->process = processInfo.hProcess;
    return Child(std::move(impl));
}

#else

Child spawn(const std::string& command, const std::vector<std::string>& args, const Options& options)
{
    if (command.empty()) {
        return Child();
    }

    std::vector<std::string> argv;
    if (options.shell) {
        argv.push_back("sh");
        argv.push_back("-c");
        argv.push_back(shellLine(command, args));
    } else {
        argv.push_back(command);
        for (const auto& arg : args) {
            argv.push_back(arg);
        }
    }

    std::vector<std::string> envEntries;
    const bool customEnv = !options.env.empty() || !options.inheritEnv;
    std::string pathForSearch = envText("PATH", "");
    if (customEnv) {
        if (options.inheritEnv) {
            char** source = *environPtr();
            for (char** p = source; p != nullptr && *p != nullptr; ++p) {
                const std::string entry(*p);
                const std::size_t eq = entry.find('=');
                if (eq != std::string::npos && options.env.find(entry.substr(0, eq)) != options.env.end()) {
                    continue;
                }
                envEntries.push_back(entry);
            }
        }
        for (const auto& kv : options.env) {
            envEntries.push_back(kv.first + "=" + kv.second);
            if (kv.first == "PATH") {
                pathForSearch = kv.second;
            }
        }
    }

    // shell: PATH me "sh" dhoondho, na mile to /bin/sh (dono platform-safe)
    const std::string program = options.shell ? std::string("sh") : command;
    std::string resolved = resolveProgramPosix(program, pathForSearch);
    if (resolved.empty() && options.shell) {
        resolved = resolveProgramPosix("/bin/sh", pathForSearch);
    }

    std::vector<char*> argvPtrs;
    argvPtrs.reserve(argv.size() + 1);
    for (auto& item : argv) {
        argvPtrs.push_back(&item[0]);
    }
    argvPtrs.push_back(nullptr);

    std::vector<char*> envPtrs;
    if (customEnv) {
        envPtrs.reserve(envEntries.size() + 1);
        for (auto& item : envEntries) {
            envPtrs.push_back(&item[0]);
        }
        envPtrs.push_back(nullptr);
    }

    const pid_t pid = fork();
    if (pid < 0) {
        return Child();
    }
    if (pid == 0) {
        // background: stdin /dev/null, stdout/stderr inherit
        const int nullFd = ::open("/dev/null", O_RDONLY);
        if (nullFd >= 0) {
            dup2(nullFd, STDIN_FILENO);
            if (nullFd > 2) {
                ::close(nullFd);
            }
        }
        if (!options.workingDir.empty() && ::chdir(options.workingDir.c_str()) != 0) {
            _exit(127);
        }
        if (customEnv) {
            if (!resolved.empty()) {
                execve(resolved.c_str(), argvPtrs.data(), envPtrs.data());
            } else {
                execve(argv[0].c_str(), argvPtrs.data(), envPtrs.data());
            }
        } else if (!resolved.empty()) {
            execv(resolved.c_str(), argvPtrs.data());
        } else {
            execvp(argv[0].c_str(), argvPtrs.data());
        }
        _exit(127);
    }

    std::unique_ptr<Child::Impl> impl(new Child::Impl());
    impl->pid = static_cast<long>(pid);
    return Child(std::move(impl));
}

#endif

Child spawnShell(const std::string& commandLine, const Options& options)
{
    Options local = options;
    local.shell = true;
    return spawn(commandLine, {}, local);
}

} // namespace Process
} // namespace nova
