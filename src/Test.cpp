// ============================================================
//  nova::Test — implementation
// ============================================================

#include <nova/Test.hpp>

namespace nova {

int& Test::passCount()
{
    static int count = 0;
    return count;
}

int& Test::failCount()
{
    static int count = 0;
    return count;
}

int& Test::totalCount()
{
    static int count = 0;
    return count;
}

bool& Test::started()
{
    static bool value = false;
    return value;
}

void Test::begin(const std::string& name)
{
    reset();
    started() = true;
    std::printf("%s self-check\n", name.c_str());
    std::printf("%s\n\n", std::string(name.size() + 11, '=').c_str());
}

void Test::check(bool ok, const std::string& label, const std::string& detail)
{
    ++totalCount();
    if (ok) {
        ++passCount();
        std::printf("[PASS] %3d  %-40s\n", totalCount(), label.c_str());
    } else {
        ++failCount();
        if (detail.empty()) {
            std::printf("[FAIL] %3d  %-40s\n", totalCount(), label.c_str());
        } else {
            std::printf("[FAIL] %3d  %-40s %s\n", totalCount(), label.c_str(), detail.c_str());
        }
    }
}

void Test::checkStr(const std::string& label, const std::string& got, const std::string& expected)
{
    if (got == expected) {
        check(true, label, "");
    } else {
        check(false, label, "got \"" + got + "\", expected \"" + expected + "\"");
    }
}

void Test::checkInt(const std::string& label, long long got, long long expected)
{
    if (got == expected) {
        check(true, label, "");
    } else {
        check(false, label, "got " + std::to_string(got) + ", expected " + std::to_string(expected));
    }
}

void Test::checkBool(const std::string& label, bool got, bool expected)
{
    if (got == expected) {
        check(true, label, "");
    } else {
        check(false, label, std::string("got ") + (got ? "true" : "false") +
                            ", expected " + (expected ? "true" : "false"));
    }
}

void Test::checkNear(const std::string& label, double got, double expected, double epsilon)
{
    // inf - inf = NaN -> pehle equality dekho
    const bool ok = (got == expected) || std::fabs(got - expected) <= epsilon;
    if (ok) {
        check(true, label, "");
    } else {
        check(false, label, "got " + std::to_string(got) + ", expected " + std::to_string(expected));
    }
}

int Test::passed()
{
    return passCount();
}

int Test::failed()
{
    return failCount();
}

int Test::total()
{
    return totalCount();
}

int Test::finish()
{
    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", totalCount(), passCount(), failCount());
    std::printf("%s\n", failCount() == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return failCount() == 0 ? 0 : 1;
}

void Test::reset()
{
    passCount() = 0;
    failCount() = 0;
    totalCount() = 0;
    started() = false;
}

} // namespace nova
