#pragma once

// ============================================================
//  <nova/Ffmpeg/Job.hpp> — ffmpeg ko background me chalao
//
//      #include <nova/Ffmpeg.hpp>
//
//      using namespace nova::Ffmpeg;
//
//      Command cmd;
//      cmd.input("in.mp4").output("out.mp4").videoCodec("libx264").progress();
//
//      Job job = Job::start(cmd, [](const Progress& p) {
//          std::cout << p.percent << "% (" << p.seconds << "s)\n";
//      });
//
//      if (!job.wait(30000)) { job.cancel(); }   // 30s me khatam nahi -> band
//      std::cout << job.exitCode() << " " << job.error() << "\n";
//
//  Job ek background thread me Command::run() chalata hai.
//  cancel() flag lagata hai aur thread ko join karta hai.
//  Default runner (nova::Process::run) block karta hai, isliye cancel()
//  us process ke khatam hone tak wait karta hai — turant band karna ho to
//  apna Runner lagao (setRunner) jo Child::kill kar sake.
//
//  Job copy nahi hota (move-only) — ek hi thread ka maalik ek hi Job.
// ============================================================

#include <functional>
#include <memory>
#include <string>

#include <nova/Ffmpeg/Command.hpp>
#include <nova/Ffmpeg/Error.hpp>
#include <nova/Ffmpeg/Probe.hpp>

namespace nova {
namespace Ffmpeg {

class Job {
public:
    Job();                                        // khaali (valid() == false)
    ~Job();

    Job(Job&& other) noexcept;
    Job& operator=(Job&& other) noexcept;
    Job(const Job&) = delete;
    Job& operator=(const Job&) = delete;

    // Background me shuru karo. onProgress optional (har progress line par).
    static Job start(Command cmd, std::function<void(const Progress&)> onProgress = nullptr);

    bool valid() const;                           // koi job hai?
    bool running() const;                         // abhi chal raha hai?
    bool done() const;                            // khatam (success ya fail)?
    Progress progress() const;                    // aakhri progress (thread-safe copy)

    bool wait(int timeoutMs = -1);                // true = khatam ho gaya (-1 = kabhi tak)
    void cancel();                                // cancel + thread join

    int exitCode() const;                         // -1 = abhi pata nahi / fail
    const std::string& error() const;             // "" = koi error nahi
    const std::string& stderrText() const;        // ffmpeg ka stderr

private:
    struct State;
    std::unique_ptr<State> state_;
    void joinWorker();
};

} // namespace Ffmpeg
} // namespace nova
