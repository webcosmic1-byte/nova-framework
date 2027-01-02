#pragma once

#include <nova/Dusk/Error.hpp>

#include <string>

namespace nova {
namespace Dusk {

// ============================================================
//  nova::Dusk::AssertionFailed — Dusk-style assertion ka fail hona
//
//  Ye DuskError ka hi ek subclass hai (isliye `catch (const DuskError&)`
//  aur `catch (const AssertionFailed&)` dono se pakda jaata hai).
//
//  Message me hamesha wo path likha hota hai jahan failure ka screenshot aur
//  page source rakhe gaye hain, taaki test log dekh kar seedha file khol sako.
//
//  Usage:
//      try {
//          browser.assertSee("Dashboard");
//      } catch (const nova::Dusk::AssertionFailed& e) {
//          std::puts(e.what());          // "... screenshot: storage/dusk-failures/assert-see-1.png"
//          std::puts(e.screenshotPath().c_str());
//          std::puts(e.sourcePath().c_str());
//      }
// ============================================================
class AssertionFailed : public DuskError {
public:
    AssertionFailed(const std::string& message, const std::string& screenshotPath = "",
                    const std::string& sourcePath = "")
        : DuskError(message, "assertion-failed"),
          screenshotPath_(screenshotPath),
          sourcePath_(sourcePath) {}

    // failure ke waqt bani screenshot ki file (khali = nahi bani)
    const std::string& screenshotPath() const { return screenshotPath_; }
    // failure ke waqt save kiya page source (khali = nahi bana)
    const std::string& sourcePath() const { return sourcePath_; }

private:
    std::string screenshotPath_;
    std::string sourcePath_;
};

} // namespace Dusk
} // namespace nova
