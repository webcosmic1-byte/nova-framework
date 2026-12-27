#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace nova {

// ============================================================
//  nova::Diff — text diff, unified patch, patch apply, 3-way merge
//
//  Usage:
//      auto changes = nova::Diff::diff("a\nb\n", "a\nc\n");
//      // {Equal "a", Delete "b", Insert "c"}
//
//      std::string patch = nova::Diff::unified("a\nb\n", "a\nc\n");   // unified diff text
//      std::string back = nova::Diff::apply("a\nb\n", patch);         // "a\nc\n"
//
//      // three-way merge (conflict ho to markers lagte hain aur conflict=true)
//      bool conflict = false;
//      std::string merged = nova::Diff::merge(base, ours, theirs, &conflict);
//
//  Lines '\n' par tooti hain (aakhri '\n' ke baad khaali line nahi ginti).
// ============================================================
class Diff {
public:
    enum class Op { Equal, Insert, Delete };

    struct Change {
        Op op = Op::Equal;
        std::string line;
        std::size_t oldLine = 0;   // 1-based (Equal / Delete)
        std::size_t newLine = 0;   // 1-based (Equal / Insert)
    };

    static std::vector<std::string> splitLines(std::string_view text);

    static std::vector<Change> diff(const std::vector<std::string>& oldLines,
                                    const std::vector<std::string>& newLines);
    static std::vector<Change> diff(std::string_view oldText, std::string_view newText);

    // unified diff text (--- a / +++ b / @@ ... @@)
    static std::string unified(std::string_view oldText, std::string_view newText,
                               const std::string& oldName = "a", const std::string& newName = "b",
                               int context = 3);

    // unified diff ko original par lagao (galat patch -> FormatError)
    static std::string apply(std::string_view original, std::string_view patch);

    // 3-way merge: base + ours + theirs. Conflict par markers + conflict=true
    static std::string merge(std::string_view base, std::string_view ours, std::string_view theirs,
                             bool* conflict = nullptr);
};

} // namespace nova
