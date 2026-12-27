#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nova/Uuid.hpp>

namespace nova {

// ============================================================
//  nova::Random — random numbers, OS entropy aur helpers
//
//  Usage:
//      nova::Random rng;                       // OS entropy se seed
//      rng.next();                             // 64 random bits
//      rng.nextInt(1, 6);                      // 1..6 (dono taraf, unbiased)
//      rng.nextDouble();                       // [0, 1)
//      rng.chance(0.25);                       // 25% chance -> true
//      rng.bytes(16);                          // 16 random bytes
//      rng.hex(16);                            // 32 hex chars
//      rng.token(32);                          // 32 alphanumeric chars
//      rng.choice(names);                      // vector se ek random item
//      rng.shuffle(deck);                      // vector ko in-place shuffle
//      rng.sample(deck, 5);                    // 5 alag-alag random items
//      rng.uuid();                             // random UUID v4
//
//      nova::Random::secureBytes(32);          // seed / key ke liye direct CSPRNG
//      nova::Random::shared();                 // ek process-wide shared rng
//
//  Random object apna mt19937_64 engine rakhta hai (fast). Uska seed OS ke
//  CSPRNG se aata hai (/dev/urandom / BCryptGenRandom), isliye predict nahi
//  ho sakta. Seed dena ho (test / game replay) to `Random(12345)` use karo.
//  Key / nonce / token jaisa cheez chahiye to `Random::secureBytes()` lo —
//  wo seed ke bina, seedha OS se aata hai.
// ============================================================
class Random {
private:
    std::mt19937_64 engine_;

    std::uint64_t nextBounded(std::uint64_t bound);   // [0, bound) — bias ke bina

public:
    Random();                                     // OS entropy se seed
    explicit Random(std::uint64_t seed);          // deterministic (test / replay)

    void seed(std::uint64_t value);
    void reseed();                                // phir se OS entropy

    // ---- raw bits ----
    std::uint64_t next();                         // 64 random bits
    std::uint32_t next32();                       // 32 random bits
    std::uint8_t nextByte();
    bool nextBool();                              // 50/50
    bool chance(double probability);              // 0.0 -> never, 1.0 -> always

    // ---- numbers ----
    std::int64_t nextInt(std::int64_t min, std::int64_t max);   // min..max, dono included
    std::int64_t nextIntBelow(std::int64_t bound);              // 0..bound-1
    double nextDouble();                          // [0, 1)
    float nextFloat();                            // [0, 1)
    double uniform(double min, double max);       // [min, max)

    // ---- bytes / strings ----
    void fill(void* buffer, std::size_t count);
    std::vector<std::uint8_t> bytes(std::size_t count);
    std::string hex(std::size_t byteCount);       // 2*byteCount lowercase hex chars
    std::string token(std::size_t length, std::string_view alphabet = defaultAlphabet());
    std::string digits(std::size_t length);       // "0"-"9" (OTP)
    std::string alphanumeric(std::size_t length);

    Uuid uuid();                                  // UUID v4

    // ---- containers ----
    template <typename Container>
    typename Container::value_type choice(const Container& items);

    template <typename Container>
    void shuffle(Container& items);

    template <typename Container>
    std::vector<typename Container::value_type> sample(const Container& items, std::size_t count);

    // ---- static helpers ----
    static std::string_view defaultAlphabet();               // A-Z a-z 0-9
    static std::vector<std::uint8_t> secureBytes(std::size_t count);   // seedha OS CSPRNG
    static void secureFill(void* buffer, std::size_t count);
    static Random& shared();                                 // process-wide instance
};

// ============================================================
//  template methods (header me hi rehte hain)
// ============================================================

template <typename Container>
typename Container::value_type Random::choice(const Container& items)
{
    const std::size_t count = items.size();
    if (count == 0) throw std::out_of_range("Random::choice: container is empty");
    return items[static_cast<std::size_t>(nextBounded(count))];
}

template <typename Container>
void Random::shuffle(Container& items)
{
    // Fisher-Yates: har index ko baaki me se ek random index se swap karo
    const std::size_t count = items.size();
    if (count < 2) return;
    for (std::size_t i = count - 1; i > 0; --i) {
        const std::size_t j = static_cast<std::size_t>(nextBounded(i + 1));
        if (i != j) std::swap(items[i], items[j]);
    }
}

template <typename Container>
std::vector<typename Container::value_type> Random::sample(const Container& items, std::size_t count)
{
    const std::size_t total = items.size();
    if (count > total) throw std::out_of_range("Random::sample: count > container size");

    // index list par partial Fisher-Yates -> items me duplicate ho to bhi
    // indices alag rehte hain, isliye "5 alag picks" ka matlab wahi rehta hai.
    std::vector<std::size_t> indices(total);
    for (std::size_t i = 0; i < total; ++i) indices[i] = i;

    std::vector<typename Container::value_type> picked;
    picked.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t j = i + static_cast<std::size_t>(nextBounded(total - i));
        std::swap(indices[i], indices[j]);
        picked.push_back(items[indices[i]]);
    }
    return picked;
}

} // namespace nova
