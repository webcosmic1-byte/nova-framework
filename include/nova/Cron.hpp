#pragma once

// ============================================================
//  <nova/Cron.hpp> — poora Cron module ek include me
//
//      #include <nova/Cron.hpp>
//
//      auto c = nova::Cron::parse("*/15 9-18 * * 1-5");
//      c.matches(1767254400);         // us minute par chalega?
//      c.next(1767254400);            // agla match (UTC epoch)
//
//      nova::Cron::isBusinessDay(epoch);
//      nova::Cron::addBusinessDays(epoch, 3);
//
//  Business-day helpers isi umbrella me hain (nova/Date.hpp ko chhua nahi).
// ============================================================

#include <nova/Cron/Cron.hpp>
