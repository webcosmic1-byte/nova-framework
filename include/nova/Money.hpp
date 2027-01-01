#pragma once

// ============================================================
//  <nova/Money.hpp> — poora Money module ek include me
//
//      #include <nova/Money.hpp>
//
//      nova::Money m = nova::Money::fromRupees(123456, 78);   // 123456.78
//      m.toString();                       // "₹1,23,456.78"
//      m.toWords();                        // "one lakh twenty-three thousand ... only"
//      auto b = nova::Money::gstBreakup(nova::Money::fromRupees(1180), 18.0);
//      b.base;  b.gst;  b.total;           // base + gst == total
//
//      nova::NumberFormat::indian(1234567);       // "12,34,567"
//      nova::NumberFormat::compactIndian(120000); // "1.2 lakh"
// ============================================================

#include <nova/Money/Money.hpp>
#include <nova/Money/NumberFormat.hpp>
