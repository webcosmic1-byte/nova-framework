// ============================================================
//  examples/api_client.cpp — bahar ki API ko call karna (nova::Http::Client)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_api_client
//      ./build/example_api_client https://api.example.com
// ============================================================

#include <nova/Http/Client.hpp>

#include <iostream>

int main(int argc, char** argv)
{
    const std::string base = (argc > 1) ? argv[1] : "http://127.0.0.1:8080";

    nova::Http::Client api(base);
    api.withToken("my-token").timeout(5).connectTimeout(3);

    // GET with query
    const nova::Http::ClientResponse list = api.get("/api/users", {{"page", "1"}});
    if (list.hasError()) {
        std::cout << "request failed: " << list.error() << "\n";
        return 1;
    }
    std::cout << "GET /api/users -> " << list.status() << "\n" << list.body() << "\n";

    // POST JSON
    const nova::Http::ClientResponse created = api.post("/api/users",
        {{"name", "nova"}, {"email", "nova@example.com"}});
    std::cout << "POST /api/users -> " << created.status() << "\n" << created.body() << "\n";

    // JSON response padho
    if (created.ok()) {
        nova::Json body = created.json();
        std::cout << "created name = " << body["data"]["name"].asString() << "\n";
    }

    return 0;
}
