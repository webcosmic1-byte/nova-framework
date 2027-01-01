#pragma once

#include <cstdint>
#include <string>

namespace nova {

// ============================================================
//  nova::NumberFormat — number ko Indian/English style me likhna
//
//  Usage:
//      nova::NumberFormat::indian(1234567);        // "12,34,567"
//      nova::NumberFormat::western(1234567);       // "1,234,567"
//      nova::NumberFormat::plain(1234567);         // "1234567"
//      nova::NumberFormat::indianFixed(123456.78); // "1,23,456.78"
//      nova::NumberFormat::compactIndian(120000);  // "1.2 lakh"
//      nova::NumberFormat::compactIndian(34000000);// "3.4 crore"
//      nova::NumberFormat::ordinal(21);            // "21st"
//
//  Indian grouping: aakhri 3 digit ka ek group, uske baad 2-2 digit ke
//  group (1,23,456.78). Western: har 3 digit (123,456.78).
// ============================================================
class NumberFormat {
public:
    static std::string indian(std::int64_t value);            // "12,34,567"
    static std::string western(std::int64_t value);           // "1,234,567"
    static std::string plain(std::int64_t value);             // "1234567"

    static std::string indianFixed(double value, int decimals = 2);   // "1,23,456.78"
    static std::string westernFixed(double value, int decimals = 2);  // "123,456.78"

    // "1.2 lakh" / "3.4 crore" — int bhi double me hi jaata hai (ambiguity na ho)
    static std::string compactIndian(double value);
    static std::string compactWestern(double value);                 // "1.2M" / "3.4K" / "12.0B"

    static std::string ordinal(std::int64_t value);                  // "1st", "2nd", "3rd", "11th"
};

} // namespace nova
