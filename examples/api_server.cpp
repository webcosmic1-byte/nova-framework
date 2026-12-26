// ============================================================
//  examples/api_server.cpp — Laravel-jaisa JSON API
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_api_server
//      ./build/example_api_server
//
//  try:
//      curl http://127.0.0.1:8080/api/users
//      curl -X POST http://127.0.0.1:8080/api/users \
//           -H "Content-Type: application/json" \
//           -d '{"name":"nova","email":"a@b.com"}'
// ============================================================

#include <nova/Api/Api.hpp>
#include <nova/Http/Server.hpp>

#include <iostream>
#include <map>
#include <string>

int main()
{
    nova::Router router;

    // CORS + JSON-only middleware
    router.use("cors", nova::Api::cors());
    router.use("json", nova::Api::requireJson());

    // ---- GET /api/users  (list) ----
    router.get("/api/users", [](const nova::Http::Request& req, nova::Http::Response& res) {
        const int page = req.queryInt("page", 1);
        const int perPage = req.queryInt("perPage", 2);

        std::vector<nova::Json> items;
        for (int i = 0; i < perPage; ++i) {
            const int id = (page - 1) * perPage + i + 1;
            items.push_back(nova::Json{{"id", id}, {"name", "user" + std::to_string(id)}});
        }
        res = nova::Api::paginated(items, 10, static_cast<std::size_t>(page),
                                   static_cast<std::size_t>(perPage));
    }).middleware("cors");

    // ---- GET /api/users/{id} ----
    router.get("/api/users/{id}", [](const nova::Http::Request& req, nova::Http::Response& res) {
        res = nova::Api::ok({{"id", req.param("id")}, {"name", "user" + req.param("id")}});
    }).middleware("cors");

    // ---- POST /api/users  (validate + create) ----
    router.post("/api/users", [](const nova::Http::Request& req, nova::Http::Response& res) {
        nova::Json body;
        if (!req.tryJson(body)) {
            res = nova::Api::error("Body must be valid JSON", 400);
            return;
        }

        const nova::Api::Validator v = nova::Api::Validator::make(body, {
            {"name", "required|string|min:3|max:50"},
            {"email", "required|email"},
            {"age", "nullable|integer|between:1,120"},
        });

        if (v.fails()) {
            res = nova::Api::validationError(v.errors());   // 422 JSON
            return;
        }

        res = nova::Api::created(v.validated(), "User created");   // 201 JSON
    }).middleware(std::vector<std::string>{"cors", "json"});

    // ---- resource routes: /api/posts ----
    nova::Api::ResourceHandlers posts;
    posts.index = [](const nova::Http::Request&, nova::Http::Response& res) {
        res = nova::Api::ok(nova::Json::array({nova::Json{{"id", 1}, {"title", "hello"}}}));
    };
    posts.show = [](const nova::Http::Request& req, nova::Http::Response& res) {
        res = nova::Api::ok({{"id", req.param("id")}, {"title", "post " + req.param("id")}});
    };
    posts.store = [](const nova::Http::Request& req, nova::Http::Response& res) {
        nova::Json body;
        if (!req.tryJson(body)) {
            res = nova::Api::error("Body must be valid JSON", 400);
            return;
        }
        res = nova::Api::created(body, "Post created");
    };
    posts.update = [](const nova::Http::Request& req, nova::Http::Response& res) {
        res = nova::Api::ok({{"id", req.param("id")}, {"updated", true}});
    };
    posts.destroy = [](const nova::Http::Request& req, nova::Http::Response& res) {
        res = nova::Api::noContent();
    };
    nova::Api::resource(router, "/api/posts", posts, "posts");

    nova::Server server(router);
    server.setHost("127.0.0.1").setPort(8080).setThreads(4);

    if (!server.startAsync()) {
        std::cout << "server start nahi hua: " << server.lastError() << "\n";
        return 1;
    }
    std::cout << "API ready: " << server.address() << "/api/users\n";
    server.wait();
    return 0;
}
