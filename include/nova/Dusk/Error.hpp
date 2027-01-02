#pragma once

#include <stdexcept>
#include <string>

namespace nova {
namespace Dusk {

// ============================================================
//  nova::Dusk::DuskError — nova::Dusk ki har galti isi ek type se aati hai
//
//  WebDriver server jo W3C error bhejta hai (jaise "no such element",
//  "invalid session id", "stale element reference") wo `errorCode()` me
//  rehta hai, taaki caller use pakad kar branch kar sake:
//
//      try {
//          driver.element(Selector::css("#login")).click();
//      } catch (const DuskError& e) {
//          if (e.errorCode() == "no such element") { ... }
//      }
//
//  errorCode() khali "" hota hai jab galti WebDriver ki nahi (jaise
//  connection fail, ya JSON kharab).
// ============================================================
class DuskError : public std::runtime_error {
public:
    DuskError(const std::string& message, const std::string& errorCode = "")
        : std::runtime_error(message), errorCode_(errorCode) {}

    // W3C error code, jaise "no such element" (khali = koi code nahi)
    const std::string& errorCode() const { return errorCode_; }

private:
    std::string errorCode_;
};

} // namespace Dusk
} // namespace nova
