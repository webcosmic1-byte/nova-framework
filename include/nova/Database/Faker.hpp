#pragma once

// ============================================================
//  nova::Faker — chhota fake-data helper (seedable)
//
//      nova::Faker f(42);                       // seed -> deterministic
//      f.word();                                // "samay"
//      f.sentence(5);                           // "namaste nadi rang ..."
//      f.paragraph(3);
//      f.firstName();  f.lastName();  f.name(); // "Ram" / "Verma"
//      f.email();                               // "ram.verma12@example.com"
//      f.phone();                               // "+91-98xxxxxxx"
//      f.integer(18, 60);                       // 18..60 (dono taraf)
//      f.decimal(10.0, 99.0, 2);                // 2 decimal tak
//      f.boolean();  f.chance(0.25);
//      f.pick(names);                           // vector se ek item
//      f.date(30);                              // aaj se 30 din pehle tak
//      f.dateTime(30);                          // "YYYY-MM-DD HH:MM:SS"
//      f.uuid();                                // UUID v4
//
//  Sab kuch ek hi engine (nova::Random) se aata hai — `seed(42)` ke baad
//  wahi sequence dobara milta hai, isliye tests deterministic rehte hain.
//  Kabhi rand() / srand() use nahi hota.
// ============================================================

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nova/Database/DbError.hpp>
#include <nova/Random.hpp>

namespace nova {

class Faker {
public:
    Faker();                                   // OS entropy se seed
    explicit Faker(std::uint64_t seed);        // deterministic

    // ---- seed ----
    void seed(std::uint64_t value);
    Random& random() { return rng_; }
    const Random& random() const { return rng_; }

    // ---- text ----
    std::string word();
    std::string words(std::size_t count);
    std::string sentence(std::size_t wordCount = 6);
    std::string paragraph(std::size_t sentenceCount = 4);

    // ---- log (naam) ----
    std::string firstName();
    std::string lastName();
    std::string name();                        // "Ram Verma"
    std::string username();
    std::string email();                       // "ram.verma12@example.com"
    std::string phone();                       // "+91-98xxxxxxx"
    std::string digits(std::size_t count);     // "0"-"9" se

    // ---- numbers ----
    long long integer(long long min, long long max);        // dono taraf included
    double decimal(double min, double max, int precision = 2);
    bool boolean();
    bool chance(double probability);

    // ---- ek list se ek item (khaali list -> DbError) ----
    template <typename T>
    const T& pick(const std::vector<T>& items)
    {
        if (items.empty()) {
            throw DbError("Faker::pick: list khaali hai");
        }
        return items[static_cast<std::size_t>(rng_.nextIntBelow(static_cast<std::int64_t>(items.size())))];
    }

    // ---- dates (aaj se `daysBack` din piche tak) ----
    std::string date(int daysBack = 365);          // "YYYY-MM-DD"
    std::string dateTime(int daysBack = 365);      // "YYYY-MM-DD HH:MM:SS"

    std::string uuid();                            // UUID v4

    // ---- word pools (doc / test ke liye public) ----
    static const std::vector<std::string>& wordPool();
    static const std::vector<std::string>& firstNames();
    static const std::vector<std::string>& lastNames();

private:
    Random rng_;
};

} // namespace nova
