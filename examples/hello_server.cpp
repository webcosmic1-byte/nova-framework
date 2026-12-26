// ============================================================
//  examples/hello_server.cpp — sabse chhota HTTP server
//
//  Build (repo root se):
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_hello_server
//      ./build/example_hello_server
//
//  Browser me kholo:  http://127.0.0.1:8080/hello
// ============================================================

#include <nova/Http/Server.hpp>

#include <cstdlib>
#include <iostream>

int main(int argc, char** argv)
{
    const int port = (argc > 1) ? std::atoi(argv[1]) : 8080;
    nova::Router router;

    router.get("/", [](const nova::Http::Request&, nova::Http::Response& res) {
        res.setHtml("<h1>Nova chal raha hai</h1>");
    });

    router.get("/hello", [](const nova::Http::Request&, nova::Http::Response& res) {
        res.setText("hello from nova");
    });

    router.get("/user/{id}", [](const nova::Http::Request& req, nova::Http::Response& res) {
        res.setText("user id = " + req.param("id"));
    });

    nova::Server server(router);
    server.setHost("127.0.0.1").setPort(port).setThreads(4);

    if (!server.startAsync()) {
        std::cout << "server start nahi hua: " << server.lastError() << "\n";
        return 1;
    }

    std::cout << "Nova listening on " << server.address() << "\n";
    std::cout << "try: " << server.address() << "/hello\n";
    std::cout << "Ctrl+C se band karo\n";

    server.wait();   // jab tak server chalta hai
    return 0;
}
