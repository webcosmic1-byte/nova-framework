// ============================================================
//  nova::Money / nova::NumberFormat / nova::India / nova::Cron / nova::Geo
//  self-check (Section K chunk 1 — Indian/utility layer)
//
//  Sab tests offline + deterministic hain: koi network nahi, koi wall-clock
//  nahi (Cron/Geo sab fixed epoch par chalte hain).
// ============================================================

#include <nova/Captcha.hpp>
#include <nova/Cron.hpp>
#include <nova/Geo.hpp>
#include <nova/India.hpp>
#include <nova/Money.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <string>
#include <vector>

using namespace nova;

namespace {

const std::int64_t kJan1_2026 = 1767225600;   // 2026-01-01 00:00:00 UTC (Thursday)

std::string rupeeSymbol()
{
    return Money::defaultSymbol();
}

} // namespace

NOVA_TEST_MAIN("nova::Money / India / Cron / Geo")

    // ============================================================
    //  Money — banane ke tarike + components
    // ============================================================
    {
        const Money m = Money::fromRupees(123456, 78);
        NOVA_CHECK_EQ(m.paise(), 12345678);
        NOVA_CHECK_EQ(m.rupees(), 123456);
        NOVA_CHECK_EQ(m.paisePart(), 78);
        NOVA_CHECK_FALSE(m.isZero());
        NOVA_CHECK_FALSE(m.isNegative());

        const Money negative = Money::fromRupees(-123, 45);
        NOVA_CHECK_EQ(negative.paise(), -12345);
        NOVA_CHECK_EQ(negative.rupees(), -123);
        NOVA_CHECK_EQ(negative.paisePart(), 45);
        NOVA_CHECK_TRUE(negative.isNegative());
        NOVA_CHECK_EQ(negative.abs().paise(), 12345);

        NOVA_CHECK_EQ(Money::fromPaise(-1).rupees(), 0);
        NOVA_CHECK_EQ(Money::fromPaise(-1).paisePart(), 1);
        NOVA_CHECK_TRUE(Money::zero().isZero());
        NOVA_CHECK_EQ(Money::fromRupees(5).paise(), 500);
    }

    // ============================================================
    //  Money — parsing
    // ============================================================
    {
        NOVA_CHECK_EQ(Money::parse("1,234.56").paise(), 123456);
        NOVA_CHECK_EQ(Money::parse("1234.5").paise(), 123450);
        NOVA_CHECK_EQ(Money::parse("1234").paise(), 123400);
        NOVA_CHECK_EQ(Money::parse("-12.50").paise(), -1250);
        NOVA_CHECK_EQ(Money::parse("  Rs. 1,234.56 ").paise(), 123456);
        NOVA_CHECK_EQ(Money::parse("INR 1,234").paise(), 123400);
        NOVA_CHECK_EQ(Money::parse("1,23,456.78").paise(), 12345678);
        NOVA_CHECK_EQ(Money::parse("\xE2\x82\xB9" "1,234.56").paise(), 123456);   // ₹1,234.56
        NOVA_CHECK_EQ(Money::parse("\xE2\x82\xB9" "-5").paise(), -500);
        NOVA_CHECK_EQ(Money::parse("+7.25").paise(), 725);
        NOVA_CHECK_EQ(Money::parse("1.005").paise(), 101);   // teesra digit round

        Money out;
        NOVA_CHECK_TRUE(Money::tryParse("99.99", out));
        NOVA_CHECK_EQ(out.paise(), 9999);
        NOVA_CHECK_FALSE(Money::tryParse("", out));
        NOVA_CHECK_FALSE(Money::tryParse("   ", out));
        NOVA_CHECK_FALSE(Money::tryParse("abc", out));
        NOVA_CHECK_FALSE(Money::tryParse("12abc", out));
        NOVA_CHECK_FALSE(Money::tryParse("1.2.3", out));
        NOVA_CHECK_FALSE(Money::tryParse("12.", out));
        NOVA_CHECK_FALSE(Money::tryParse("Rs.", out));
        NOVA_CHECK_FALSE(Money::tryParse("1,2,3,4,5,6,7,8,9,0,1,2,3,4,5,6", out));   // bahut bada
        NOVA_CHECK_EQ(out.paise(), 9999);   // fail par out nahi badalta

        NOVA_CHECK_THROWS(Money::parse("not money"));
        NOVA_CHECK_THROWS(Money::parse(""));
    }

    // ============================================================
    //  Money — formatting
    // ============================================================
    {
        const Money m = Money::fromRupees(123456, 78);
        NOVA_CHECK_STR_EQ(m.formatPlain(), "1,23,456.78");
        NOVA_CHECK_STR_EQ(m.toString(), rupeeSymbol() + "1,23,456.78");
        NOVA_CHECK_STR_EQ(m.formatWestern(), "123,456.78");
        NOVA_CHECK_STR_EQ(m.format("Rs. "), "Rs. 1,23,456.78");
        NOVA_CHECK_STR_EQ(m.format(""), "1,23,456.78");

        NOVA_CHECK_STR_EQ(Money::fromPaise(5).formatPlain(), "0.05");
        NOVA_CHECK_STR_EQ(Money::fromPaise(-5).formatPlain(), "-0.05");
        NOVA_CHECK_STR_EQ(Money::fromPaise(0).formatPlain(), "0.00");
        NOVA_CHECK_STR_EQ(Money::fromRupees(10000000).formatPlain(), "1,00,00,000.00");
        NOVA_CHECK_STR_EQ(Money::fromRupees(100000).formatPlain(), "1,00,000.00");
        NOVA_CHECK_STR_EQ(Money::fromRupees(1000).formatWestern(), "1,000.00");
        NOVA_CHECK_STR_EQ(Money::fromRupees(-1234, 56).toString(), "-" + rupeeSymbol() + "1,234.56");

        // parse -> format round trip
        const Money parsed = Money::parse("\xE2\x82\xB9" "1,23,456.78");
        NOVA_CHECK_STR_EQ(parsed.toString(), rupeeSymbol() + "1,23,456.78");
    }

    // ============================================================
    //  Money — words (INR)
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(Money::fromPaise(0).toWords(), "zero rupees only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(1).toWords(), "one rupee only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(5).toWords(), "five rupees only");
        NOVA_CHECK_STR_EQ(Money::fromPaise(50).toWords(), "fifty paise only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(123, 45).toWords(), "one hundred twenty-three rupees and forty-five paise only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(123456, 78).toWords(),
                          "one lakh twenty-three thousand four hundred fifty-six rupees and seventy-eight paise only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(10000000).toWords(), "one crore rupees only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(100000).toWords(), "one lakh rupees only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(1000).toWords(), "one thousand rupees only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(-5).toWords(), "minus five rupees only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(2100000000).toWords(),
                          "two hundred ten crore rupees only");
        NOVA_CHECK_STR_EQ(Money::fromRupees(15, 1).toWords(), "fifteen rupees and one paise only");
    }

    // ============================================================
    //  Money — arithmetic + comparison
    // ============================================================
    {
        const Money a = Money::fromRupees(1000, 50);
        const Money b = Money::fromRupees(250, 25);
        NOVA_CHECK_EQ((a + b).paise(), 125075);
        NOVA_CHECK_EQ((a - b).paise(), 75025);
        NOVA_CHECK_EQ((b - a).paise(), -75025);
        NOVA_CHECK_EQ((-a).paise(), -100050);
        NOVA_CHECK_EQ((a * 3).paise(), 300150);
        NOVA_CHECK_EQ((3 * a).paise(), 300150);
        NOVA_CHECK_EQ((a / 2).paise(), 50025);
        NOVA_CHECK_EQ((Money::fromPaise(5) / 2).paise(), 3);     // 2.5 -> 3 (half away)
        NOVA_CHECK_EQ((Money::fromPaise(-5) / 2).paise(), -3);
        NOVA_CHECK_THROWS(a / 0);

        Money acc = a;
        acc += b;
        NOVA_CHECK_EQ(acc.paise(), 125075);
        acc -= b;
        NOVA_CHECK_EQ(acc.paise(), 100050);
        acc *= 2;
        NOVA_CHECK_EQ(acc.paise(), 200100);

        NOVA_CHECK_TRUE(b < a);
        NOVA_CHECK_TRUE(a > b);
        NOVA_CHECK_TRUE(a >= a);
        NOVA_CHECK_TRUE(a <= a);
        NOVA_CHECK_TRUE(a == Money::fromRupees(1000, 50));
        NOVA_CHECK_TRUE(a != b);
    }

    // ============================================================
    //  Money — percentage / GST / rounding
    // ============================================================
    {
        NOVA_CHECK_EQ(Money::fromRupees(1000).percent(18.0).paise(), 18000);
        NOVA_CHECK_EQ(Money::fromRupees(1000).percent(0.0).paise(), 0);
        NOVA_CHECK_EQ(Money::fromRupees(100).percent(2.5).paise(), 250);
        NOVA_CHECK_EQ(Money::fromPaise(1).percent(50.0).paise(), 1);   // 0.5 paise -> 1

        // GST: 1000 base, 18% -> 180 gst, 1180 total
        NOVA_CHECK_EQ(Money::gstFromBase(Money::fromRupees(1000), 18.0).paise(), 18000);
        NOVA_CHECK_EQ(Money::totalWithGst(Money::fromRupees(1000), 18.0).paise(), 118000);
        NOVA_CHECK_EQ(Money::baseFromTotal(Money::fromRupees(1180), 18.0).paise(), 100000);

        const Money::GstBreakup breakup = Money::gstBreakup(Money::fromRupees(1180), 18.0);
        NOVA_CHECK_EQ(breakup.base.paise(), 100000);
        NOVA_CHECK_EQ(breakup.gst.paise(), 18000);
        NOVA_CHECK_EQ(breakup.total.paise(), 118000);
        NOVA_CHECK_EQ((breakup.base + breakup.gst).paise(), breakup.total.paise());

        // 5% GST ka non-round case — base + gst == total hamesha
        const Money::GstBreakup odd = Money::gstBreakup(Money::fromRupees(999, 99), 5.0);
        NOVA_CHECK_EQ((odd.base + odd.gst).paise(), odd.total.paise());
        NOVA_CHECK_TRUE(odd.gst.paise() > 0);
        NOVA_CHECK_THROWS(Money::baseFromTotal(Money::fromRupees(10), -100.0));

        // rounding
        NOVA_CHECK_EQ(Money::fromPaise(150).roundToRupee().paise(), 200);
        NOVA_CHECK_EQ(Money::fromPaise(149).roundToRupee().paise(), 100);
        NOVA_CHECK_EQ(Money::fromPaise(-150).roundToRupee().paise(), -200);
        NOVA_CHECK_EQ(Money::fromPaise(149).floorToRupee().paise(), 100);
        NOVA_CHECK_EQ(Money::fromPaise(149).ceilToRupee().paise(), 200);
        NOVA_CHECK_EQ(Money::fromPaise(-150).floorToRupee().paise(), -200);
        NOVA_CHECK_EQ(Money::fromPaise(-150).ceilToRupee().paise(), -100);
        NOVA_CHECK_EQ(Money::fromPaise(100).floorToRupee().paise(), 100);
        NOVA_CHECK_EQ(Money::fromPaise(1234).roundTo(500).paise(), 1000);
        NOVA_CHECK_EQ(Money::fromPaise(1300).roundTo(500).paise(), 1500);
        NOVA_CHECK_THROWS(Money::fromPaise(100).roundTo(0));
    }

    // ============================================================
    //  NumberFormat
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(NumberFormat::indian(1234567), "12,34,567");
        NOVA_CHECK_STR_EQ(NumberFormat::indian(-1234567), "-12,34,567");
        NOVA_CHECK_STR_EQ(NumberFormat::indian(999), "999");
        NOVA_CHECK_STR_EQ(NumberFormat::indian(1000), "1,000");
        NOVA_CHECK_STR_EQ(NumberFormat::indian(100000), "1,00,000");
        NOVA_CHECK_STR_EQ(NumberFormat::indian(0), "0");
        NOVA_CHECK_STR_EQ(NumberFormat::western(1234567), "1,234,567");
        NOVA_CHECK_STR_EQ(NumberFormat::western(999), "999");
        NOVA_CHECK_STR_EQ(NumberFormat::plain(1234567), "1234567");
        NOVA_CHECK_STR_EQ(NumberFormat::plain(-42), "-42");

        NOVA_CHECK_STR_EQ(NumberFormat::indianFixed(123456.78), "1,23,456.78");
        NOVA_CHECK_STR_EQ(NumberFormat::indianFixed(-123456.789, 2), "-1,23,456.79");
        NOVA_CHECK_STR_EQ(NumberFormat::indianFixed(1000.0, 0), "1,000");
        NOVA_CHECK_STR_EQ(NumberFormat::westernFixed(123456.5, 1), "123,456.5");

        NOVA_CHECK_STR_EQ(NumberFormat::compactIndian(120000), "1.2 lakh");
        NOVA_CHECK_STR_EQ(NumberFormat::compactIndian(34000000), "3.4 crore");
        NOVA_CHECK_STR_EQ(NumberFormat::compactIndian(1200), "1.2 thousand");
        NOVA_CHECK_STR_EQ(NumberFormat::compactIndian(100000), "1 lakh");
        NOVA_CHECK_STR_EQ(NumberFormat::compactIndian(500), "500");
        NOVA_CHECK_STR_EQ(NumberFormat::compactIndian(-250000.0), "-2.5 lakh");
        NOVA_CHECK_STR_EQ(NumberFormat::compactIndian(0), "0");
        NOVA_CHECK_STR_EQ(NumberFormat::compactWestern(1200000), "1.2M");
        NOVA_CHECK_STR_EQ(NumberFormat::compactWestern(1500), "1.5K");
        NOVA_CHECK_STR_EQ(NumberFormat::compactWestern(500), "500");

        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(1), "1st");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(2), "2nd");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(3), "3rd");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(4), "4th");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(11), "11th");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(12), "12th");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(13), "13th");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(21), "21st");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(111), "111th");
        NOVA_CHECK_STR_EQ(NumberFormat::ordinal(0), "0th");
    }

    // ============================================================
    //  India — normalize
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(India::normalize("  27 aapfu-0939 f1zv "), "27AAPFU0939F1ZV");
        NOVA_CHECK_STR_EQ(India::normalize(""), "");
        NOVA_CHECK_STR_EQ(India::normalize("mh_12.34"), "MH1234");
    }

    // ============================================================
    //  India — PIN
    // ============================================================
    {
        NOVA_CHECK_TRUE(India::isValidPin("110001"));
        NOVA_CHECK_TRUE(India::isValidPin("400001"));
        NOVA_CHECK_TRUE(India::isValidPin("110 001"));    // space ignore
        NOVA_CHECK_FALSE(India::isValidPin("011001"));    // 0 se shuru
        NOVA_CHECK_FALSE(India::isValidPin("11000"));     // 5 digit
        NOVA_CHECK_FALSE(India::isValidPin("1100011"));   // 7 digit
        NOVA_CHECK_FALSE(India::isValidPin("11000a"));
        NOVA_CHECK_FALSE(India::isValidPin(""));

        const India::Validation bad = India::checkPin("011001");
        NOVA_CHECK_FALSE(bad.ok);
        NOVA_CHECK_TRUE(!bad.reason.empty());
        const India::Validation good = India::checkPin("110001");
        NOVA_CHECK_TRUE(good.ok);
        NOVA_CHECK_TRUE(good.reason.empty());
        NOVA_CHECK_TRUE(static_cast<bool>(good));
        NOVA_CHECK_FALSE(static_cast<bool>(bad));
    }

    // ============================================================
    //  India — GSTIN
    // ============================================================
    {
        NOVA_CHECK_TRUE(India::isValidGstin("27AAPFU0939F1ZV"));
        NOVA_CHECK_TRUE(India::isValidGstin("29AAGCB7383J1Z4"));
        NOVA_CHECK_TRUE(India::isValidGstin("27aapfu0939f1zv"));   // lowercase chalega
        NOVA_CHECK_FALSE(India::isValidGstin("27AAPFU0939F1ZX"));  // checksum galat
        NOVA_CHECK_FALSE(India::isValidGstin("27AAPFU0939F1Z"));   // 14 char
        NOVA_CHECK_FALSE(India::isValidGstin("00AAPFU0939F1ZV"));  // state code galat
        NOVA_CHECK_FALSE(India::isValidGstin("27AAPFU0939F1AY"));  // 14th char 'Z' nahi
        NOVA_CHECK_FALSE(India::isValidGstin("27AAPFU0939A1ZV"));  // PAN ka 9th char letter nahi
        NOVA_CHECK_FALSE(India::isValidGstin(""));

        NOVA_CHECK_EQ(India::gstCheckDigit("27AAPFU0939F1Z"), 'V');
        NOVA_CHECK_EQ(India::gstCheckDigit("29AAGCB7383J1Z"), '4');
        NOVA_CHECK_EQ(India::gstCheckDigit("short"), '0');
        NOVA_CHECK_EQ(India::gstCheckDigit("27AAPFU0939F1!"), '0');

        NOVA_CHECK_STR_EQ(India::gstStateCode("27AAPFU0939F1ZV"), "27");
        NOVA_CHECK_STR_EQ(India::gstStateCode("00AAPFU0939F1ZV"), "");
        NOVA_CHECK_STR_EQ(India::gstStateCode("2"), "");

        NOVA_CHECK_STR_EQ(India::stateNameFromGstCode("27"), "Maharashtra");
        NOVA_CHECK_STR_EQ(India::stateNameFromGstCode("07"), "Delhi");
        NOVA_CHECK_STR_EQ(India::stateNameFromGstCode("7"), "Delhi");
        NOVA_CHECK_STR_EQ(India::stateNameFromGstCode("36"), "Telangana");
        NOVA_CHECK_STR_EQ(India::stateNameFromGstCode("99"), "Centre Jurisdiction");
        NOVA_CHECK_STR_EQ(India::stateNameFromGstCode("00"), "");
        NOVA_CHECK_STR_EQ(India::stateNameFromGstCode(33), "Tamil Nadu");
        NOVA_CHECK_STR_EQ(India::stateNameFromGstCode(200), "");

        NOVA_CHECK_TRUE(India::isValidGstStateCode("27"));
        NOVA_CHECK_TRUE(India::isValidGstStateCode("38"));
        NOVA_CHECK_FALSE(India::isValidGstStateCode("00"));
        NOVA_CHECK_FALSE(India::isValidGstStateCode("39"));
        NOVA_CHECK_FALSE(India::isValidGstStateCode("AB"));
        NOVA_CHECK_FALSE(India::isValidGstStateCode("2"));

        const India::Validation bad = India::checkGstin("27AAPFU0939F1ZX");
        NOVA_CHECK_FALSE(bad.ok);
        NOVA_CHECK_TRUE(bad.reason.find("checksum") != std::string::npos);
    }

    // ============================================================
    //  India — PAN
    // ============================================================
    {
        NOVA_CHECK_TRUE(India::isValidPan("AAPFU0939F"));
        NOVA_CHECK_TRUE(India::isValidPan("AAPFP0939F"));
        NOVA_CHECK_TRUE(India::isValidPan("aapfu0939f"));     // lowercase
        NOVA_CHECK_FALSE(India::isValidPan("AAPFU0939"));     // 9 char
        NOVA_CHECK_FALSE(India::isValidPan("AAPFU0939FF"));   // 11 char
        NOVA_CHECK_FALSE(India::isValidPan("AAPF10939F"));    // 5th char digit
        NOVA_CHECK_FALSE(India::isValidPan("1111111111"));
        NOVA_CHECK_FALSE(India::isValidPan("AAAQE0939F"));    // 4th char galat type
        NOVA_CHECK_FALSE(India::isValidPan(""));

        NOVA_CHECK_STR_EQ(India::panTypeName('P'), "Individual");
        NOVA_CHECK_STR_EQ(India::panTypeName('C'), "Company");
        NOVA_CHECK_STR_EQ(India::panTypeName('F'), "Firm / LLP");
        NOVA_CHECK_STR_EQ(India::panTypeName('Z'), "");
    }

    // ============================================================
    //  India — IFSC
    // ============================================================
    {
        NOVA_CHECK_TRUE(India::isValidIfsc("HDFC0001234"));
        NOVA_CHECK_TRUE(India::isValidIfsc("SBIN0000001"));
        NOVA_CHECK_TRUE(India::isValidIfsc("hdfc0001234"));
        NOVA_CHECK_FALSE(India::isValidIfsc("HDFC1001234"));   // 5th char '0' nahi
        NOVA_CHECK_FALSE(India::isValidIfsc("HDF00001234"));   // 4th char digit
        NOVA_CHECK_FALSE(India::isValidIfsc("HDFC000123"));    // 10 char
        NOVA_CHECK_FALSE(India::isValidIfsc("HDFC00012345"));  // 12 char
        NOVA_CHECK_FALSE(India::isValidIfsc(""));

        const India::Validation bad = India::checkIfsc("HDFC1001234");
        NOVA_CHECK_FALSE(bad.ok);
        NOVA_CHECK_TRUE(!bad.reason.empty());
    }

    // ============================================================
    //  India — Aadhaar (Verhoeff)
    // ============================================================
    {
        NOVA_CHECK_TRUE(India::isValidAadhaar("234123412346"));
        NOVA_CHECK_TRUE(India::isValidAadhaar("999941057058"));
        NOVA_CHECK_TRUE(India::isValidAadhaar("800000000008"));
        NOVA_CHECK_TRUE(India::isValidAadhaar("2341 2341 2346"));   // space ignore
        NOVA_CHECK_FALSE(India::isValidAadhaar("234123412345"));    // checksum galat
        NOVA_CHECK_FALSE(India::isValidAadhaar("034123412346"));    // 0/1 se shuru
        NOVA_CHECK_FALSE(India::isValidAadhaar("134123412346"));    // 1 se shuru
        NOVA_CHECK_FALSE(India::isValidAadhaar("23412341234"));     // 11 digit
        NOVA_CHECK_FALSE(India::isValidAadhaar("2341234123467"));   // 13 digit
        NOVA_CHECK_FALSE(India::isValidAadhaar("23412341234a"));
        NOVA_CHECK_FALSE(India::isValidAadhaar(""));

        NOVA_CHECK_STR_EQ(India::maskAadhaar("234123412346"), "XXXX XXXX 2346");
        NOVA_CHECK_STR_EQ(India::maskAadhaar("2341"), "");
    }

    // ============================================================
    //  India — mobile
    // ============================================================
    {
        NOVA_CHECK_TRUE(India::isValidMobile("9876543210"));
        NOVA_CHECK_TRUE(India::isValidMobile("+91 98765 43210"));
        NOVA_CHECK_TRUE(India::isValidMobile("+91-9876543210"));
        NOVA_CHECK_TRUE(India::isValidMobile("09876543210"));
        NOVA_CHECK_TRUE(India::isValidMobile("919876543210"));
        NOVA_CHECK_TRUE(India::isValidMobile("98765-43210"));
        NOVA_CHECK_FALSE(India::isValidMobile("5876543210"));      // 6-9 se shuru nahi
        NOVA_CHECK_FALSE(India::isValidMobile("98765"));           // 5 digit
        NOVA_CHECK_FALSE(India::isValidMobile("98765432109"));     // 11 digit
        NOVA_CHECK_FALSE(India::isValidMobile("+9876543210"));     // + bina country code
        NOVA_CHECK_FALSE(India::isValidMobile("+9198765"));        // adhura
        NOVA_CHECK_FALSE(India::isValidMobile("98765abcde"));
        NOVA_CHECK_FALSE(India::isValidMobile(""));

        NOVA_CHECK_STR_EQ(India::normalizeMobile("+91 98765 43210"), "9876543210");
        NOVA_CHECK_STR_EQ(India::normalizeMobile("09876543210"), "9876543210");
        NOVA_CHECK_STR_EQ(India::normalizeMobile("12345"), "");
    }

    // ============================================================
    //  India — vehicle registration
    // ============================================================
    {
        NOVA_CHECK_TRUE(India::isValidVehicle("MH12AB1234"));
        NOVA_CHECK_TRUE(India::isValidVehicle("DL8CAB1234"));
        NOVA_CHECK_TRUE(India::isValidVehicle("KA01A1234"));
        NOVA_CHECK_TRUE(India::isValidVehicle("MH 12 AB 1234"));   // space ignore
        NOVA_CHECK_TRUE(India::isValidVehicle("22BH1234AA"));      // BH series
        NOVA_CHECK_FALSE(India::isValidVehicle("ZZ12AB1234"));     // state code galat
        NOVA_CHECK_FALSE(India::isValidVehicle("MHAB1234"));       // district digit nahi
        NOVA_CHECK_FALSE(India::isValidVehicle("MH12AB12345"));    // 5 digit number
        NOVA_CHECK_FALSE(India::isValidVehicle("MH12ABCD1234"));   // 4 letter series
        NOVA_CHECK_FALSE(India::isValidVehicle("MH"));
        NOVA_CHECK_FALSE(India::isValidVehicle(""));
        NOVA_CHECK_FALSE(India::isValidVehicle("22BH1234A"));      // BH adhura

        NOVA_CHECK_STR_EQ(India::vehicleStateCode("MH12AB1234"), "MH");
        NOVA_CHECK_STR_EQ(India::vehicleStateCode("ZZ12AB1234"), "");
        NOVA_CHECK_STR_EQ(India::vehicleStateName("MH"), "Maharashtra");
        NOVA_CHECK_STR_EQ(India::vehicleStateName("DL"), "Delhi");
        NOVA_CHECK_STR_EQ(India::vehicleStateName("ZZ"), "");
    }

    // ============================================================
    //  India — UPI
    // ============================================================
    {
        NOVA_CHECK_TRUE(India::isValidUpi("ravi@okaxis"));
        NOVA_CHECK_TRUE(India::isValidUpi("ravi.kumar@ybl"));
        NOVA_CHECK_TRUE(India::isValidUpi("ravi_99@paytm"));
        NOVA_CHECK_FALSE(India::isValidUpi("ravi"));
        NOVA_CHECK_FALSE(India::isValidUpi("ravi@"));
        NOVA_CHECK_FALSE(India::isValidUpi("@okaxis"));
        NOVA_CHECK_FALSE(India::isValidUpi("r@okaxis"));       // naam bahut chhota
        NOVA_CHECK_FALSE(India::isValidUpi("ravi@@okaxis"));
        NOVA_CHECK_FALSE(India::isValidUpi("ravi kumar@okaxis"));
        NOVA_CHECK_FALSE(India::isValidUpi("ravi@ok@axis"));
        NOVA_CHECK_FALSE(India::isValidUpi(".ravi@okaxis"));
        NOVA_CHECK_FALSE(India::isValidUpi("ravi..kumar@okaxis"));
        NOVA_CHECK_FALSE(India::isValidUpi(""));

        NOVA_CHECK_STR_EQ(India::upiHandle("ravi@okaxis"), "okaxis");
        NOVA_CHECK_STR_EQ(India::upiHandle("ravi"), "");
    }

    // ============================================================
    //  Cron — parsing + matching (UTC)
    // ============================================================
    {
        const Cron every15 = Cron::parse("*/15 9-18 * * 1-5");
        NOVA_CHECK_TRUE(every15.isValid());
        NOVA_CHECK_STR_EQ(every15.expression(), "*/15 9-18 * * 1-5");

        // 2026-01-01 = Thursday; 10:15 UTC -> match, 10:30 -> nahi
        NOVA_CHECK_TRUE(every15.matches(kJan1_2026 + 10 * 3600 + 15 * 60));
        NOVA_CHECK_FALSE(every15.matches(kJan1_2026 + 10 * 3600 + 20 * 60));
        NOVA_CHECK_FALSE(every15.matches(kJan1_2026 + 8 * 3600 + 15 * 60));   // hour 8 allowed nahi
        NOVA_CHECK_TRUE(every15.matches(kJan1_2026 + 18 * 3600 + 45 * 60));
        NOVA_CHECK_FALSE(every15.matches(kJan1_2026 + 19 * 3600 + 0 * 60));
        // Saturday 2026-01-03 -> weekday restricted
        NOVA_CHECK_FALSE(every15.matches(kJan1_2026 + 2 * 86400 + 10 * 3600 + 15 * 60));

        // next(): 10:15 ke baad 10:30
        NOVA_CHECK_EQ(every15.next(kJan1_2026 + 10 * 3600 + 15 * 60), kJan1_2026 + 10 * 3600 + 30 * 60);
        // 10:20 ke baad bhi 10:30
        NOVA_CHECK_EQ(every15.next(kJan1_2026 + 10 * 3600 + 20 * 60), kJan1_2026 + 10 * 3600 + 30 * 60);
        // 10:15:30 (minute ke beech) ke baad 10:30 hi
        NOVA_CHECK_EQ(every15.next(kJan1_2026 + 10 * 3600 + 15 * 60 + 30), kJan1_2026 + 10 * 3600 + 30 * 60);
        // Friday 18:45 ke baad Monday 09:00
        const std::int64_t fridayLate = kJan1_2026 + 86400 + 18 * 3600 + 45 * 60;   // Fri 18:45
        NOVA_CHECK_EQ(every15.next(fridayLate), kJan1_2026 + 4 * 86400 + 9 * 3600);
    }
    {
        const Cron daily = Cron::parse("@daily");
        NOVA_CHECK_STR_EQ(daily.expression(), "0 0 * * *");
        NOVA_CHECK_TRUE(daily.matches(kJan1_2026));
        NOVA_CHECK_FALSE(daily.matches(kJan1_2026 + 60));
        NOVA_CHECK_EQ(daily.next(kJan1_2026 + 12 * 3600), kJan1_2026 + 86400);
        NOVA_CHECK_EQ(daily.next(kJan1_2026), kJan1_2026 + 86400);   // strictly after

        NOVA_CHECK_STR_EQ(Cron::parse("@hourly").expression(), "0 * * * *");
        NOVA_CHECK_STR_EQ(Cron::parse("@weekly").expression(), "0 0 * * 0");
        NOVA_CHECK_STR_EQ(Cron::parse("@monthly").expression(), "0 0 1 * *");
        NOVA_CHECK_STR_EQ(Cron::parse("@yearly").expression(), "0 0 1 1 *");
        NOVA_CHECK_STR_EQ(Cron::parse("@annually").expression(), "0 0 1 1 *");
        NOVA_CHECK_STR_EQ(Cron::parse("@midnight").expression(), "0 0 * * *");
        NOVA_CHECK_TRUE(Cron::parse("@hourly").matches(kJan1_2026 + 5 * 3600));
    }
    {
        // 29 Feb — leap year me hi
        const Cron leap = Cron::parse("0 0 29 2 *");
        NOVA_CHECK_TRUE(leap.matches(1835395200));                     // 2028-02-29 00:00 UTC
        NOVA_CHECK_FALSE(leap.matches(1835395200 + 60));
        NOVA_CHECK_EQ(leap.next(kJan1_2026), 1835395200);

        // kabhi chalega hi nahi (30 Feb) -> -1
        NOVA_CHECK_EQ(Cron::parse("0 0 30 2 *").next(kJan1_2026), -1);
    }
    {
        // weekday names + Sunday = 7
        const Cron sunday = Cron::parse("30 6 * * sun");
        NOVA_CHECK_TRUE(sunday.matches(kJan1_2026 + 3 * 86400 + 6 * 3600 + 30 * 60));   // 2026-01-04 = Sunday
        NOVA_CHECK_FALSE(sunday.matches(kJan1_2026 + 6 * 3600 + 30 * 60));              // Thursday
        NOVA_CHECK_STR_EQ(Cron::parse("30 6 * * 7").expression(), "30 6 * * 7");
        NOVA_CHECK_TRUE(Cron::parse("30 6 * * 7").matches(kJan1_2026 + 3 * 86400 + 6 * 3600 + 30 * 60));
        NOVA_CHECK_TRUE(Cron::parse("0 0 * JAN-MAR *").matches(kJan1_2026));
        NOVA_CHECK_FALSE(Cron::parse("0 0 * JAN-MAR *").matches(kJan1_2026 + 100 * 86400));   // April
    }
    {
        // list + step + dom/dow OR rule
        const Cron list = Cron::parse("5,35 2 * * *");
        NOVA_CHECK_TRUE(list.matches(kJan1_2026 + 2 * 3600 + 5 * 60));
        NOVA_CHECK_TRUE(list.matches(kJan1_2026 + 2 * 3600 + 35 * 60));
        NOVA_CHECK_FALSE(list.matches(kJan1_2026 + 2 * 3600 + 15 * 60));

        const Cron stepped = Cron::parse("5/15 * * * *");
        NOVA_CHECK_TRUE(stepped.matches(kJan1_2026 + 5 * 60));
        NOVA_CHECK_TRUE(stepped.matches(kJan1_2026 + 20 * 60));
        NOVA_CHECK_TRUE(stepped.matches(kJan1_2026 + 50 * 60));
        NOVA_CHECK_FALSE(stepped.matches(kJan1_2026 + 51 * 60));

        // 1 tarikh YA Monday — dono restricted
        const Cron either = Cron::parse("0 0 1 * 1");
        NOVA_CHECK_TRUE(either.matches(kJan1_2026));                       // 1 Jan (Thursday) — dom match
        NOVA_CHECK_TRUE(either.matches(kJan1_2026 + 4 * 86400));           // 5 Jan (Monday) — dow match
        NOVA_CHECK_FALSE(either.matches(kJan1_2026 + 86400));              // 2 Jan Friday — koi nahi
    }
    {
        // galat expressions
        Cron parsed;
        NOVA_CHECK_FALSE(Cron::tryParse("* * * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("60 * * * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("* 24 * * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("* * 32 * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("* * 0 * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("* * * 13 *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("* * * * 8", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("1-0 * * * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("*/0 * * * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("*/ * * * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("abc * * * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("@bogus", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("* * * * * *", parsed));
        NOVA_CHECK_FALSE(Cron::tryParse("1,,2 * * * *", parsed));

        NOVA_CHECK_THROWS(Cron::parse("nonsense"));
        NOVA_CHECK_TRUE(Cron::tryParse("0 12 * * 1-5", parsed));
        NOVA_CHECK_TRUE(parsed.isValid());
        NOVA_CHECK_TRUE(parsed.matches(kJan1_2026 + 12 * 3600));

        // default-constructed Cron kuch match nahi karta
        const Cron empty;
        NOVA_CHECK_FALSE(empty.isValid());
        NOVA_CHECK_FALSE(empty.matches(kJan1_2026));
        NOVA_CHECK_EQ(empty.next(kJan1_2026), -1);
    }
    {
        // weekdayOf / dayStart
        NOVA_CHECK_EQ(Cron::weekdayOf(kJan1_2026), 4);              // Thursday
        NOVA_CHECK_EQ(Cron::weekdayOf(kJan1_2026 + 2 * 86400), 6);  // Saturday
        NOVA_CHECK_EQ(Cron::weekdayOf(kJan1_2026 + 3 * 86400), 0);  // Sunday
        NOVA_CHECK_EQ(Cron::weekdayOf(kJan1_2026 + 4 * 86400), 1);  // Monday
        NOVA_CHECK_EQ(Cron::dayStart(kJan1_2026 + 50000), kJan1_2026);
        NOVA_CHECK_EQ(Cron::dayStart(kJan1_2026 - 1), kJan1_2026 - 86400);
    }

    // ============================================================
    //  Cron — business days
    // ============================================================
    {
        NOVA_CHECK_TRUE(Cron::isBusinessDay(kJan1_2026));               // Thursday
        NOVA_CHECK_TRUE(Cron::isBusinessDay(kJan1_2026 + 86400));       // Friday
        NOVA_CHECK_FALSE(Cron::isBusinessDay(kJan1_2026 + 2 * 86400));  // Saturday
        NOVA_CHECK_FALSE(Cron::isBusinessDay(kJan1_2026 + 3 * 86400));  // Sunday
        NOVA_CHECK_TRUE(Cron::isBusinessDay(kJan1_2026 + 4 * 86400));   // Monday

        // Friday 10:00 + 1 business day -> Monday 10:00
        const std::int64_t friday10 = kJan1_2026 + 86400 + 10 * 3600;
        NOVA_CHECK_EQ(Cron::addBusinessDays(friday10, 1), kJan1_2026 + 4 * 86400 + 10 * 3600);
        NOVA_CHECK_EQ(Cron::addBusinessDays(friday10, 0), friday10);
        // Monday 10:00 - 1 business day -> Friday 10:00
        NOVA_CHECK_EQ(Cron::addBusinessDays(kJan1_2026 + 4 * 86400 + 10 * 3600, -1), friday10);
        // Monday se 5 business days -> agla Monday
        NOVA_CHECK_EQ(Cron::addBusinessDays(kJan1_2026 + 4 * 86400, 5), kJan1_2026 + 11 * 86400);
        // Saturday se 1 business day -> Monday (time wahi)
        const std::int64_t saturday10 = kJan1_2026 + 2 * 86400 + 10 * 3600;
        NOVA_CHECK_EQ(Cron::addBusinessDays(saturday10, 1), kJan1_2026 + 4 * 86400 + 10 * 3600);
        NOVA_CHECK_EQ(Cron::nextBusinessDay(friday10), kJan1_2026 + 4 * 86400 + 10 * 3600);

        // holidays ke saath: Monday 5 Jan holiday hai
        const std::vector<std::int64_t> holidays = {kJan1_2026 + 4 * 86400};
        NOVA_CHECK_FALSE(Cron::isBusinessDay(kJan1_2026 + 4 * 86400, holidays));
        NOVA_CHECK_TRUE(Cron::isBusinessDay(kJan1_2026 + 86400, holidays));
        NOVA_CHECK_EQ(Cron::addBusinessDays(friday10, 1, holidays), kJan1_2026 + 5 * 86400 + 10 * 3600);

        // Monday se Friday tak -> Tue, Wed, Thu, Fri = 4
        NOVA_CHECK_EQ(Cron::businessDaysBetween(kJan1_2026 + 4 * 86400, kJan1_2026 + 8 * 86400), 4);
        NOVA_CHECK_EQ(Cron::businessDaysBetween(kJan1_2026, kJan1_2026), 0);
        NOVA_CHECK_EQ(Cron::businessDaysBetween(kJan1_2026 + 8 * 86400, kJan1_2026 + 4 * 86400), -4);
        // Thursday -> Monday: Fri + Mon = 2
        NOVA_CHECK_EQ(Cron::businessDaysBetween(kJan1_2026, kJan1_2026 + 4 * 86400), 2);
    }

    // ============================================================
    //  Geo — distance / bearing / midpoint / destination
    // ============================================================
    {
        const GeoPoint delhi(28.6139, 77.2090);
        const GeoPoint mumbai(19.0760, 72.8777);

        NOVA_CHECK_NEAR(Geo::distanceKm(delhi, mumbai), 1148.1, 1.0);
        NOVA_CHECK_NEAR(Geo::distanceMetres(delhi, mumbai), 1148096.5, 500.0);
        NOVA_CHECK_EQ(Geo::distanceMetres(delhi, delhi), 0.0);
        NOVA_CHECK_NEAR(Geo::distanceKm(delhi, GeoPoint(28.6139, 77.2190)), 0.98, 0.05);

        NOVA_CHECK_NEAR(Geo::bearingDeg(delhi, mumbai), 203.47, 0.5);
        NOVA_CHECK_NEAR(Geo::bearingDeg(delhi, GeoPoint(29.6139, 77.2090)), 0.0, 0.01);   // seedha uttar
        NOVA_CHECK_NEAR(Geo::bearingDeg(delhi, GeoPoint(28.6139, 78.2090)), 89.76, 0.2);  // lagbhag purab
        NOVA_CHECK_NEAR(Geo::bearingDeg(delhi, GeoPoint(27.6139, 77.2090)), 180.0, 0.01); // seedha dakshin

        const GeoPoint mid = Geo::midpoint(delhi, mumbai);
        const double half = Geo::distanceMetres(delhi, mumbai) / 2.0;
        NOVA_CHECK_NEAR(Geo::distanceMetres(delhi, mid), half, 2.0);
        NOVA_CHECK_NEAR(Geo::distanceMetres(mid, mumbai), half, 2.0);

        // destination: 1 km purab -> ~1 km dur
        const GeoPoint east = Geo::destination(delhi, 90.0, 1000.0);
        NOVA_CHECK_NEAR(Geo::distanceMetres(delhi, east), 1000.0, 0.5);
        NOVA_CHECK_NEAR(east.lon, 77.2090 + 0.0102, 0.001);
        NOVA_CHECK_NEAR(east.lat, delhi.lat, 1e-5);
        const GeoPoint north = Geo::destination(delhi, 0.0, 5000.0);
        NOVA_CHECK_NEAR(Geo::distanceMetres(delhi, north), 5000.0, 0.5);
        NOVA_CHECK_NEAR(north.lon, delhi.lon, 1e-5);
        NOVA_CHECK_NEAR(north.lat, delhi.lat + 0.0449, 0.001);
    }

    // ============================================================
    //  Geo — bounding box
    // ============================================================
    {
        const GeoPoint centre(19.0760, 72.8777);   // Mumbai
        const Geo::BoundingBox box = Geo::boundingBox(centre, 5000.0);
        NOVA_CHECK_TRUE(box.contains(centre));
        NOVA_CHECK_TRUE(box.minLat < centre.lat);
        NOVA_CHECK_TRUE(box.maxLat > centre.lat);
        NOVA_CHECK_TRUE(box.minLon < centre.lon);
        NOVA_CHECK_TRUE(box.maxLon > centre.lon);
        NOVA_CHECK_TRUE(box.contains(Geo::destination(centre, 0.0, 4000.0)));
        NOVA_CHECK_TRUE(box.contains(Geo::destination(centre, 90.0, 4000.0)));
        NOVA_CHECK_TRUE(box.contains(Geo::destination(centre, 180.0, 4000.0)));
        NOVA_CHECK_TRUE(box.contains(Geo::destination(centre, 270.0, 4000.0)));
        NOVA_CHECK_FALSE(box.contains(Geo::destination(centre, 0.0, 6000.0)));
        NOVA_CHECK_FALSE(box.contains(GeoPoint(28.6139, 77.2090)));

        // radius 0 -> sirf centre
        const Geo::BoundingBox tiny = Geo::boundingBox(centre, 0.0);
        NOVA_CHECK_TRUE(tiny.contains(centre));
        NOVA_CHECK_FALSE(tiny.contains(GeoPoint(19.1, 72.8777)));
    }

    // ============================================================
    //  Geo — geohash
    // ============================================================
    {
        // well-known reference value
        NOVA_CHECK_STR_EQ(Geo::geohashEncode(GeoPoint(57.64911, 10.40744), 11), "u4pruydqqvj");
        NOVA_CHECK_STR_EQ(Geo::geohashEncode(GeoPoint(28.6139, 77.2090), 7), "ttnfucj");
        NOVA_CHECK_STR_EQ(Geo::geohashEncode(GeoPoint(19.0760, 72.8777), 9), "te7ud2evv");
        NOVA_CHECK_EQ(Geo::geohashEncode(GeoPoint(28.6139, 77.2090), 12).size(), 12u);
        NOVA_CHECK_EQ(Geo::geohashEncode(GeoPoint(28.6139, 77.2090), 0).size(), 9u);   // default 9
        NOVA_CHECK_EQ(Geo::geohashEncode(GeoPoint(28.6139, 77.2090), 99).size(), 12u);  // max 12

        const GeoPoint point(28.6139, 77.2090);
        const std::string hash = Geo::geohashEncode(point, 9);
        const GeoPoint back = Geo::geohashDecode(hash);
        NOVA_CHECK_NEAR(back.lat, point.lat, 0.001);
        NOVA_CHECK_NEAR(back.lon, point.lon, 0.001);
        NOVA_CHECK_NEAR(Geo::geohashCentre(hash).lat, back.lat, 1e-12);

        // har precision par round trip
        for (int precision = 1; precision <= 10; ++precision) {
            const GeoPoint decoded = Geo::geohashDecode(Geo::geohashEncode(point, precision));
            const int latBits = (5 * precision) / 2;
            const double cellHeight = 180.0 / static_cast<double>(1 << latBits);
            NOVA_CHECK_NEAR(decoded.lat, point.lat, cellHeight);
        }

        GeoPoint decoded;
        NOVA_CHECK_FALSE(Geo::tryGeohashDecode("", decoded));
        NOVA_CHECK_FALSE(Geo::tryGeohashDecode("abc!", decoded));   // '!' base32 me nahi
        NOVA_CHECK_FALSE(Geo::tryGeohashDecode("ttnfu a", decoded));
        NOVA_CHECK_TRUE(Geo::tryGeohashDecode("TTNFUCJ", decoded));  // uppercase bhi chalega
        NOVA_CHECK_THROWS(Geo::geohashDecode("abc!"));

        // neighbours: 8, sab alag, aur sab ek cell ke andar
        const std::string centreHash = "ttnfucj";
        const std::vector<std::string> neighbours = Geo::geohashNeighbours(centreHash);
        NOVA_CHECK_EQ(neighbours.size(), 8u);
        const GeoPoint centrePoint = Geo::geohashDecode(centreHash);
        bool allDistinct = true;
        bool allNear = true;
        for (std::size_t i = 0; i < neighbours.size(); ++i) {
            if (neighbours[i] == centreHash) {
                allDistinct = false;
            }
            for (std::size_t j = i + 1; j < neighbours.size(); ++j) {
                if (neighbours[i] == neighbours[j]) {
                    allDistinct = false;
                }
            }
            if (Geo::distanceMetres(centrePoint, Geo::geohashDecode(neighbours[i])) > 3000.0) {
                allNear = false;
            }
        }
        NOVA_CHECK_TRUE(allDistinct);
        NOVA_CHECK_TRUE(allNear);
        NOVA_CHECK_EQ(Geo::geohashNeighbours("").size(), 0u);
        NOVA_CHECK_EQ(Geo::geohashNeighbours("abc!").size(), 0u);
    }

    // ============================================================
    //  Geo — point in polygon + nearby
    // ============================================================
    {
        const std::vector<GeoPoint> square = {GeoPoint(0.0, 0.0), GeoPoint(0.0, 10.0),
                                              GeoPoint(10.0, 10.0), GeoPoint(10.0, 0.0)};
        NOVA_CHECK_TRUE(Geo::pointInPolygon(GeoPoint(5.0, 5.0), square));
        NOVA_CHECK_TRUE(Geo::pointInPolygon(GeoPoint(0.1, 0.1), square));
        NOVA_CHECK_FALSE(Geo::pointInPolygon(GeoPoint(15.0, 5.0), square));
        NOVA_CHECK_FALSE(Geo::pointInPolygon(GeoPoint(5.0, -1.0), square));
        NOVA_CHECK_FALSE(Geo::pointInPolygon(GeoPoint(-1.0, 5.0), square));
        NOVA_CHECK_FALSE(Geo::pointInPolygon(GeoPoint(5.0, 11.0), square));

        // triangle
        const std::vector<GeoPoint> triangle = {GeoPoint(0.0, 0.0), GeoPoint(0.0, 4.0), GeoPoint(4.0, 0.0)};
        NOVA_CHECK_TRUE(Geo::pointInPolygon(GeoPoint(1.0, 1.0), triangle));
        NOVA_CHECK_FALSE(Geo::pointInPolygon(GeoPoint(3.0, 3.0), triangle));

        // 2 point wala "polygon" -> hamesha false
        const std::vector<GeoPoint> line = {GeoPoint(0.0, 0.0), GeoPoint(1.0, 1.0)};
        NOVA_CHECK_FALSE(Geo::pointInPolygon(GeoPoint(0.5, 0.5), line));
        NOVA_CHECK_FALSE(Geo::pointInPolygon(GeoPoint(0.5, 0.5), std::vector<GeoPoint>()));
    }
    {
        const GeoPoint origin(28.6139, 77.2090);   // Delhi
        std::vector<GeoPoint> shops;
        shops.push_back(Geo::destination(origin, 90.0, 2000.0));    // index 0 — 2 km
        shops.push_back(Geo::destination(origin, 0.0, 500.0));      // index 1 — 0.5 km
        shops.push_back(Geo::destination(origin, 180.0, 8000.0));   // index 2 — 8 km
        shops.push_back(origin);                                    // index 3 — 0 m

        const std::vector<Geo::Nearby> all = Geo::nearby(origin, shops);
        NOVA_CHECK_EQ(all.size(), 4u);
        NOVA_CHECK_EQ(all[0].index, 3u);
        NOVA_CHECK_EQ(all[1].index, 1u);
        NOVA_CHECK_EQ(all[2].index, 0u);
        NOVA_CHECK_EQ(all[3].index, 2u);
        NOVA_CHECK_EQ(all[0].distanceMetres, 0.0);
        NOVA_CHECK_TRUE(all[1].distanceMetres < all[2].distanceMetres);
        NOVA_CHECK_TRUE(all[2].distanceMetres < all[3].distanceMetres);
        NOVA_CHECK_NEAR(all[1].distanceMetres, 500.0, 1.0);
        NOVA_CHECK_NEAR(all[2].distanceMetres, 2000.0, 1.0);

        // radius filter
        const std::vector<Geo::Nearby> near = Geo::nearby(origin, shops, 3000.0);
        NOVA_CHECK_EQ(near.size(), 3u);   // 0 m, 0.5 km, 2 km
        // limit
        const std::vector<Geo::Nearby> top2 = Geo::nearby(origin, shops, 0.0, 2);
        NOVA_CHECK_EQ(top2.size(), 2u);
        NOVA_CHECK_EQ(top2[0].index, 3u);
        NOVA_CHECK_EQ(top2[1].index, 1u);
        // koi point nahi
        NOVA_CHECK_EQ(Geo::nearby(origin, std::vector<GeoPoint>(), 1000.0).size(), 0u);
        NOVA_CHECK_EQ(Geo::nearby(origin, shops, 1.0).size(), 1u);   // sirf origin
    }

NOVA_TEST_END();
