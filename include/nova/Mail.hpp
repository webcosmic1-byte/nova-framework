#pragma once

// ============================================================
//  nova::Mail — email bhejne ka poora module (ek include)
//
//  Usage:
//      #include <nova/Mail.hpp>
//
//      nova::Mail::Message msg;
//      msg.from = "nova@example.com";
//      msg.to.push_back("user@example.com");
//      msg.subject = "Hello";
//      msg.text = "Namaste!";
//
//      nova::Mail::SmtpConfig cfg;
//      cfg.host = "smtp.example.com"; cfg.port = 587;
//      nova::Mail::SmtpClient(cfg).send(msg);
//
//  Detail docs: docs/mail.md
// ============================================================

#include <nova/Mail/MailError.hpp>
#include <nova/Mail/Message.hpp>
#include <nova/Mail/MailBuilder.hpp>
#include <nova/Mail/SmtpClient.hpp>
#include <nova/Mail/Transport.hpp>
