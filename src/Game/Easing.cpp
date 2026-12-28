// ============================================================
//  nova::Easing — naam se function dhoondhna
// ============================================================

#include <nova/Game/Easing.hpp>

#include <utility>
#include <vector>

namespace nova {
namespace Easing {

namespace {

const std::vector<std::pair<std::string, Function>>& table()
{
    static const std::vector<std::pair<std::string, Function>> entries = {
        {"linear", linear},
        {"quadIn", quadIn},
        {"quadOut", quadOut},
        {"quadInOut", quadInOut},
        {"cubicIn", cubicIn},
        {"cubicOut", cubicOut},
        {"cubicInOut", cubicInOut},
        {"sineIn", sineIn},
        {"sineOut", sineOut},
        {"sineInOut", sineInOut},
        {"expoIn", expoIn},
        {"expoOut", expoOut},
        {"expoInOut", expoInOut},
        {"backIn", backIn},
        {"backOut", backOut},
        {"backInOut", backInOut},
        {"elasticIn", elasticIn},
        {"elasticOut", elasticOut},
        {"bounceIn", bounceIn},
        {"bounceOut", bounceOut},
        {"bounceInOut", bounceInOut},
        {"smoothstep", smoothstep},
        {"smootherstep", smootherstep},
    };
    return entries;
}

} // namespace

Function byName(const std::string& name)
{
    for (const auto& entry : table()) {
        if (entry.first == name) { return entry.second; }
    }
    return nullptr;
}

std::vector<std::string> names()
{
    std::vector<std::string> result;
    for (const auto& entry : table()) { result.push_back(entry.first); }
    return result;
}

} // namespace Easing
} // namespace nova
