// ============================================================
//  nova::Argv — implementation
// ============================================================

#include <nova/Argv.hpp>

#include <cstdlib>

namespace nova {

Argv::Argv(int argc, char** argv)
{
    std::vector<std::string> arguments;
    for (int i = 0; i < argc; ++i) arguments.push_back(argv[i] == nullptr ? "" : argv[i]);
    parse(arguments);
}

Argv::Argv(const std::vector<std::string>& arguments) { parse(arguments); }

namespace {

// "--name" / "-n" -> "name" / "n"
std::string stripDashes(const std::string& token)
{
    if (token.rfind("--", 0) == 0) return token.substr(2);
    if (token.size() > 1 && token[0] == '-') return token.substr(1);
    return token;
}

bool looksLikeOption(const std::string& token)
{
    if (token.size() <= 1 || token[0] != '-' || token == "-") return false;
    // negative number option nahi hai: "-5", "-.5", "-5.25"
    std::size_t i = 1;
    if (i < token.size() && token[i] == '.') ++i;
    if (i < token.size() && token[i] >= '0' && token[i] <= '9') return false;
    return true;
}

} // namespace

void Argv::parse(const std::vector<std::string>& arguments)
{
    if (!arguments.empty()) {
        program_ = arguments[0];
        for (std::size_t i = 1; i < arguments.size(); ++i) tokens_.push_back(arguments[i]);
    }

    bool afterDoubleDash = false;

    for (std::size_t i = 0; i < tokens_.size(); ++i) {
        const std::string& token = tokens_[i];

        if (afterDoubleDash) {
            positional_.push_back(token);
            continue;
        }
        if (token == "--") {
            afterDoubleDash = true;
            continue;
        }

        if (!looksLikeOption(token)) {
            positional_.push_back(token);
            continue;
        }

        const std::size_t eq = token.find('=');
        if (eq != std::string::npos) {
            const std::string name = stripDashes(token.substr(0, eq));
            const std::string val = token.substr(eq + 1);
            options_.emplace_back(name, val);
            if (val.empty()) explicitEmpty_.push_back(name);   // "--name=" = khaali value, flag nahi
            continue;
        }

        const std::string name = stripDashes(token);

        // agla token value hai? (option jaisa nahi hai to value)
        if (i + 1 < tokens_.size() && !looksLikeOption(tokens_[i + 1])) {
            options_.emplace_back(name, tokens_[i + 1]);
            ++i;
        } else {
            options_.emplace_back(name, "");   // flag
        }
    }
}

bool Argv::has(const std::string& name) const
{
    for (const auto& option : options_) {
        if (option.first == name) return true;
    }
    return false;
}

std::string Argv::value(const std::string& name, const std::string& fallback) const
{
    for (const auto& option : options_) {
        if (option.first != name) continue;
        if (!option.second.empty()) return option.second;
        for (const auto& e : explicitEmpty_) {
            if (e == name) return option.second;   // "--name=" diya tha -> khaali string hi value
        }
        return fallback;
    }
    return fallback;
}

int Argv::intValue(const std::string& name, int fallback) const
{
    const std::string text = value(name, "");
    if (text.empty()) return fallback;
    try {
        std::size_t used = 0;
        const int v = std::stoi(text, &used);
        return used == text.size() ? v : fallback;   // "9000abc" -> fallback
    } catch (...) {
        return fallback;
    }
}

std::string Argv::command() const
{
    // pehla token jo flag/option nahi hai
    bool afterDoubleDash = false;
    for (std::size_t i = 0; i < tokens_.size(); ++i) {
        const std::string& token = tokens_[i];
        if (!afterDoubleDash && token == "--") {
            afterDoubleDash = true;
            continue;
        }
        if (afterDoubleDash || !looksLikeOption(token)) return token;
        // option ke saath value? use skip karo
        if (token.find('=') == std::string::npos && i + 1 < tokens_.size() && !looksLikeOption(tokens_[i + 1])) {
            ++i;
        }
    }
    return "";
}

} // namespace nova
