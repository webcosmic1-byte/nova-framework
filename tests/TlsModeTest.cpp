// ============================================================
//  NOVA_TLS_MODE self-check — auto / on / off + HTTPS proxy detect
// ============================================================

#include <nova/Test.hpp>
#include <nova/Config.hpp>
#include <nova/Http/Server.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova TLS mode (.env)")

    // ---- auto: certificate ho to HTTPS ----
    {
        Config::setEnv("NOVA_TLS_MODE", "auto");
        Config::setEnv("NOVA_TLS_CERT", "cert.pem");
        Config::setEnv("NOVA_TLS_KEY", "key.pem");
        Server server;
        NOVA_CHECK_TRUE(server.isTls());

        Config::unsetEnv("NOVA_TLS_CERT");
        Config::unsetEnv("NOVA_TLS_KEY");
        Config::unsetEnv("NOVA_TLS_MODE");
    }

    // ---- auto: certificate nahi to HTTP ----
    {
        Config::setEnv("NOVA_TLS_MODE", "auto");
        Server server;
        NOVA_CHECK_FALSE(server.isTls());
        Config::unsetEnv("NOVA_TLS_MODE");
    }

    // ---- auto + Render (HTTPS pehle se hai) -> TLS off, chahe cert ho ----
    {
        Config::setEnv("NOVA_TLS_MODE", "auto");
        Config::setEnv("NOVA_TLS_CERT", "cert.pem");
        Config::setEnv("NOVA_TLS_KEY", "key.pem");
        Config::setEnv("RENDER", "true");

        Server server;
        NOVA_CHECK_FALSE(server.isTls());

        Config::unsetEnv("RENDER");
        Config::unsetEnv("NOVA_TLS_CERT");
        Config::unsetEnv("NOVA_TLS_KEY");
        Config::unsetEnv("NOVA_TLS_MODE");
    }

    // ---- auto + NOVA_BEHIND_PROXY=1 -> TLS off ----
    {
        Config::setEnv("NOVA_TLS_CERT", "cert.pem");
        Config::setEnv("NOVA_TLS_KEY", "key.pem");
        Config::setEnv("NOVA_BEHIND_PROXY", "1");

        Server server;
        NOVA_CHECK_FALSE(server.isTls());

        Config::unsetEnv("NOVA_BEHIND_PROXY");
        Config::unsetEnv("NOVA_TLS_CERT");
        Config::unsetEnv("NOVA_TLS_KEY");
    }

    // ---- off: cert ho to bhi plain HTTP ----
    {
        Config::setEnv("NOVA_TLS_MODE", "off");
        Config::setEnv("NOVA_TLS_CERT", "cert.pem");
        Config::setEnv("NOVA_TLS_KEY", "key.pem");

        Server server;
        NOVA_CHECK_FALSE(server.isTls());

        Config::unsetEnv("NOVA_TLS_MODE");
        Config::unsetEnv("NOVA_TLS_CERT");
        Config::unsetEnv("NOVA_TLS_KEY");
    }

    // ---- on: certificate nahi to start() fail ----
    {
        Config::setEnv("NOVA_TLS_MODE", "on");
        Server server;
        NOVA_CHECK_FALSE(server.start());
        NOVA_CHECK_TRUE(server.lastError().find("NOVA_TLS_MODE=on") != std::string::npos);
        Config::unsetEnv("NOVA_TLS_MODE");
    }

    // ---- on + proxy: phir bhi TLS on (mode on sabse upar hai) ----
    {
        Config::setEnv("NOVA_TLS_MODE", "on");
        Config::setEnv("NOVA_TLS_CERT", "cert.pem");
        Config::setEnv("NOVA_TLS_KEY", "key.pem");
        Config::setEnv("RENDER", "true");

        Server server;
        NOVA_CHECK_TRUE(server.isTls());

        Config::unsetEnv("RENDER");
        Config::unsetEnv("NOVA_TLS_CERT");
        Config::unsetEnv("NOVA_TLS_KEY");
        Config::unsetEnv("NOVA_TLS_MODE");
    }

NOVA_TEST_END()
