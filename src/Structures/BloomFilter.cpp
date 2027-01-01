#include <nova/Structures/BloomFilter.hpp>

#include <cmath>

namespace nova {

namespace {

// splitmix64 — h1 se dusra independent hash nikalne ke liye
std::uint64_t mix64(std::uint64_t x)
{
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

} // namespace

std::uint64_t BloomFilter::fnv1a(const std::string& text)
{
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (char raw : text) {
        hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(raw));
        hash *= 0x100000001B3ULL;
    }
    return hash;
}

BloomFilter::BloomFilter(std::size_t expectedItems, double falsePositiveRate)
{
    if (expectedItems == 0) expectedItems = 1;
    // rate ko (0, 1) ke andar rakho, warna log/div0
    if (!(falsePositiveRate > 0.0) || falsePositiveRate >= 1.0) falsePositiveRate = 0.01;

    const double n = static_cast<double>(expectedItems);
    const double ln2 = 0.69314718055994530942;
    // m = -n*ln(p) / (ln2)^2
    double mBits = -n * std::log(falsePositiveRate) / (ln2 * ln2);
    if (mBits < 8.0) mBits = 8.0;
    std::size_t m = static_cast<std::size_t>(mBits);
    if (m == 0) m = 8;

    // k = (m/n)*ln2, [1, 16] me clamp
    double kd = (static_cast<double>(m) / n) * ln2;
    std::size_t k = static_cast<std::size_t>(kd + 0.5);
    if (k < 1) k = 1;
    if (k > 16) k = 16;

    bitCount_ = m;
    hashCount_ = k;
    bits_.assign((bitCount_ + 7) / 8, 0);
}

BloomFilter BloomFilter::withSize(std::size_t bitCount, std::size_t hashCount)
{
    BloomFilter bf;
    if (bitCount == 0) bitCount = 8;
    if (hashCount == 0) hashCount = 1;
    bf.bitCount_ = bitCount;
    bf.hashCount_ = hashCount;
    bf.bits_.assign((bitCount + 7) / 8, 0);
    bf.setBits_ = 0;
    bf.inserted_ = 0;
    return bf;
}

void BloomFilter::addHashes(std::uint64_t h1, std::uint64_t h2)
{
    for (std::size_t i = 0; i < hashCount_; ++i) {
        const std::uint64_t pos = (h1 + static_cast<std::uint64_t>(i) * h2) % bitCount_;
        const std::size_t byte = static_cast<std::size_t>(pos / 8);
        const std::uint8_t mask = static_cast<std::uint8_t>(1u << (pos % 8));
        if ((bits_[byte] & mask) == 0) {
            bits_[byte] |= mask;
            ++setBits_;
        }
    }
}

bool BloomFilter::testHashes(std::uint64_t h1, std::uint64_t h2) const
{
    for (std::size_t i = 0; i < hashCount_; ++i) {
        const std::uint64_t pos = (h1 + static_cast<std::uint64_t>(i) * h2) % bitCount_;
        const std::size_t byte = static_cast<std::size_t>(pos / 8);
        const std::uint8_t mask = static_cast<std::uint8_t>(1u << (pos % 8));
        if ((bits_[byte] & mask) == 0) return false;
    }
    return true;
}

void BloomFilter::add(const std::string& key)
{
    const std::uint64_t h1 = fnv1a(key);
    const std::uint64_t h2 = mix64(h1) | 1u;   // odd rakho taaki cycle na bane
    addHashes(h1, h2);
    ++inserted_;
}

bool BloomFilter::mayContain(const std::string& key) const
{
    if (bits_.empty()) return false;
    const std::uint64_t h1 = fnv1a(key);
    const std::uint64_t h2 = mix64(h1) | 1u;
    return testHashes(h1, h2);
}

void BloomFilter::clear()
{
    for (std::uint8_t& b : bits_) b = 0;
    setBits_ = 0;
    inserted_ = 0;
}

double BloomFilter::estimatedFalsePositiveRate() const
{
    if (bitCount_ == 0) return 0.0;
    const double k = static_cast<double>(hashCount_);
    const double n = static_cast<double>(inserted_);
    const double m = static_cast<double>(bitCount_);
    const double p = 1.0 - std::exp(-k * n / m);
    // p^k — bahut chhoti value ho sakti hai
    return std::pow(p, k);
}

} // namespace nova
