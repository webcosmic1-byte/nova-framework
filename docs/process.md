# Process — run / spawn / which / env

Header: `#include <nova/Process.hpp>`

Namespace: `nova::Process`.

```cpp
#include <nova/Process.hpp>

auto r = nova::Process::run("echo", {"hello", "nova"});
if (r.ok()) std::cout << r.stdoutText;

auto child = nova::Process::spawn("sleep", {"5"});
child.kill();
child.wait();

std::string git = nova::Process::which("git");
```

`run()` **shell use nahi karta** jab tak `Options::shell` true na ho — args
seedhe `execvp` / `CreateProcess` ko jaate hain (koi shell injection nahi).

## Options

| Field | Default | Matlab |
|---|---|---|
| `captureStdout` | `true` | false = child ka stdout seedha hamare stdout par |
| `captureStderr` | `true` | false = stderr inherit |
| `mergeStderr` | `false` | stderr ko stdout me mila do |
| `shell` | `false` | `sh -c` / `cmd /C` se chalao |
| `workingDir` | `""` | khaali = current directory |
| `env` | `{}` | extra env vars |
| `inheritEnv` | `true` | false = sirf `env` wale vars |
| `maxOutputBytes` | 1 MiB | isse zyada capture nahi (truncate) |
| `timeoutSeconds` | `0` | 0 = koi timeout nahi |

## Result

| Field / method | Matlab |
|---|---|
| `exitCode` | exit code; `-1` = process chala hi nahi |
| `timedOut` | timeout ho gaya (process kill kiya) |
| `stdoutText` / `stderrText` | captured output |
| `ok()` | `exitCode == 0 && !timedOut` |
| `output()` | stdout + stderr |

## Functions

| Function | Kya karta hai |
|---|---|
| `run(cmd, args = {}, opts = {})` | chalao + wait, output capture |
| `runShell(commandLine, opts = {})` | poori line shell ko do (`Options::shell = true`) |
| `spawn(cmd, args = {}, opts = {})` | background me chalao (stdin `/dev/null`, stdio inherit) |
| `spawnShell(commandLine, opts = {})` | wahi, shell ke through |
| `which(name)` | PATH me executable dhoondho (poora path ya `""`) |
| `exists(name)` | `which(name)` khaali nahi? |
| `env(name, fallback = "")` / `setEnv` / `unsetEnv` | env helpers |
| `cwd()` / `chdir(path)` | working directory |
| `currentPid()` | apna pid |
| `quote(arg)` | is platform ke hisaab se quote |
| `shellQuote(arg)` | POSIX single-quote escaping (`a b` -> `'a b'`) |
| `joinCommand(cmd, args)` | readable command line (log ke liye) |

## Child

| Method | Kya karta hai |
|---|---|
| `valid()` / `pid()` | process start hua tha? / pid (Windows par process id) |
| `running()` | abhi zinda hai? (non-blocking) |
| `wait()` | khatam hone tak wait, exit code (`-1` = error) |
| `exitCode()` | wait ke baad, warna `-1` |
| `kill(signal = 0)` | `0` = SIGTERM (POSIX) / `TerminateProcess` (Windows) |
| `killHard()` | SIGKILL / `TerminateProcess` |
| `close()` | handles band (process ko chhod do) |

`Child` move-only hai. Destructor zombie reap karne ki koshish karta hai
(`waitpid(..., WNOHANG)`), par process ko kill nahi karta.

## Platform

| | POSIX | Windows |
|---|---|---|
| chalana | `fork` + `execv`/`execvp`/`execve` | `CreateProcessA` |
| output | `pipe` + reader threads | `CreatePipe` + `ReadFile` threads |
| wait | `waitpid` (2ms poll, timeout par `SIGKILL`) | `WaitForSingleObject` + `TerminateProcess` |
| exit code | `WEXITSTATUS`, signal par `128 + sig` | `GetExitCodeProcess` |
| env | `execve` ka `envp` (child me `setenv` nahi) | env block (`K=V\0...\0\0`) |

```cpp
nova::Process::Options opt;
opt.workingDir = "/tmp";
opt.timeoutSeconds = 2.0;
opt.env["NOVA_MODE"] = "test";
auto r = nova::Process::run("sh", {"-c", "echo $NOVA_MODE"}, opt);
```
