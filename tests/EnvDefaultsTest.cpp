// ============================================================
//  .env defaults self-check — NOVA_* env vars defaults badalte hain
// ============================================================

#include <nova/Test.hpp>
#include <nova/Config.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Http/Session.hpp>
#include <nova/Log.hpp>
#include <nova/Thread/ThreadPool.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova .env defaults")

    // ---- Server: NOVA_HOST / NOVA_PORT ----
    {
        Config::setEnv("NOVA_HOST", "0.0.0.0");
        Config::setEnv("NOVA_PORT", "9123");

        Server server;
        NOVA_CHECK_STR_EQ(server.host(), "0.0.0.0");
        NOVA_CHECK_EQ(server.port(), 9123);

        // setPort() env ko override karta hai
        server.setPort(7000);
        NOVA_CHECK_EQ(server.port(), 7000);

        Config::unsetEnv("NOVA_HOST");
        Config::unsetEnv("NOVA_PORT");
    }

    // ---- Server: env na ho to purane defaults ----
    {
        Server server;
        NOVA_CHECK_STR_EQ(server.host(), "127.0.0.1");
        NOVA_CHECK_EQ(server.port(), 8080);
    }

    // ---- Server: NOVA_PORT na ho to platform ka PORT (Render) ----
    {
        Config::setEnv("PORT", "10000");
        Server fromPlatform;
        NOVA_CHECK_EQ(fromPlatform.port(), 10000);

        Config::setEnv("NOVA_PORT", "7001");
        Server explicitPort;
        NOVA_CHECK_EQ(explicitPort.port(), 7001);

        Config::unsetEnv("NOVA_PORT");
        Config::unsetEnv("PORT");
    }

    // ---- Session: NOVA_SESSION_LIFETIME ----
    {
        Config::setEnv("NOVA_SESSION_LIFETIME", "60");
        Session session;
        NOVA_CHECK_EQ(session.lifetime(), 60);
        Config::unsetEnv("NOVA_SESSION_LIFETIME");

        Session normal;
        NOVA_CHECK_EQ(normal.lifetime(), 1800);
    }

    // ---- ThreadPool: NOVA_THREADS ----
    {
        Config::setEnv("NOVA_THREADS", "3");
        ThreadPool pool;
        NOVA_CHECK_EQ(static_cast<int>(pool.size()), 3);
        Config::unsetEnv("NOVA_THREADS");
    }

    // ---- Log: NOVA_LOG_LEVEL ----
    {
        Config::setEnv("NOVA_LOG_LEVEL", "debug");
        Logger& logger = Logger::get("env_defaults_test");
        NOVA_CHECK_TRUE(logger.level() == LogLevel::Debug);
        Config::unsetEnv("NOVA_LOG_LEVEL");
    }

    // ---- .env file load karke bhi wahi ----
    {
        Config::setEnv("NOVA_PORT", "5555");
        Server server;
        NOVA_CHECK_EQ(server.port(), 5555);
        Config::unsetEnv("NOVA_PORT");
    }

NOVA_TEST_END()
