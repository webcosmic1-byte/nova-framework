// ============================================================
//  nova::Random — chhota example
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_random_example
// ============================================================

#include <nova/Random.hpp>

#include <iostream>
#include <string>
#include <vector>

int main()
{
    nova::Random rng;                       // OS entropy se seed

    std::cout << "next()            : " << rng.next() << "\n";
    std::cout << "dice (1..6)       : " << rng.nextInt(1, 6) << "\n";
    std::cout << "nextDouble()      : " << rng.nextDouble() << "\n";
    std::cout << "chance(0.25)      : " << (rng.chance(0.25) ? "true" : "false") << "\n";
    std::cout << "hex(8)            : " << rng.hex(8) << "\n";
    std::cout << "token(24)         : " << rng.token(24) << "\n";
    std::cout << "digits(6) (OTP)   : " << rng.digits(6) << "\n";
    std::cout << "uuid()            : " << rng.uuid().toString() << "\n";

    std::vector<std::string> names = {"Amit", "Priya", "Rahul", "Sneha", "Vikram"};
    std::cout << "choice(names)     : " << rng.choice(names) << "\n";

    rng.shuffle(names);
    std::cout << "shuffle(names)    : ";
    for (const auto& name : names) std::cout << name << " ";
    std::cout << "\n";

    std::cout << "sample(names, 2)  : ";
    for (const auto& name : rng.sample(names, 2)) std::cout << name << " ";
    std::cout << "\n";

    // fixed seed -> har baar same output (test / game replay ke liye)
    nova::Random replay(12345);
    std::cout << "seeded (12345)    : " << replay.nextInt(1, 100) << ", " << replay.nextInt(1, 100) << "\n";

    // seed ke liye seedha OS CSPRNG bytes
    std::cout << "secureBytes(8)    : ";
    for (std::uint8_t b : nova::Random::secureBytes(8)) std::cout << std::hex << static_cast<int>(b) << " ";
    std::cout << std::dec << "\n";
    return 0;
}
