// ============================================================
//  nova::Diff self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Diff")

    // ---- splitLines ----
    {
        const auto lines = Diff::splitLines("a\nb\n");
        NOVA_CHECK_EQ(lines.size(), 2u);
        NOVA_CHECK_STR_EQ(lines[0], "a");
        NOVA_CHECK_STR_EQ(lines[1], "b");
    }

    // ---- diff ----
    {
        const auto changes = Diff::diff("a\nb\nc\n", "a\nc\nd\n");
        NOVA_CHECK_EQ(changes.size(), 4u);     // Equal a, Delete b, Equal c, Insert d
        NOVA_CHECK_TRUE(changes[0].op == Diff::Op::Equal);
        NOVA_CHECK_TRUE(changes[1].op == Diff::Op::Delete);
        NOVA_CHECK_STR_EQ(changes[1].line, "b");
        NOVA_CHECK_TRUE(changes[3].op == Diff::Op::Insert);
        NOVA_CHECK_STR_EQ(changes[3].line, "d");
    }
    {
        const auto changes = Diff::diff("same\n", "same\n");
        NOVA_CHECK_EQ(changes.size(), 1u);
        NOVA_CHECK_TRUE(changes[0].op == Diff::Op::Equal);
    }
    {
        const auto changes = Diff::diff("", "new\n");
        NOVA_CHECK_EQ(changes.size(), 1u);
        NOVA_CHECK_TRUE(changes[0].op == Diff::Op::Insert);
    }

    // ---- unified ----
    {
        const std::string patch = Diff::unified("a\nb\nc\n", "a\nc\nd\n");
        NOVA_CHECK(patch.find("--- a") != std::string::npos);
        NOVA_CHECK(patch.find("+++ b") != std::string::npos);
        NOVA_CHECK(patch.find("@@ ") != std::string::npos);
        NOVA_CHECK(patch.find("-b") != std::string::npos);
        NOVA_CHECK(patch.find("+d") != std::string::npos);
    }

    // ---- apply ----
    {
        const std::string original = "a\nb\nc\n";
        const std::string changed = "a\nc\nd\n";
        const std::string patch = Diff::unified(original, changed);
        NOVA_CHECK_STR_EQ(Diff::apply(original, patch), changed);
    }
    {
        // bada text
        std::string original;
        for (int i = 0; i < 30; ++i) original += "line " + std::to_string(i) + "\n";
        std::string changed = original;
        changed += "extra line\n";
        changed.replace(0, 7, "LINE 0");      // pehli line badli
        const std::string patch = Diff::unified(original, changed);
        NOVA_CHECK_STR_EQ(Diff::apply(original, patch), changed);
    }

    // ---- merge ----
    {
        bool conflict = false;
        // ours sirf ek line badla, theirs koi aur
        const std::string base = "a\nb\nc\nd\n";
        const std::string ours = "A\nb\nc\nd\n";
        const std::string theirs = "a\nb\nc\nD\n";
        const std::string merged = Diff::merge(base, ours, theirs, &conflict);
        NOVA_CHECK_FALSE(conflict);
        NOVA_CHECK_STR_EQ(merged, "A\nb\nc\nD\n");
    }
    {
        bool conflict = false;
        const std::string base = "a\nb\n";
        const std::string ours = "a\nOURS\n";
        const std::string theirs = "a\nTHEIRS\n";
        const std::string merged = Diff::merge(base, ours, theirs, &conflict);
        NOVA_CHECK_TRUE(conflict);
        NOVA_CHECK(merged.find("<<<<<<< ours") != std::string::npos);
        NOVA_CHECK(merged.find("=======") != std::string::npos);
        NOVA_CHECK(merged.find(">>>>>>> theirs") != std::string::npos);
    }
    {
        // ek hi taraf badla -> wahi
        NOVA_CHECK_STR_EQ(Diff::merge("a\nb\n", "a\nb\n", "a\nc\n"), "a\nc\n");
        NOVA_CHECK_STR_EQ(Diff::merge("a\nb\n", "a\nc\n", "a\nb\n"), "a\nc\n");
    }

NOVA_TEST_END()
