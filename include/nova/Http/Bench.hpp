#pragma once

// ============================================================
//  nova::Http::Bench — chhota benchmark helper
//
//  Local server par sequential requests ka requests/sec naapta hai.
//  Chhota aur deterministic rehta hai (CI me fast).
//
//  Usage:
//      nova::Http::BenchResult r =
//          nova::Http::Bench::httpGet("127.0.0.1", server.boundPort(), "/ping", 200);
//      r.requestsPerSecond;   // req/s
// ============================================================

#include <chrono>
#include <cstddef>
#include <string>

namespace nova {
namespace Http {

struct BenchResult {
    std::size_t requests = 0;          // kitni requests bheji
    std::size_t completed = 0;         // kitni ka poora 200 response mila
    std::size_t failed = 0;            // connect/parse fail
    double elapsedMs = 0.0;
    double requestsPerSecond = 0.0;
    std::size_t bytesRead = 0;
};

class Bench {
public:
    // ek keep-alive connection par N sequential GET
    static BenchResult httpGet(const std::string& host, int port, const std::string& path,
                               std::size_t requests = 100);

    // micro benchmark: fn ko iterations baar chalao, per-second ops
    template <class Fn>
    static double micro(const std::string&, std::size_t iterations, Fn&& fn)
    {
        if (iterations == 0) return 0.0;
        const auto start = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i < iterations; ++i) fn();
        const auto end = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(end - start).count();
        if (ms <= 0.0) return 0.0;
        return static_cast<double>(iterations) * 1000.0 / ms;
    }
};

} // namespace Http
} // namespace nova
