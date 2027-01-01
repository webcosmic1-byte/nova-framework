#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::BloomFilter — "shayad hai" wala probabilistic set
//
//      nova::BloomFilter bf(1000, 0.01);   // 1000 items, 1% false positive
//      bf.add("namaste");
//      bf.mayContain("namaste");           // true (hamesha)
//      bf.mayContain("kuch aur");          // false ya galti se true
//
//  Kabhi false-negative nahi deta; false-positive ho sakta hai.
//  Do hash (h1, h2) se k hashes nikale jate hain: h1 + i*h2 (double hashing).
// ============================================================
class BloomFilter {
public:
    // expectedItems + falsePositiveRate se m (bits) aur k (hashes) nikalte hain
    explicit BloomFilter(std::size_t expectedItems = 1024, double falsePositiveRate = 0.01);

    // seedha size/hash count chahiye to
    static BloomFilter withSize(std::size_t bitCount, std::size_t hashCount);

    void add(const std::string& key);
    bool mayContain(const std::string& key) const;

    void clear();

    std::size_t bitCount() const { return bitCount_; }
    std::size_t hashCount() const { return hashCount_; }
    std::size_t byteSize() const { return bits_.size(); }
    std::size_t setBits() const { return setBits_; }
    // kitni baar add() chala (unique count nahi — approximate)
    std::size_t inserted() const { return inserted_; }

    // abhi tak kitne items add hue, us hisaab se andaza (formula: (1-e^(-kn/m))^k)
    double estimatedFalsePositiveRate() const;

    // 64-bit FNV-1a — public kyunki tests aur dusre modules bhi use karte hain
    static std::uint64_t fnv1a(const std::string& text);

private:
    void addHashes(std::uint64_t h1, std::uint64_t h2);
    bool testHashes(std::uint64_t h1, std::uint64_t h2) const;

    std::vector<std::uint8_t> bits_;
    std::size_t bitCount_ = 0;
    std::size_t hashCount_ = 1;
    std::size_t setBits_ = 0;
    std::size_t inserted_ = 0;
};

} // namespace nova
