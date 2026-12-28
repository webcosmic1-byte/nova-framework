// ============================================================
//  .env.example self-check — repo ka template file load hota hai
//  aur uski values Server / Session / ThreadPool / Log par lagti hain
//
//  Note: khali value (KEY=) env me "set" nahi hoti — Windows aur POSIX
//  dono par wahi behaviour (Config::setEnv khali value ko unset karta hai).
// ============================================================

#include <nova/Test.hpp>
#include <nova/Config.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Http/Session.hpp>
#include <nova/Log.hpp>
#include <nova/Thread/ThreadPool.hpp>

#include <map>
#include <string>

using namespace nova;

#ifndef NOVA_ENV_EXAMPLE_FILE
#define NOVA_ENV_EXAMPLE_FILE ".env.example"
#endif

NOVA_TEST_MAIN("nova .env.example")

    // ---- template file load hoti hai ----
    {
        NOVA_CHECK_TRUE(Config::loadEnv(NOVA_ENV_EXAMPLE_FILE));

        // file me jo non-empty keys likhi hain, sab env me aa gayi
        NOVA_CHECK_TRUE(Config::hasEnv("NOVA_HOST"));
        NOVA_CHECK_TRUE(Config::hasEnv("NOVA_PORT"));
        NOVA_CHECK_TRUE(Config::hasEnv("NOVA_SERVER_HEADER"));
        NOVA_CHECK_TRUE(Config::hasEnv("NOVA_TLS_MODE"));
        NOVA_CHECK_TRUE(Config::hasEnv("NOVA_SESSION_LIFETIME"));
        NOVA_CHECK_TRUE(Config::hasEnv("NOVA_CLIENT_TIMEOUT"));
        NOVA_CHECK_TRUE(Config::hasEnv("NOVA_LOG_LEVEL"));

        // khali value wali keys env me set nahi hoti (dono OS par same)
        NOVA_CHECK_FALSE(Config::hasEnv("NOVA_TLS_CERT"));
        NOVA_CHECK_FALSE(Config::hasEnv("NOVA_TLS_KEY"));
        NOVA_CHECK_FALSE(Config::hasEnv("NOVA_BEHIND_PROXY"));
    }

    // ---- values wahi hain jo file me likhi hain ----
    {
        NOVA_CHECK_STR_EQ(Config::env("NOVA_HOST"), "127.0.0.1");
        NOVA_CHECK_STR_EQ(Config::env("NOVA_PORT"), "8080");
        NOVA_CHECK_STR_EQ(Config::env("NOVA_SERVER_HEADER"), "nova");
        NOVA_CHECK_STR_EQ(Config::env("NOVA_TLS_MODE"), "auto");
        NOVA_CHECK_STR_EQ(Config::env("NOVA_LOG_LEVEL"), "info");
        NOVA_CHECK_EQ(Config::envInt("NOVA_SESSION_LIFETIME", 0), 1800);
        NOVA_CHECK_EQ(Config::envInt("NOVA_THREADS", -1), 0);
        NOVA_CHECK_EQ(Config::envInt("NOVA_TIMEOUT", 0), 30);
    }

    // ---- load ke baad defaults wahi rehte hain ----
    {
        Server server;
        NOVA_CHECK_STR_EQ(server.host(), "127.0.0.1");
        NOVA_CHECK_EQ(server.port(), 8080);
        NOVA_CHECK_FALSE(server.isTls());   // NOVA_TLS_CERT khali hai

        Session session;
        NOVA_CHECK_EQ(session.lifetime(), 1800);

        ThreadPool pool;
        NOVA_CHECK_TRUE(pool.size() >= 1);
    }

    // ---- file me NOVA_VERSION nahi hai (wo framework ke .env me hai) ----
    {
        NOVA_CHECK_FALSE(Config::hasEnv("NOVA_VERSION"));
    }

    // ---- template me har NOVA_* key maujood hai (file ke text se) ----
    {
        const std::string text = FileSystem::readAll(NOVA_ENV_EXAMPLE_FILE);
        const std::map<std::string, std::string> values = Config::parseEnv(text);
        const char* keys[] = {"NOVA_HOST", "NOVA_PORT", "NOVA_SERVER_HEADER", "NOVA_BACKLOG",
                              "NOVA_TIMEOUT", "NOVA_MAX_BODY", "NOVA_THREADS", "NOVA_MAX_CONNECTIONS",
                              "NOVA_TLS_MODE", "NOVA_TLS_CERT", "NOVA_TLS_KEY", "NOVA_BEHIND_PROXY",
                              "NOVA_SESSION_LIFETIME", "NOVA_CLIENT_TIMEOUT",
                              "NOVA_CLIENT_CONNECT_TIMEOUT", "NOVA_LOG_LEVEL"};
        for (const char* key : keys) {
            NOVA_CHECK_MSG(values.count(key) == 1, std::string("template me key: ") + key);
        }
    }

NOVA_TEST_END()
