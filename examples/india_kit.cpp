// ============================================================
//  india_kit.cpp — Money + India validators + Cron + Geo ka chhota demo
//
//  Build (repo root se):
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_india_kit
//      ./build/example_india_kit
// ============================================================

#include <nova/Captcha.hpp>
#include <nova/Cron.hpp>
#include <nova/Random.hpp>
#include <nova/Geo.hpp>
#include <nova/India.hpp>
#include <nova/Money.hpp>

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

void printMoneyDemo()
{
    using nova::Money;
    using nova::NumberFormat;

    std::cout << "== Money ==\n";

    const Money rate = Money::fromRupees(2499, 00);
    const Money::GstBreakup gst = Money::gstBreakup(rate, 18.0);
    std::cout << "total    : " << rate.toString() << "\n";
    std::cout << "base     : " << gst.base.toString() << "\n";
    std::cout << "gst 18%  : " << gst.gst.toString() << "\n";
    std::cout << "words    : " << rate.toWords() << "\n";

    const Money parsed = Money::parse("\xE2\x82\xB9" "1,23,456.78");   // ₹1,23,456.78
    std::cout << "parsed   : " << parsed.formatPlain() << "  (paise " << parsed.paise() << ")\n";
    std::cout << "western  : " << parsed.formatWestern() << "\n";
    std::cout << "discount : " << (parsed * 3 / 4).formatPlain() << "  (25% off)\n";
    std::cout << "round    : " << parsed.roundToRupee().formatPlain() << "\n";

    std::cout << "indian   : " << NumberFormat::indian(12345678) << "\n";
    std::cout << "compact  : " << NumberFormat::compactIndian(34000000) << "\n";
    std::cout << "ordinal  : " << NumberFormat::ordinal(21) << "\n\n";
}

void printIndiaDemo()
{
    using nova::India;

    std::cout << "== India validators ==\n";

    struct Sample {
        const char* label;
        const char* value;
        bool ok;
        std::string reason;
    };

    const Sample samples[] = {
            {"PIN", "110001", India::isValidPin("110001"), India::checkPin("110001").reason},
            {"PIN (galat)", "011001", India::isValidPin("011001"), India::checkPin("011001").reason},
            {"GSTIN", "27AAPFU0939F1ZV", India::isValidGstin("27AAPFU0939F1ZV"),
             India::checkGstin("27AAPFU0939F1ZV").reason},
            {"GSTIN (galat)", "27AAPFU0939F1ZX", India::isValidGstin("27AAPFU0939F1ZX"),
             India::checkGstin("27AAPFU0939F1ZX").reason},
            {"PAN", "AAPFU0939F", India::isValidPan("AAPFU0939F"), India::checkPan("AAPFU0939F").reason},
            {"IFSC", "HDFC0001234", India::isValidIfsc("HDFC0001234"),
             India::checkIfsc("HDFC0001234").reason},
            {"Aadhaar", "234123412346", India::isValidAadhaar("234123412346"),
             India::checkAadhaar("234123412346").reason},
            {"Aadhaar (galat)", "234123412345", India::isValidAadhaar("234123412345"),
             India::checkAadhaar("234123412345").reason},
            {"Mobile", "+91 98765 43210", India::isValidMobile("+91 98765 43210"),
             India::checkMobile("+91 98765 43210").reason},
            {"Vehicle", "MH12AB1234", India::isValidVehicle("MH12AB1234"),
             India::checkVehicle("MH12AB1234").reason},
            {"UPI", "ravi@okaxis", India::isValidUpi("ravi@okaxis"), India::checkUpi("ravi@okaxis").reason},
    };

    for (const Sample& sample : samples) {
        std::cout << (sample.ok ? "  [ok] " : "  [--] ") << sample.label << " = " << sample.value;
        if (!sample.ok) {
            std::cout << "  -> " << sample.reason;
        }
        std::cout << "\n";
    }

    std::cout << "GSTIN state : " << India::stateNameFromGstCode("27") << "\n";
    std::cout << "PAN type    : " << India::panTypeName('P') << "\n";
    std::cout << "masked      : " << India::maskAadhaar("234123412346") << "\n\n";
}

void printCronDemo()
{
    using nova::Cron;

    std::cout << "== Cron ==\n";

    const Cron working = Cron::parse("*/15 9-18 * * 1-5");
    const std::int64_t jan1 = 1767225600;   // 2026-01-01 00:00:00 UTC (Thursday)
    std::cout << "expression  : " << working.expression() << "\n";
    std::cout << "matches 10:15 -> " << (working.matches(jan1 + 10 * 3600 + 15 * 60) ? "yes" : "no") << "\n";
    std::cout << "matches 10:20 -> " << (working.matches(jan1 + 10 * 3600 + 20 * 60) ? "yes" : "no") << "\n";

    const std::int64_t nextRun = working.next(jan1 + 10 * 3600 + 15 * 60);
    std::cout << "next after 10:15 -> offset " << (nextRun - jan1) << " s from Jan 1\n";
    std::cout << "@daily      : " << Cron::parse("@daily").expression() << "\n";

    std::cout << "Jan 1 business day? " << (Cron::isBusinessDay(jan1) ? "yes" : "no") << "\n";
    std::cout << "Jan 3 (Sat)        ? " << (Cron::isBusinessDay(jan1 + 2 * 86400) ? "yes" : "no") << "\n";
    std::cout << "Friday + 1 bd      -> offset " << (Cron::addBusinessDays(jan1 + 86400, 1) - jan1)
              << " s from Jan 1 (Monday)\n";
    std::cout << "business days Jan5..Jan9 : "
              << Cron::businessDaysBetween(jan1 + 4 * 86400, jan1 + 8 * 86400) << "\n\n";
}

void printGeoDemo()
{
    using nova::Geo;
    using nova::GeoPoint;

    std::cout << "== Geo ==\n";

    const GeoPoint delhi(28.6139, 77.2090);
    const GeoPoint mumbai(19.0760, 72.8777);
    std::cout << "Delhi -> Mumbai : " << Geo::distanceKm(delhi, mumbai) << " km, bearing "
              << Geo::bearingDeg(delhi, mumbai) << " deg\n";

    const GeoPoint mid = Geo::midpoint(delhi, mumbai);
    std::cout << "midpoint        : " << mid.lat << ", " << mid.lon << "\n";

    const Geo::BoundingBox box = Geo::boundingBox(delhi, 5000.0);
    std::cout << "5 km box        : lat " << box.minLat << " .. " << box.maxLat << "\n";

    const std::string hash = Geo::geohashEncode(delhi, 7);
    const GeoPoint back = Geo::geohashDecode(hash);
    std::cout << "geohash         : " << hash << " -> " << back.lat << ", " << back.lon << "\n";
    std::cout << "neighbours      : ";
    for (const std::string& neighbour : Geo::geohashNeighbours(hash)) {
        std::cout << neighbour << " ";
    }
    std::cout << "\n";

    // Delhi ke aas-paas 3 dukaan
    std::vector<GeoPoint> shops;
    shops.push_back(Geo::destination(delhi, 90.0, 2000.0));
    shops.push_back(Geo::destination(delhi, 0.0, 500.0));
    shops.push_back(Geo::destination(delhi, 180.0, 8000.0));

    std::cout << "nearby (3 km)   :\n";
    const std::vector<Geo::Nearby> near = Geo::nearby(delhi, shops, 3000.0);
    for (const Geo::Nearby& item : near) {
        std::cout << "  shop #" << item.index << " -> " << item.distanceMetres << " m\n";
    }

    const std::vector<GeoPoint> zone = {GeoPoint(28.4, 76.9), GeoPoint(28.4, 77.5), GeoPoint(28.9, 77.5),
                                        GeoPoint(28.9, 76.9)};
    std::cout << "Delhi zone me?  : " << (Geo::pointInPolygon(delhi, zone) ? "yes" : "no") << "\n\n";
}

void printCaptchaDemo()
{
    std::cout << "== Captcha ==\n";

    const std::string secret = "demo-secret";
    nova::Random rng(2026);
    const nova::Captcha::Challenge challenge = nova::Captcha::generateArithmetic(secret, 300, 0, &rng);

    std::cout << "question  : " << challenge.question << "\n";
    std::cout << "token     : " << challenge.token.substr(0, 40) << "...\n";
    std::cout << "answer    : " << challenge.answer << " (sirf demo ke liye)\n";
    std::cout << "verify ok : " << (nova::Captcha::verify(challenge.answer, challenge.token, secret) ? "yes" : "no")
              << "\n";
    std::cout << "verify bad: " << (nova::Captcha::verify("0", challenge.token, secret) ? "yes" : "no") << "\n";
}

} // namespace

int main()
{
    printMoneyDemo();
    printIndiaDemo();
    printCronDemo();
    printGeoDemo();
    printCaptchaDemo();
    return 0;
}
