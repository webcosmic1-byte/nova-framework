// ============================================================
//  nova::App — app infrastructure ka chhota example
//  Container (DI) + Plugin (registry) + DevServer (hot reload) + Admin (CRUD)
//
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_app_kit
// ============================================================

#include <nova/App.hpp>
#include <nova/Database/Connection.hpp>
#include <nova/Http/Router.hpp>

#include <iostream>
#include <memory>
#include <string>

namespace {

// ---------------- Container ----------------

class Logger {
public:
    virtual ~Logger() = default;
    virtual void log(const std::string& message) = 0;
};

class ConsoleLogger : public Logger {
public:
    void log(const std::string& message) override
    {
        std::cout << "[log] " << message << "\n";
    }
};

// Deps typedef se container khud dependencies resolve karta hai
class Mailer {
public:
    using Deps = nova::DepsList<Logger>;
    explicit Mailer(std::shared_ptr<Logger> logger) : logger_(std::move(logger)) {}

    void send(const std::string& to, const std::string& text)
    {
        logger_->log("mail -> " + to + ": " + text);
    }

private:
    std::shared_ptr<Logger> logger_;
};

// ---------------- Plugin ----------------

int gInitCalls = 0;
int gShutdownCalls = 0;

int builtinInit()
{
    ++gInitCalls;
    return 0;
}

void builtinShutdown()
{
    ++gShutdownCalls;
}

} // namespace

int main()
{
    // ============================================================
    //  1. Container — dependency injection
    // ============================================================
    nova::Container container;
    container.bind<Logger, ConsoleLogger>(nova::Scope::Singleton);

    std::shared_ptr<Mailer> mailer = container.get<Mailer>();     // auto-wired
    mailer->send("ram@example.com", "namaste");

    std::shared_ptr<Logger> one = container.get<Logger>();
    std::shared_ptr<Logger> two = container.get<Logger>();
    std::cout << "singleton same object : " << (one.get() == two.get() ? "yes" : "no") << "\n";
    std::cout << "registered types      : " << container.size() << "\n";

    // ============================================================
    //  2. PluginRegistry — static plugin (dynamic ke liye load(path))
    // ============================================================
    nova::PluginRegistry plugins;
    std::string error;
    if (plugins.addStatic("builtin", "1.0.0", &builtinInit, &builtinShutdown, &error)) {
        std::cout << "plugin loaded         : " << plugins.find("builtin")->name() << " "
                  << plugins.find("builtin")->version() << "\n";
        std::cout << "plugins initialised   : " << plugins.initAll() << "\n";
        std::cout << "init calls            : " << gInitCalls << "\n";
    } else {
        std::cout << "plugin error          : " << error << "\n";
    }
    // dynamic plugin: plugins.load("./libhello.so", &error)
    // symbol:        auto greet = plugins.find("hello")->lookup<int (*)(const char*)>("hello_greet");
    plugins.shutdownAll();
    std::cout << "shutdown calls        : " << gShutdownCalls << "\n";

    // ============================================================
    //  3. DevServer — hot reload ka SSE endpoint
    // ============================================================
    nova::Router router;
    nova::DevServer dev("public");
    dev.setEndpoint("/__nova/dev")
        .setDebounceMs(150)
        .onChange([](const nova::ChangeEvent& event) {
            std::cout << "[reload] " << event.kind << " " << event.path << "\n";
        });
    dev.attach(router);              // GET /__nova/dev (SSE) + GET /__nova/dev.js

    // page ke HTML ke ant me:  html + nova::DevServer::liveReloadScript()
    nova::Http::Request devRequest = nova::Http::Request::create("GET", "/__nova/dev");
    nova::Http::Response devResponse;
    router.handle(devRequest, devResponse);
    std::cout << "sse content-type      : " << devResponse.header("Content-Type") << "\n";
    std::cout << "sse body              :\n" << devResponse.body();

    // ============================================================
    //  4. Admin — CRUD panel
    // ============================================================
    nova::Connection db;
    db.open(":memory:");
    db.exec("CREATE TABLE posts (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, body TEXT, "
            "status TEXT, views INTEGER DEFAULT 0, published INTEGER DEFAULT 0)");
    db.table("posts").insert(nova::QueryRow{{"title", "Pehla post"},
                                            {"body", "namaste duniya"},
                                            {"status", "draft"},
                                            {"views", 5},
                                            {"published", 0}});

    nova::Router appRouter;
    nova::Admin admin(db, appRouter);
    admin.setPrefix("/admin").setTitle("Nova Admin").setApiMode(true);

    nova::AdminResource posts("posts", "posts", "Posts");
    posts.column("title", "Title", nova::AdminFieldType::Text).setRequired();
    posts.column("body", "Body", nova::AdminFieldType::TextArea);
    posts.column("status", "Status", nova::AdminFieldType::Select)
        .setOptions({{"draft", "Draft"}, {"live", "Live"}});
    posts.column("views", "Views", nova::AdminFieldType::Number);
    posts.column("published", "Published", nova::AdminFieldType::Bool);
    posts.searchable({"title", "body"});
    posts.sortable({"title", "views"});
    posts.setPerPage(20);
    admin.add(posts);

    // index page (HTML)
    nova::Http::Request indexRequest = nova::Http::Request::create("GET", "/admin/posts");
    nova::Http::Response indexResponse;
    appRouter.handle(indexRequest, indexResponse);
    std::cout << "admin index status    : " << indexResponse.status() << "\n";
    std::cout << "admin index bytes     : " << indexResponse.body().size() << "\n";

    // JSON API
    nova::Http::Request apiRequest = nova::Http::Request::create("GET", "/admin/api/posts");
    nova::Http::Response apiResponse;
    appRouter.handle(apiRequest, apiResponse);
    std::cout << "api response          : " << apiResponse.body() << "\n";

    // store (form POST)
    nova::Http::Request createRequest = nova::Http::Request::create("POST", "/admin/posts");
    createRequest.setHeader("Content-Type", "application/x-www-form-urlencoded");
    createRequest.setBody("title=Doosra+post&body=x&status=live&views=2&published=1");
    nova::Http::Response createResponse;
    appRouter.handle(createRequest, createResponse);
    std::cout << "store status          : " << createResponse.status() << " -> "
              << createResponse.header("Location") << "\n";
    std::cout << "rows now              : " << db.table("posts").count() << "\n";

    return 0;
}
