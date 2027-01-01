#pragma once

// ============================================================
//  <nova/Otp.hpp> — OTP module ek include me
//
//      #include <nova/Otp.hpp>
//
//      nova::OtpConfig cfg;
//      cfg.secret = "otp-secret";
//      nova::Otp otp(cfg);
//
//      nova::Otp::Issued issued = otp.issueNew(now);
//      nova::OtpVerifyResult r = otp.verify(issued.token, userCode, now);
//
//  Detail docs: docs/otp.md
// ============================================================

#include <nova/Otp/Otp.hpp>
