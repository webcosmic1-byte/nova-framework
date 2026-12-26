// ============================================================
//  examples/https_server.cpp — HTTPS (TLS) server
//
//  Self-signed certificate banao (openssl CLI):
//      openssl req -x509 -newkey rsa:2048 -nodes -days 365 \
//              -keyout key.pem -out cert.pem -subj "/CN=localhost"
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_https_server
//      ./build/example_https_server cert.pem key.pem
// ============================================================

#include <nova/Http/Server.hpp>

#include <iostream>

int main(int argc, char** argv)
{
    const std::string certFile = (argc > 1) ? argv[1] : "cert.pem";
    const std::string keyFile = (argc > 2) ? argv[2] : "key.pem";

    nova::Router router;
    router.get("/", [](const nova::Http::Request& req, nova::Http::Response& res) {
        res.setHtml(std::string("<h1>HTTPS OK</h1><p>secure: ")
                    + (req.isSecure() ? "yes" : "no") + "</p>");
    });

    nova::Server server(router);
    server.setHost("127.0.0.1").setPort(8443).setThreads(4);
    server.setCertificate(certFile, keyFile);

    if (!server.startAsync()) {
        std::cout << "HTTPS server start nahi hua: " << server.tlsError() << "\n";
        return 1;
    }
    std::cout << "HTTPS listening on " << server.address() << "\n";
    server.wait();
    return 0;
}
