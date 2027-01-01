// ============================================================
//  nova::NumberFormat — Indian / Western grouping, compact, ordinal
// ============================================================

#include <nova/Money/NumberFormat.hpp>

#include <cstdint>
#include <cstdio>
#include <string>

namespace nova {

namespace {

std::string digitsOf(std::int64_t value)
{
    // INT64_MIN ka abs bhi safely nikalta hai
    const std::uint64_t magnitude = value < 0 ? static_cast<std::uint64_t>(-(value + 1)) + 1u
                                              : static_cast<std::uint64_t>(value);
    return std::to_string(magnitude);
}

std::string groupIndianDigits(const std::string& digits)
{
    if (digits.size() <= 3) {
        return digits;
    }
    std::string out = digits.substr(digits.size() - 3);
    std::size_t i = digits.size() - 3;
    while (i > 0) {
        const std::size_t take = (i >= 2) ? 2u : 1u;
        out = digits.substr(i - take, take) + "," + out;
        i -= take;
    }
    return out;
}

std::string groupWesternDigits(const std::string& digits)
{
    std::string out;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) {
            out += ",";
        }
        out += digits[i];
    }
    return out;
}

std::string fixedText(double value, int decimals)
{
    if (decimals < 0) {
        decimals = 0;
    }
    if (decimals > 9) {
        decimals = 9;
    }
    char buffer[600];
    std::snprintf(buffer, sizeof buffer, "%.*f", decimals, value);
    return std::string(buffer);
}

// "1.0" -> "1", "1.2" -> "1.2"
std::string stripTrailingZero(std::string text)
{
    if (text.size() >= 2 && text.compare(text.size() - 2, 2, ".0") == 0) {
        text.erase(text.size() - 2);
    }
    return text;
}

// thresholds[0..2] = teen boundary (chhote se bade), suffixes[0..3]
std::string compactWithSuffix(double value, const double* thresholds, const char* const* suffixes)
{
    const bool negative = value < 0;
    const double a = negative ? -value : value;
    double scaled = a;
    int index = 0;
    if (a >= thresholds[2]) {
        scaled = a / thresholds[2];
        index = 3;
    } else if (a >= thresholds[1]) {
        scaled = a / thresholds[1];
        index = 2;
    } else if (a >= thresholds[0]) {
        scaled = a / thresholds[0];
        index = 1;
    }
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.1f", scaled);
    std::string out = stripTrailingZero(std::string(buffer));
    out += suffixes[index];
    return negative ? "-" + out : out;
}

} // namespace

std::string NumberFormat::indian(std::int64_t value)
{
    const std::string digits = groupIndianDigits(digitsOf(value));
    return value < 0 ? "-" + digits : digits;
}

std::string NumberFormat::western(std::int64_t value)
{
    const std::string digits = groupWesternDigits(digitsOf(value));
    return value < 0 ? "-" + digits : digits;
}

std::string NumberFormat::plain(std::int64_t value)
{
    return std::to_string(value);
}

std::string NumberFormat::indianFixed(double value, int decimals)
{
    std::string text = fixedText(value, decimals);
    bool negative = false;
    if (!text.empty() && text[0] == '-') {
        negative = true;
        text.erase(0, 1);
    }
    std::string integerPart = text;
    std::string fractionPart;
    const std::size_t dot = text.find('.');
    if (dot != std::string::npos) {
        integerPart = text.substr(0, dot);
        fractionPart = text.substr(dot);
    }
    std::string out = groupIndianDigits(integerPart) + fractionPart;
    return negative ? "-" + out : out;
}

std::string NumberFormat::westernFixed(double value, int decimals)
{
    std::string text = fixedText(value, decimals);
    bool negative = false;
    if (!text.empty() && text[0] == '-') {
        negative = true;
        text.erase(0, 1);
    }
    std::string integerPart = text;
    std::string fractionPart;
    const std::size_t dot = text.find('.');
    if (dot != std::string::npos) {
        integerPart = text.substr(0, dot);
        fractionPart = text.substr(dot);
    }
    std::string out = groupWesternDigits(integerPart) + fractionPart;
    return negative ? "-" + out : out;
}

std::string NumberFormat::compactIndian(double value)
{
    static const char* const suffixes[] = {"", " thousand", " lakh", " crore"};
    static const double thresholds[] = {1e3, 1e5, 1e7};   // thousand, lakh, crore
    return compactWithSuffix(value, thresholds, suffixes);
}

std::string NumberFormat::compactWestern(double value)
{
    static const char* const suffixes[] = {"", "K", "M", "B"};
    static const double thresholds[] = {1e3, 1e6, 1e9};   // K, M, B
    return compactWithSuffix(value, thresholds, suffixes);
}

std::string NumberFormat::ordinal(std::int64_t value)
{
    const std::int64_t magnitude = value < 0 ? -value : value;
    const std::int64_t lastTwo = magnitude % 100;
    const char* suffix = "th";
    if (lastTwo < 11 || lastTwo > 13) {
        const std::int64_t last = magnitude % 10;
        if (last == 1) {
            suffix = "st";
        } else if (last == 2) {
            suffix = "nd";
        } else if (last == 3) {
            suffix = "rd";
        }
    }
    return std::to_string(value) + suffix;
}

} // namespace nova
