#pragma once

// ============================================================
//  <nova/Sms.hpp> — SMS module ek include me
//
//      #include <nova/Sms.hpp>
//
//      nova::Sms::TwilioConfig tw;
//      tw.accountSid = "ACxxx"; tw.authToken = "xxx"; tw.from = "+15005550006";
//
//      nova::Sms::SmsClient sms(std::make_shared<nova::Sms::TwilioSmsProvider>(tw));
//      sms.templateText("Hi {{name}}, your code is {{code}}");
//      sms.sendTemplate("+919812345678", {{"name", "Ravi"}, {"code", "123456"}});
//
//  Detail docs: docs/sms.md
// ============================================================

#include <nova/Sms/SmsClient.hpp>
