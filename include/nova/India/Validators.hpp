#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::India — Indian document validators (PIN, GSTIN, PAN, IFSC,
//                Aadhaar, mobile, vehicle, UPI)
//
//  Usage:
//      nova::India::isValidPin("110001");            // true
//      nova::India::isValidGstin("27AAPFU0939F1ZV"); // true (mod-36 checksum)
//      nova::India::isValidPan("AAPFU0939F");        // true
//      nova::India::isValidIfsc("HDFC0001234");      // true
//      nova::India::isValidAadhaar("234123412346");  // true (Verhoeff)
//      nova::India::isValidMobile("+91 98765 43210");// true
//      nova::India::isValidVehicle("MH12AB1234");    // true
//      nova::India::isValidUpi("ravi@okaxis");       // true
//
//      auto check = nova::India::checkGstin("27AAPFU0939F1ZX");
//      check.ok;        // false
//      check.reason;    // "checksum galat hai (expected V)"
//
//      nova::India::stateNameFromGstCode("27");      // "Maharashtra"
//
//  Sab validators case-insensitive hain (GSTIN/PAN/IFSC/vehicle ko
//  normalize() uppercase kar deta hai aur spaces/hyphen hata deta hai).
//  isValidX() hamesha bool deta hai, checkX() wahi kaam reason ke saath
//  karta hai (ok == true par reason khaali hota hai).
// ============================================================
class India {
public:
    struct Validation {
        bool ok = false;
        std::string reason;
        explicit operator bool() const { return ok; }
    };

    // ---- helpers ----
    // trim + uppercase + andar ke space/hyphen hata do
    static std::string normalize(std::string_view text);

    // ---- PIN code (6 digit, pehla digit 1-9) ----
    static Validation checkPin(std::string_view pin);
    static bool isValidPin(std::string_view pin);

    // ---- GSTIN (15 char: state + PAN + entity + 'Z' + mod-36 checksum) ----
    static Validation checkGstin(std::string_view gstin);
    static bool isValidGstin(std::string_view gstin);
    static char gstCheckDigit(std::string_view first14);      // 0 = input galat
    static std::string gstStateCode(std::string_view gstin);  // "27"
    static bool isValidGstStateCode(std::string_view code);
    static std::string stateNameFromGstCode(std::string_view code);
    static std::string stateNameFromGstCode(int code);

    // ---- PAN (AAAAA9999A) ----
    static Validation checkPan(std::string_view pan);
    static bool isValidPan(std::string_view pan);
    static std::string panTypeName(char fourthChar);          // 'P' -> "Individual"

    // ---- IFSC (4 letter + '0' + 6 alnum) ----
    static Validation checkIfsc(std::string_view ifsc);
    static bool isValidIfsc(std::string_view ifsc);

    // ---- Aadhaar (12 digit + Verhoeff checksum) ----
    static Validation checkAadhaar(std::string_view aadhaar);
    static bool isValidAadhaar(std::string_view aadhaar);
    static std::string maskAadhaar(std::string_view aadhaar); // "XXXX XXXX 1234"

    // ---- mobile (10 digit, 6-9 se shuru, +91 / 0 optional) ----
    static Validation checkMobile(std::string_view mobile);
    static bool isValidMobile(std::string_view mobile);
    static std::string normalizeMobile(std::string_view mobile);   // "9876543210" ya ""

    // ---- vehicle registration (MH12AB1234, DL8CAB1234, 22BH1234AA) ----
    static Validation checkVehicle(std::string_view reg);
    static bool isValidVehicle(std::string_view reg);
    static std::string vehicleStateCode(std::string_view reg);
    static std::string vehicleStateName(std::string_view code);

    // ---- UPI id (naam@handle) ----
    static Validation checkUpi(std::string_view upi);
    static bool isValidUpi(std::string_view upi);
    static std::string upiHandle(std::string_view upi);       // "okaxis"
};

} // namespace nova
