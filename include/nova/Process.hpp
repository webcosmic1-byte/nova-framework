#pragma once

// ============================================================
//  <nova/Process.hpp> — bachche process chalana (run / spawn / which)
//
//      #include <nova/Process.hpp>
//
//      auto r = nova::Process::run("echo", {"hello"});
//      if (r.ok()) std::cout << r.stdoutText;
//
//      auto c = nova::Process::spawn("sleep", {"1"});
//      c.kill();
//      c.wait();
//
//      std::string git = nova::Process::which("git");
//
//  run() shell use nahi karta jab tak Options::shell true na ho — matlab
//  arguments seedhe execvp/CreateProcess ko jaate hain (koi injection nahi).
//
//  POSIX  : fork + execvp + pipe + waitpid.
//  Windows: CreateProcessA + pipes + WaitForSingleObject + TerminateProcess.
// ============================================================

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nova {
namespace Process {

struct Options {
    bool captureStdout = true;      // false = child ka stdout seedha hamare stdout par
    bool captureStderr = true;      // false = child ka stderr seedha hamare stderr par
    bool mergeStderr = false;       // stderr ko stdout me mila do
    bool shell = false;             // sh -c / cmd /C se chalao (arguments ek line ban jaate hain)
    std::string workingDir;         // khaali = current directory
    std::map<std::string, std::string> env;   // extra env vars (inheritEnv ke saath add)
    bool inheritEnv = true;         // false = sirf opt.env wale vars
    std::size_t maxOutputBytes = 1024 * 1024; // isse zyada capture nahi (truncate)
    double timeoutSeconds = 0.0;    // 0 = koi timeout nahi
};

struct Result {
    int exitCode = -1;              // process ka exit code (-1 = chala hi nahi)
    bool timedOut = false;
    std::string stdoutText;
    std::string stderrText;

    bool ok() const { return exitCode == 0 && !timedOut; }
    std::string output() const { return stdoutText + stderrText; }   // dono mila ke
};

// Ek command chalao aur khatam hone tak wait karo.
Result run(const std::string& command, const std::vector<std::string>& args = {},
           const Options& options = Options());

// Poori command line shell ko de do ("echo hi && ls").
Result runShell(const std::string& commandLine, const Options& options = Options());

// ------------------------------------------------------------
//  Child — background process ka handle
// ------------------------------------------------------------

class Child {
public:
    Child();
    ~Child();
    Child(Child&& other) noexcept;
    Child& operator=(Child&& other) noexcept;
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;

    bool valid() const;             // process start hua tha?
    long pid() const;               // POSIX pid / Windows process id (0 = nahi)
    bool running();                 // abhi zinda hai?
    int wait();                     // khatam hone tak wait, exit code (-1 = error)
    int exitCode() const;           // wait ke baad, warna -1
    bool kill(int signal = 0);      // 0 = SIGTERM (POSIX) / TerminateProcess (Windows)
    bool killHard();                // SIGKILL / TerminateProcess
    void close();                   // handles band (process ko chhod do)

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    void release();                 // handles band / zombie reap (dtor + move-assign)
    friend Child spawn(const std::string&, const std::vector<std::string>&, const Options&);
    friend Child spawnShell(const std::string&, const Options&);
    explicit Child(std::unique_ptr<Impl> impl);
};

// Background me chalao (stdio inherit, stdin /dev/null/NUL).
Child spawn(const std::string& command, const std::vector<std::string>& args = {},
            const Options& options = Options());
Child spawnShell(const std::string& commandLine, const Options& options = Options());

// ------------------------------------------------------------
//  PATH / env / cwd
// ------------------------------------------------------------

// PATH me executable dhoondho; poora path ya "" (nahi mila).
std::string which(const std::string& name);
bool exists(const std::string& name);          // which(name) khaali nahi?

std::string env(const std::string& name, const std::string& fallback = "");
bool setEnv(const std::string& name, const std::string& value);
bool unsetEnv(const std::string& name);

std::string cwd();                              // current working directory
bool chdir(const std::string& path);
long currentPid();

// ------------------------------------------------------------
//  Quoting
// ------------------------------------------------------------

// Ek argument ko is platform ke hisaab se quote karo.
std::string quote(const std::string& arg);

// POSIX shell ke liye single-quote escaping (Windows par bhi safe form deta hai).
std::string shellQuote(const std::string& arg);

// command + args ki ek readable command line (log/print ke liye).
std::string joinCommand(const std::string& command, const std::vector<std::string>& args = {});

} // namespace Process
} // namespace nova
