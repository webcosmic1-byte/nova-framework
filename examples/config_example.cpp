// ============================================================
//  examples/config_example.cpp — nova::Config (JSON config + .env)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_config_example
//      ./build/example_config_example
// ============================================================

#include <nova/Config.hpp>
#include <nova/File/FileSystem.hpp>

#include <iostream>

int main()
{
    const std::string dir = "nova_config_example";
    nova::FileSystem::removeAll(dir);
    nova::FileSystem::createDirectories(dir);

    // ---- config files: app.json, db.json ----
    nova::FileSystem::writeAll(dir + "/app.json",
        R"({"name":"Nova","port":8080,"debug":true})");
    nova::FileSystem::writeAll(dir + "/db.json",
        R"({"host":"localhost","port":5432})");

    nova::Config cfg;
    const bool loaded = cfg.loadDirectory(dir);          // har .json ek section
    std::cout << "loaded     = " << (loaded ? "yes" : "no") << "\n";

    // ---- dot notation ----
    std::cout << "app.name   = " << cfg.getString("app.name") << "\n";
    std::cout << "app.port   = " << cfg.getInt("app.port") << "\n";
    std::cout << "db.host    = " << cfg.getString("db.host") << "\n";
    std::cout << "app.debug  = " << (cfg.getBool("app.debug") ? "true" : "false") << "\n";
    std::cout << "has        = " << (cfg.has("db.port") ? "yes" : "no") << "\n";
    std::cout << "default    = " << cfg.getString("missing.key", "fallback") << "\n";

    // ---- set / remove / save ----
    cfg.set("app.version", "0.2.0");
    cfg.remove("app.debug");
    std::cout << "after set  = " << cfg.get("app").dump() << "\n";

    const std::string out = dir + "/saved.json";
    cfg.save(out);
    std::cout << "saved file = " << (nova::FileSystem::exists(out) ? "yes" : "no") << "\n";

    // ---- text se ----
    const nova::Config fromText = nova::Config::fromText(R"({"server":{"host":"0.0.0.0"}})");
    std::cout << "fromText   = " << fromText.getString("server.host") << "\n";

    // ---- .env ----
    const std::string envFile = dir + "/.env";
    nova::FileSystem::writeAll(envFile, "APP_NAME=NovaDemo\nAPP_PORT=9090\n");
    nova::Config::loadEnv(envFile);                       // file -> process env
    std::cout << "env APP_NAME = " << nova::Config::env("APP_NAME", "default") << "\n";
    std::cout << "env APP_PORT = " << nova::Config::envInt("APP_PORT", 80) << "\n";

    nova::Config::setEnv("NOVA_DEMO_KEY", "abc");
    std::cout << "setEnv       = " << nova::Config::env("NOVA_DEMO_KEY") << "\n";
    nova::Config::unsetEnv("NOVA_DEMO_KEY");

    nova::FileSystem::removeAll(dir);
    return 0;
}
