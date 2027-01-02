#pragma once

// ============================================================
//  <nova/Ffmpeg/Error.hpp> — nova::Ffmpeg ka error + Runner seam
//
//      #include <nova/Ffmpeg.hpp>
//
//      auto r = nova::Ffmpeg::Command()
//                   .input("in.mp4").output("out.mp4")
//                   .videoCodec("libx264").crf(23)
//                   .run();                       // fail par FfmpegError
//
//  Is module me sab kuch `nova::Process` ke upar bana hai:
//  argv seedhe Process::run ko jaata hai (koi shell, koi injection nahi).
//
//  Runner seam:
//      using Runner = std::function<ProcessResult(const std::vector<std::string>&)>;
//      nova::Ffmpeg::setRunner(myFake);     // tests me ffmpeg install kiye bina
//
//  Default runner: nova::Process::run(args[0], args[1..]).
//  Runner ko poora argv milta hai — argv[0] = binary ka naam (ya path).
// ============================================================

#include <cstddef>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace nova {
namespace Ffmpeg {

// ------------------------------------------------------------
//  FfmpegError — ffmpeg/ffprobe fail hone par yahi throw hota hai
// ------------------------------------------------------------

class FfmpegError : public std::runtime_error {
public:
    // message  : kya galat hua (Hinglish, readable)
    // exitCode : process ka exit code (-1 = chala hi nahi / pata nahi)
    // stderrTail : ffmpeg ke stderr ka aakhri hissa (asli reason wahin hota hai)
    FfmpegError(const std::string& message, int exitCode = -1, const std::string& stderrTail = "");

    int exitCode() const;
    const std::string& stderrTail() const;

private:
    int exitCode_;
    std::string stderrTail_;
};

// ------------------------------------------------------------
//  ProcessResult — ek chalu command ka natija (Process::Result ka chhota roop)
// ------------------------------------------------------------

struct ProcessResult {
    int exitCode = 0;
    std::string out;      // stdout (progress lines yahin aati hain)
    std::string err;      // stderr (asli error message yahin aata hai)
    bool ok() const { return exitCode == 0; }
};

// argv[0] = binary ka naam, baaki flags. Test me isko fake se badal do.
using Runner = std::function<ProcessResult(const std::vector<std::string>& args)>;

// ------------------------------------------------------------
//  Runner seam + binary settings
// ------------------------------------------------------------

void setRunner(Runner r);       // nullptr = wapas default runner (nova::Process::run)
Runner runner();

const std::string& binary();            void setBinary(const std::string& name);        // default "ffmpeg"
const std::string& probeBinary();       void setProbeBinary(const std::string& name);   // default "ffprobe"

bool available();                       // Process::which(binary()) khaali nahi?
std::string version();                  // "<binary> -version" ka pehla line ("" agar nahi mila)

// ------------------------------------------------------------
//  Chhote helpers (Command/Probe/Job internal me use karte hain,
//  aap bhi use kar sakte ho)
// ------------------------------------------------------------

// text ke aakhri maxBytes characters ("...") — error message chhota rakhne ke liye.
std::string tailOf(const std::string& text, std::size_t maxBytes = 2000);

// stdout/stderr ka pehla non-empty line.
std::string firstLineOf(const std::string& text);

// stdout/stderr ka aakhri non-empty line — ffmpeg me asli error wahi hota hai.
std::string lastLineOf(const std::string& text);

} // namespace Ffmpeg
} // namespace nova
