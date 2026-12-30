#pragma once

// ============================================================
//  nova::Http::GracefulShutdown — signals se server band karo
//
//  POSIX: SIGINT / SIGTERM par handler Server::stop() call karta hai.
//  Windows: SetConsoleCtrlHandler (CTRL_C / CTRL_BREAK / CTRL_CLOSE).
//
//  Usage:
//      nova::Server server(router);
//      nova::Http::GracefulShutdown::install(&server);
//      server.start();                      // Ctrl+C dabao -> graceful band
//      nova::Http::GracefulShutdown::uninstall();
//
//  server.shutdown(2000) bhi hai — accept band karke in-flight
//  requests ko drain karta hai (max 2000 ms), phir wait().
// ============================================================

namespace nova {

class Server;

namespace Http {

class GracefulShutdown {
public:
    // signal handler lagao; server nullptr = sirf flag set hoga
    static bool install(Server* server = nullptr);
    // purana handler wapas
    static void uninstall();
    // koi signal aaya kya (handler ne flag set kiya)
    static bool triggered();
    // flag reset (tests ke liye)
    static void reset();
    // haath se trigger karo (tests): installed server par stop() chalao
    static void trigger();
};

} // namespace Http
} // namespace nova
