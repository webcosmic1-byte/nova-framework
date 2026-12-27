// ============================================================
//  nova::Argv self-check
// ============================================================

#include <nova/Argv.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::Argv")

    // ---- basic ----
    {
        const Argv args(std::vector<std::string>{"myapp", "--verbose", "--port", "9000", "serve", "extra"});
        NOVA_CHECK_STR_EQ(args.program(), "myapp");
        NOVA_CHECK_TRUE(args.has("verbose"));
        NOVA_CHECK_FALSE(args.has("quiet"));
        NOVA_CHECK_STR_EQ(args.value("port"), "9000");
        NOVA_CHECK_EQ(args.intValue("port"), 9000);
        NOVA_CHECK_STR_EQ(args.value("missing", "8080"), "8080");
        NOVA_CHECK_EQ(args.intValue("missing", 8080), 8080);
        NOVA_CHECK_EQ(args.positional().size(), 2u);
        NOVA_CHECK_STR_EQ(args.positional()[0], "serve");
        NOVA_CHECK_STR_EQ(args.command(), "serve");
    }

    // ---- --key=value, -f short flags ----
    {
        const Argv args(std::vector<std::string>{"app", "--name=Nova", "-v", "-p", "8080"});
        NOVA_CHECK_STR_EQ(args.value("name"), "Nova");
        NOVA_CHECK_TRUE(args.has("v"));
        NOVA_CHECK_STR_EQ(args.value("p"), "8080");
    }

    // ---- -- ke baad sab positional ----
    {
        const Argv args(std::vector<std::string>{"app", "run", "--", "--not-a-flag", "-x"});
        NOVA_CHECK_EQ(args.positional().size(), 3u);
        NOVA_CHECK_STR_EQ(args.positional()[0], "run");
        NOVA_CHECK_STR_EQ(args.positional()[1], "--not-a-flag");
        NOVA_CHECK_FALSE(args.has("x"));
        NOVA_CHECK_STR_EQ(args.command(), "run");
    }

    // ---- flag ke baad dusra flag -> value khaali ----
    {
        const Argv args(std::vector<std::string>{"app", "--verbose", "--port", "9000"});
        NOVA_CHECK_TRUE(args.has("verbose"));
        NOVA_CHECK_STR_EQ(args.value("verbose"), "");
        NOVA_CHECK_STR_EQ(args.value("port"), "9000");
    }

    // ---- khaali ----
    {
        const Argv args(std::vector<std::string>{});
        NOVA_CHECK_STR_EQ(args.program(), "");
        NOVA_CHECK_FALSE(args.has("x"));
        NOVA_CHECK_EQ(args.size(), 0u);
    }

    // ---- argc/argv constructor ----
    {
        char a0[] = "app";
        char a1[] = "--mode";
        char a2[] = "fast";
        char* argv[] = {a0, a1, a2};
        const Argv args(3, argv);
        NOVA_CHECK_STR_EQ(args.program(), "app");
        NOVA_CHECK_STR_EQ(args.value("mode"), "fast");
    }

NOVA_TEST_END()
