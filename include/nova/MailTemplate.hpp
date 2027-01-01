#pragma once

// ============================================================
//  <nova/MailTemplate.hpp> — email template + queued mail job
//
//      #include <nova/MailTemplate.hpp>
//
//      nova::MailTemplate tpl("welcome", "Namaste {{ name }}!",
//                             "<p>Hi {{ name }}, order {{ order.id }} ready hai.</p>",
//                             "Hi {{ name }}, order {{ order.id }} ready hai.");
//      tpl.from("no-reply@shop.in");
//
//      nova::Mail::Message msg = tpl.build("ravi@example.com", data);
//      // ya queue par daal do:
//      nova::MailJob::push(queue, tpl, "ravi@example.com", data);
//
//  Detail docs: docs/mailtemplate.md
// ============================================================

#include <nova/MailTemplate/MailTemplate.hpp>
