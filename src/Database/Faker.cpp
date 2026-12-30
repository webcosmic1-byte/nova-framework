// ============================================================
//  Faker.cpp — nova::Faker ka implementation
//
//  Sab kuch ek hi nova::Random engine se: seed do to sequence repeat hota hai.
//  Koi global state nahi, koi rand()/srand() nahi.
// ============================================================

#include <nova/Database/Faker.hpp>

#include <cmath>
#include <cstdio>
#include <ctime>

namespace nova {

namespace {

std::string formatTime(std::time_t when, const char* format)
{
    std::tm parts{};
#ifdef _WIN32
    localtime_s(&parts, &when);
#else
    localtime_r(&when, &parts);
#endif
    char buffer[32] = {0};
    std::strftime(buffer, sizeof(buffer), format, &parts);
    return std::string(buffer);
}

std::string toLower(std::string text)
{
    for (char& ch : text) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return text;
}

}  // namespace

// ---- word pools ----------------------------------------------------------

const std::vector<std::string>& Faker::wordPool()
{
    static const std::vector<std::string> words = {
        "samay",   "nadi",   "pahaad", "chand",  "suraj",  "rang",    "khush", "chhota",
        "bada",    "tez",    "dheema", "gehra",  "halka",  "naya",    "purana", "mitti",
        "aakash",  "haveli", "safar",  "raasta", "kitab",  "kaagaz",  "kalam",  "dariya",
        "baadal",  "bijli",  "megh",   "phool",  "patta",  "jad",     "dhaara", "paani",
        "sitar",   "taara",  "kirna",  "dhoop",  "chhaya", "mausam",  "hawa",   "dharti"};
    return words;
}

const std::vector<std::string>& Faker::firstNames()
{
    static const std::vector<std::string> names = {
        "Ram",    "Sita",   "Arjun", "Meera",  "Kabir",  "Anaya",  "Vikram", "Nisha",
        "Rohit",  "Priya",  "Aman",  "Kiran",  "Dev",    "Tara",   "Ishan",  "Riya",
        "Manav",  "Zoya",   "Neeraj", "Lata",  "Sameer", "Pooja",  "Harsh",  "Diya"};
    return names;
}

const std::vector<std::string>& Faker::lastNames()
{
    static const std::vector<std::string> names = {
        "Verma",   "Sharma", "Patel",  "Iyer",    "Nair",   "Singh",   "Gupta",  "Rao",
        "Mehta",   "Joshi",  "Kulkarni", "Reddy", "Bose",   "Chauhan", "Yadav",  "Pillai",
        "Desai",   "Malik",  "Shah",   "Naidu"};
    return names;
}

// ---- seed ---------------------------------------------------------------

Faker::Faker() : rng_() {}

Faker::Faker(std::uint64_t seed) : rng_(seed) {}

void Faker::seed(std::uint64_t value)
{
    rng_.seed(value);
}

// ---- text ---------------------------------------------------------------

std::string Faker::word()
{
    return pick(wordPool());
}

std::string Faker::words(std::size_t count)
{
    std::string out;
    for (std::size_t i = 0; i < count; ++i) {
        if (i != 0) {
            out += ' ';
        }
        out += word();
    }
    return out;
}

std::string Faker::sentence(std::size_t wordCount)
{
    std::size_t total = wordCount == 0 ? 1 : wordCount;
    std::string out = words(total);
    if (!out.empty()) {
        out[0] = static_cast<char>(out[0] - 'a' + 'A');
    }
    out += '.';
    return out;
}

std::string Faker::paragraph(std::size_t sentenceCount)
{
    std::size_t total = sentenceCount == 0 ? 1 : sentenceCount;
    std::string out;
    for (std::size_t i = 0; i < total; ++i) {
        if (i != 0) {
            out += ' ';
        }
        out += sentence(static_cast<std::size_t>(rng_.nextInt(4, 9)));
    }
    return out;
}

// ---- log (naam) ---------------------------------------------------------

std::string Faker::firstName()
{
    return pick(firstNames());
}

std::string Faker::lastName()
{
    return pick(lastNames());
}

std::string Faker::name()
{
    return firstName() + " " + lastName();
}

std::string Faker::username()
{
    std::string user = toLower(firstName()) + "." + toLower(lastName());
    user += std::to_string(rng_.nextInt(1, 99));
    return user;
}

std::string Faker::email()
{
    std::string mail = toLower(firstName()) + "." + toLower(lastName());
    mail += std::to_string(rng_.nextInt(1, 999));
    mail += "@example.com";
    return mail;
}

std::string Faker::digits(std::size_t count)
{
    return rng_.digits(count);
}

std::string Faker::phone()
{
    static const char* firstDigit = "789";
    std::string out = "+91-";
    out += firstDigit[static_cast<std::size_t>(rng_.nextIntBelow(3))];
    out += rng_.digits(9);
    return out;
}

// ---- numbers ------------------------------------------------------------

long long Faker::integer(long long min, long long max)
{
    if (min > max) {
        long long tmp = min;
        min = max;
        max = tmp;
    }
    return rng_.nextInt(min, max);
}

double Faker::decimal(double min, double max, int precision)
{
    if (precision < 0) {
        precision = 0;
    }
    if (precision > 9) {
        precision = 9;
    }
    if (min > max) {
        double tmp = min;
        min = max;
        max = tmp;
    }
    const double scale = std::pow(10.0, precision);
    const long long low = static_cast<long long>(std::llround(min * scale));
    const long long high = static_cast<long long>(std::llround(max * scale));
    if (low >= high) {
        return static_cast<double>(low) / scale;
    }
    return static_cast<double>(rng_.nextInt(low, high)) / scale;
}

bool Faker::boolean()
{
    return rng_.nextBool();
}

bool Faker::chance(double probability)
{
    return rng_.chance(probability);
}

// ---- dates --------------------------------------------------------------

std::string Faker::date(int daysBack)
{
    const long long span = daysBack > 0 ? daysBack : 0;
    const long long offset = span == 0 ? 0 : rng_.nextIntBelow(span + 1);
    const std::time_t now = std::time(nullptr);
    return formatTime(now - static_cast<std::time_t>(offset * 86400), "%Y-%m-%d");
}

std::string Faker::dateTime(int daysBack)
{
    const long long span = daysBack > 0 ? daysBack : 0;
    const long long offset = span == 0 ? 0 : rng_.nextIntBelow(span + 1);
    const long long seconds = rng_.nextInt(0, 86399);
    // seconds ko JODNA nahi, GHATANA hai — warna "aaj se piche" ki jagah
    // future ka timestamp aa jaata (offset == 0 par to hamesha).
    long long back = offset * 86400 + seconds;
    const long long maxBack = span * 86400;
    if (back > maxBack) back = maxBack;
    const std::time_t now = std::time(nullptr);
    return formatTime(now - static_cast<std::time_t>(back), "%Y-%m-%d %H:%M:%S");
}

std::string Faker::uuid()
{
    // Random::uuid() OS CSPRNG se aata hai (seedable nahi), isliye yahan
    // wahi engine (rng_) use karte hain — tabhi seed ke saath repeat hota hai.
    static const char* hex = "0123456789abcdef";
    std::uint64_t hi = rng_.next();
    std::uint64_t lo = rng_.next();
    unsigned char bytes[16] = {0};
    for (int i = 0; i < 8; ++i) {
        bytes[i] = static_cast<unsigned char>((hi >> (8 * i)) & 0xFFu);
        bytes[8 + i] = static_cast<unsigned char>((lo >> (8 * i)) & 0xFFu);
    }
    bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0Fu) | 0x40u);   // version 4
    bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3Fu) | 0x80u);   // variant RFC 4122

    std::string out;
    out.reserve(36);
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) {
            out += '-';
        }
        out += hex[(bytes[i] >> 4) & 0x0Fu];
        out += hex[bytes[i] & 0x0Fu];
    }
    return out;
}

} // namespace nova
