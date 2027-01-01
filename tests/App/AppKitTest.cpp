// ============================================================
//  nova::App (Section K, chunk 6) self-check
//  Container (DI) + Plugin (dynamic registry) + DevServer (hot reload)
//  + Admin (CRUD panel generator)
//
//  Sab offline: koi network nahi, koi timing luck nahi (debounce
//  configurable hai aur test me 0 ya bada value explicitly set hota hai).
// ============================================================

#include <nova/Admin.hpp>
#include <nova/Container.hpp>
#include <nova/DevServer.hpp>
#include <nova/Plugin.hpp>
#include <nova/Test.hpp>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace nova;

namespace {

// ============================================================
//  Container ke test types
// ============================================================

class Logger {
public:
    virtual ~Logger() = default;
    virtual std::string tag() const = 0;
};

class FileLogger : public Logger {
public:
    std::string tag() const override { return "file"; }
};

class MemoryLogger : public Logger {
public:
    std::string tag() const override { return "memory"; }
};

// Deps typedef se auto-wiring
class Mailer {
public:
    using Deps = nova::DepsList<Logger>;
    explicit Mailer(std::shared_ptr<Logger> logger) : logger_(std::move(logger)) {}
    std::shared_ptr<Logger> logger() const { return logger_; }

private:
    std::shared_ptr<Logger> logger_;
};

// ek aur auto-wire — Deps me dusra bhi
class Notifier {
public:
    using Deps = nova::DepsList<Logger, Mailer>;
    Notifier(std::shared_ptr<Logger> logger, std::shared_ptr<Mailer> mailer)
        : logger_(std::move(logger)), mailer_(std::move(mailer)) {}
    std::shared_ptr<Logger> logger() const { return logger_; }
    std::shared_ptr<Mailer> mailer() const { return mailer_; }

private:
    std::shared_ptr<Logger> logger_;
    std::shared_ptr<Mailer> mailer_;
};

// circular dependency: CycA -> CycB -> CycA
struct CycB;

struct CycA {
    using Deps = nova::DepsList<CycB>;
    explicit CycA(std::shared_ptr<CycB>) {}
};

struct CycB {
    using Deps = nova::DepsList<CycA>;
    explicit CycB(std::shared_ptr<CycA>) {}
};

struct Plain {
    int value = 0;
    Plain() = default;
    explicit Plain(int v) : value(v) {}
};

// ============================================================
//  Plugin ke test ke liye static plugin
// ============================================================

int gPluginInitCalls = 0;
int gPluginShutdownCalls = 0;

int staticPluginInit()
{
    ++gPluginInitCalls;
    return 0;
}

void staticPluginShutdown()
{
    ++gPluginShutdownCalls;
}

// ============================================================
//  chhote helpers
// ============================================================

bool containsText(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

void writeFile(const std::string& path, const std::string& content)
{
    std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
    out << content;
    out.close();
}

std::string uniqueSuffix()
{
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::to_string(static_cast<long long>(stamp));
}

Http::Response send(Router& router, const std::string& method, const std::string& path)
{
    Http::Request request = Http::Request::create(method, path);
    Http::Response response;
    router.handle(request, response);
    return response;
}

Http::Response sendForm(Router& router, const std::string& method, const std::string& path,
                        const std::string& body)
{
    Http::Request request = Http::Request::create(method, path);
    request.setMethod(method);
    request.setHeader("Content-Type", "application/x-www-form-urlencoded");
    request.setBody(body);
    Http::Response response;
    router.handle(request, response);
    return response;
}

Http::Response sendJson(Router& router, const std::string& method, const std::string& path,
                        const std::string& body)
{
    Http::Request request = Http::Request::create(method, path);
    request.setMethod(method);
    request.setHeader("Content-Type", "application/json");
    request.setBody(body);
    Http::Response response;
    router.handle(request, response);
    return response;
}

// ============================================================
//  Container ke tests
// ============================================================

void testContainer()
{
    Container container;

    // ---- bind + transient ----
    container.bind<Logger, FileLogger>(Scope::Transient);
    NOVA_CHECK_TRUE(container.has<Logger>());
    NOVA_CHECK_FALSE(container.has<Mailer>());
    std::shared_ptr<Logger> first = container.get<Logger>();
    std::shared_ptr<Logger> second = container.get<Logger>();
    NOVA_CHECK_TRUE(first != nullptr);
    NOVA_CHECK_STR_EQ(first->tag(), "file");
    NOVA_CHECK_TRUE(first.get() != second.get());        // transient = naya object

    // ---- singleton ----
    container.singleton<Logger>([](Container&) -> std::shared_ptr<Logger> {
        return std::make_shared<MemoryLogger>();
    });
    std::shared_ptr<Logger> single1 = container.get<Logger>();
    std::shared_ptr<Logger> single2 = container.get<Logger>();
    NOVA_CHECK_STR_EQ(single1->tag(), "memory");
    NOVA_CHECK_TRUE(single1.get() == single2.get());     // singleton = wahi object

    // ---- scoped ----
    Container scoped;
    scoped.bind<Logger, FileLogger>(Scope::Scoped);
    std::shared_ptr<Logger> scoped1 = scoped.get<Logger>();
    std::shared_ptr<Logger> scoped2 = scoped.get<Logger>();
    NOVA_CHECK_TRUE(scoped1.get() == scoped2.get());     // ek scope me ek hi
    scoped.clearScope();
    std::shared_ptr<Logger> scoped3 = scoped.get<Logger>();
    NOVA_CHECK_TRUE(scoped1.get() != scoped3.get());     // naya scope = naya object

    // ---- instance ----
    Container fixed;
    std::shared_ptr<MemoryLogger> mine = std::make_shared<MemoryLogger>();
    fixed.instance<MemoryLogger>(mine);
    NOVA_CHECK_TRUE(fixed.has<MemoryLogger>());
    std::shared_ptr<MemoryLogger> same = fixed.get<MemoryLogger>();
    NOVA_CHECK_TRUE(same.get() == mine.get());

    // ---- auto-wiring (Deps typedef) ----
    Container wired;
    wired.bind<Logger, FileLogger>(Scope::Singleton);
    std::shared_ptr<Mailer> mailer = wired.get<Mailer>();     // register nahi kiya, phir bhi bana
    NOVA_CHECK_TRUE(mailer != nullptr);
    NOVA_CHECK_TRUE(mailer->logger() != nullptr);
    NOVA_CHECK_STR_EQ(mailer->logger()->tag(), "file");
    NOVA_CHECK_TRUE(wired.canConstruct<Mailer>());
    NOVA_CHECK_TRUE(wired.canConstruct<Plain>());
    NOVA_CHECK_TRUE(wired.canConstruct<CycA>());            // Deps hai (cycle runtime par pakda jata hai)
    NOVA_CHECK_FALSE(wired.canConstruct<Logger>());          // abstract, Deps bhi nahi

    // do level ki dependency
    std::shared_ptr<Notifier> notifier = wired.get<Notifier>();
    NOVA_CHECK_TRUE(notifier != nullptr);
    NOVA_CHECK_TRUE(notifier->mailer() != nullptr);
    NOVA_CHECK_STR_EQ(notifier->logger()->tag(), "file");

    // ---- make() ----
    std::shared_ptr<Plain> made = wired.make<Plain>(42);
    NOVA_CHECK_EQ(made->value, 42);
    std::shared_ptr<Plain> empty = wired.make<Plain>();
    NOVA_CHECK_EQ(empty->value, 0);

    // ---- AutoRegister trait + macro ----
    Container auto1;
    auto1.bind<Logger, MemoryLogger>(Scope::Singleton);
    AutoRegister<Mailer>::apply(auto1);
    NOVA_CHECK_TRUE(auto1.has<Mailer>());
    std::shared_ptr<Mailer> autoMailer = auto1.get<Mailer>();
    NOVA_CHECK_STR_EQ(autoMailer->logger()->tag(), "memory");

    Container auto2;
    NOVA_AUTOREGISTER(auto2, Plain);
    NOVA_CHECK_TRUE(auto2.has<Plain>());

    // ---- circular dependency ----
    Container cyclic;
    NOVA_CHECK_THROWS(cyclic.get<CycA>());
    NOVA_CHECK_FALSE(cyclic.isResolving());                // guard saaf ho gaya
    // doosri baar bhi wahi error (state leak nahi)
    NOVA_CHECK_THROWS(cyclic.get<CycB>());

    // ---- clear ----
    Container temp;
    temp.bind<Logger, FileLogger>();
    NOVA_CHECK_EQ(static_cast<long long>(temp.size()), 1);
    NOVA_CHECK_FALSE(temp.empty());
    temp.clear();
    NOVA_CHECK_EQ(static_cast<long long>(temp.size()), 0);
    NOVA_CHECK_FALSE(temp.has<Logger>());

    // ---- tryGet ----
    Container quiet;
    NOVA_CHECK_TRUE(quiet.tryGet<Plain>() != nullptr);      // default ctor se ban jata hai
}

// ============================================================
//  Plugin ke tests
// ============================================================

void testPlugin()
{
    // ---- static plugin ----
    PluginRegistry registry;
    std::string error;
    NOVA_CHECK_TRUE(registry.addStatic("builtin", "1.0.0", &staticPluginInit, &staticPluginShutdown, &error));
    NOVA_CHECK_STR_EQ(error, "");
    NOVA_CHECK_EQ(static_cast<long long>(registry.count()), 1);
    NOVA_CHECK_EQ(static_cast<long long>(registry.staticCount()), 1);
    NOVA_CHECK_EQ(static_cast<long long>(registry.dynamicCount()), 0);
    NOVA_CHECK_TRUE(registry.has("builtin"));
    NOVA_CHECK_FALSE(registry.has("nope"));
    NOVA_CHECK_STR_EQ(registry.find("builtin")->version(), "1.0.0");

    std::vector<std::string> names = registry.names();
    NOVA_CHECK_EQ(static_cast<long long>(names.size()), 1);
    NOVA_CHECK_STR_EQ(names[0], "builtin");

    // duplicate naam
    NOVA_CHECK_FALSE(registry.addStatic("builtin", "1.0.0", nullptr, nullptr, &error));
    NOVA_CHECK_TRUE(!error.empty());
    NOVA_CHECK_EQ(static_cast<long long>(registry.count()), 1);

    // ---- init / shutdown ----
    gPluginInitCalls = 0;
    gPluginShutdownCalls = 0;
    NOVA_CHECK_EQ(static_cast<long long>(registry.initAll()), 1);
    NOVA_CHECK_EQ(static_cast<long long>(gPluginInitCalls), 1);
    NOVA_CHECK_TRUE(registry.find("builtin")->isInitialized());
    NOVA_CHECK_TRUE(registry.find("builtin")->init());          // dobara init -> no-op
    NOVA_CHECK_EQ(static_cast<long long>(gPluginInitCalls), 1);
    registry.shutdownAll();
    NOVA_CHECK_EQ(static_cast<long long>(gPluginShutdownCalls), 1);
    NOVA_CHECK_FALSE(registry.find("builtin")->isInitialized());

    // ---- descriptor ----
    Plugin builtin = Plugin::fromStatic(registry.find("builtin")->descriptor(), &error);
    NOVA_CHECK_TRUE(builtin.isValid());
    NOVA_CHECK_TRUE(builtin.compatible());
    NOVA_CHECK_EQ(static_cast<long long>(builtin.apiVersion()), NOVA_PLUGIN_API_VERSION);
    NOVA_CHECK_TRUE(builtin.isStatic());
    NOVA_CHECK_STR_EQ(builtin.name(), "builtin");

    // static plugin me symbol lookup nahi hota — crash nahi, nullptr + error
    typedef int (*IntFn)();
    std::string lookupError;
    IntFn missing = builtin.lookup<IntFn>("kuch_bhi", &lookupError);
    NOVA_CHECK_TRUE(missing == nullptr);
    NOVA_CHECK_TRUE(!lookupError.empty());

    // ---- galat API version ----
    NovaPluginDescriptor bad;
    bad.nova_plugin_api_version = NOVA_PLUGIN_API_VERSION + 7;
    bad.name = "old";
    bad.version = "0.1";
    bad.init = nullptr;
    bad.shutdown = nullptr;
    std::string badError;
    Plugin rejected = Plugin::fromStatic(bad, &badError);
    NOVA_CHECK_FALSE(rejected.isValid());
    NOVA_CHECK_TRUE(!badError.empty());
    NOVA_CHECK_FALSE(registry.addStatic(bad, &badError));

    // ---- missing dynamic library ----
    std::string loadError;
    Plugin missingLib = Plugin::load("/koi/nahi/hai/nova_missing_plugin.so", &loadError);
    NOVA_CHECK_FALSE(missingLib.isValid());
    NOVA_CHECK_TRUE(!loadError.empty());
    NOVA_CHECK_TRUE(!missingLib.isValid() || !missingLib.compatible());

    std::string registryError;
    NOVA_CHECK_FALSE(registry.load("/koi/nahi/hai/nova_missing_plugin.so", &registryError));
    NOVA_CHECK_TRUE(!registryError.empty());
    NOVA_CHECK_EQ(static_cast<long long>(registry.count()), 1);

    // ---- unload ----
    NOVA_CHECK_TRUE(registry.unload("builtin"));
    NOVA_CHECK_EQ(static_cast<long long>(registry.count()), 0);
    NOVA_CHECK_FALSE(registry.unload("builtin"));            // ab nahi hai
}

// ============================================================
//  DevServer ke tests
// ============================================================

void testDevServer()
{
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("nova_devserver_" + uniqueSuffix());
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string htmlPath = (dir / "index.html").string();
    const std::string cssPath = (dir / "style.css").string();
    writeFile(htmlPath, "one");
    writeFile(cssPath, "a{}");

    // ---- debounce 0 = turant ----
    DevServer dev(dir.string());
    dev.setDebounceMs(0);

    int changeCalls = 0;
    int reloadCalls = 0;
    std::string lastPath;
    dev.onChange([&changeCalls, &lastPath](const ChangeEvent& event) {
        ++changeCalls;
        lastPath = event.path;
    });
    dev.onReload([&reloadCalls](const std::vector<ChangeEvent>& events) {
        ++reloadCalls;
        (void)events;
    });

    // pehla poll sirf snapshot leta hai
    std::vector<ChangeEvent> first = dev.poll();
    NOVA_CHECK_EQ(static_cast<long long>(first.size()), 0);
    NOVA_CHECK_EQ(static_cast<long long>(dev.eventCount()), 0);

    // file badlo (size bhi badalta hai — mtime resolution par depend nahi)
    writeFile(htmlPath, "one two three four");
    std::vector<ChangeEvent> fired = dev.poll();
    NOVA_CHECK_EQ(static_cast<long long>(fired.size()), 1);
    NOVA_CHECK_TRUE(containsText(fired[0].path, "index.html"));
    NOVA_CHECK_STR_EQ(fired[0].kind, "modified");
    NOVA_CHECK_EQ(changeCalls, 1);
    NOVA_CHECK_EQ(reloadCalls, 1);
    NOVA_CHECK_EQ(static_cast<long long>(dev.eventCount()), 1);
    NOVA_CHECK_TRUE(containsText(lastPath, "index.html"));

    // ---- SSE payload ----
    const std::string payload = dev.lastPayload();
    NOVA_CHECK_TRUE(containsText(payload, "event: reload"));
    NOVA_CHECK_TRUE(containsText(payload, "data: "));
    NOVA_CHECK_TRUE(containsText(payload, "index.html"));
    NOVA_CHECK_TRUE(containsText(payload, "retry: 1000"));
    const std::string explicitPayload = dev.ssePayload(fired);
    NOVA_CHECK_TRUE(containsText(explicitPayload, "\"event\":\"reload\""));

    // ---- routes: SSE endpoint + script ----
    Router router;
    dev.attach(router);
    Http::Response sse = send(router, "GET", "/__nova/dev");
    NOVA_CHECK_EQ(sse.status(), 200);
    NOVA_CHECK_STR_EQ(sse.header("Content-Type"), "text/event-stream");
    NOVA_CHECK_TRUE(containsText(sse.body(), "event: reload"));

    Http::Response script = send(router, "GET", "/__nova/dev.js");
    NOVA_CHECK_EQ(script.status(), 200);
    NOVA_CHECK_TRUE(containsText(script.body(), "EventSource"));
    NOVA_CHECK_TRUE(containsText(script.body(), "/__nova/dev"));

    const std::string snippet = DevServer::liveReloadScript();
    NOVA_CHECK_TRUE(containsText(snippet, "<script>"));
    NOVA_CHECK_TRUE(containsText(snippet, "location.reload"));
    NOVA_CHECK_TRUE(containsText(DevServer::liveReloadScript("/custom/dev"), "/custom/dev"));

    // ---- extension filter ----
    DevServer filtered(dir.string());
    filtered.setDebounceMs(0);
    filtered.setExtensions({".css"});
    NOVA_CHECK_EQ(static_cast<long long>(filtered.poll().size()), 0);      // snapshot
    writeFile(htmlPath, "one two three four five six");
    NOVA_CHECK_EQ(static_cast<long long>(filtered.poll().size()), 0);      // .html ignore
    writeFile(cssPath, "a{color:red}");
    std::vector<ChangeEvent> cssEvents = filtered.poll();
    NOVA_CHECK_EQ(static_cast<long long>(cssEvents.size()), 1);
    NOVA_CHECK_TRUE(containsText(cssEvents[0].path, "style.css"));

    // ---- debounce window ----
    DevServer slow(dir.string());
    slow.setDebounceMs(5000);
    NOVA_CHECK_EQ(static_cast<long long>(slow.poll().size()), 0);          // snapshot
    writeFile(htmlPath, "chhota");
    NOVA_CHECK_EQ(static_cast<long long>(slow.poll().size()), 0);          // window khatam nahi
    NOVA_CHECK_TRUE(slow.hasPending());
    NOVA_CHECK_EQ(static_cast<long long>(slow.eventCount()), 0);
    slow.setDebounceMs(0);
    std::vector<ChangeEvent> later = slow.poll();
    NOVA_CHECK_EQ(static_cast<long long>(later.size()), 1);
    NOVA_CHECK_FALSE(slow.hasPending());

    // ---- synthetic change (touch) ----
    DevServer manual(dir.string());
    manual.setDebounceMs(0);
    NOVA_CHECK_EQ(static_cast<long long>(manual.poll().size()), 0);
    std::vector<ChangeEvent> touched = manual.touch("kuch/file.txt");
    NOVA_CHECK_EQ(static_cast<long long>(touched.size()), 1);
    NOVA_CHECK_STR_EQ(touched[0].path, "kuch/file.txt");

    // ---- pehla SSE connection (kuch change hua hi nahi) ----
    DevServer fresh(dir.string());
    Router freshRouter;
    fresh.attach(freshRouter);
    Http::Response hello = send(freshRouter, "GET", "/__nova/dev");
    NOVA_CHECK_EQ(hello.status(), 200);
    NOVA_CHECK_TRUE(containsText(hello.body(), "event: hello"));

    // ---- background thread ----
    DevServer threaded(dir.string());
    threaded.setDebounceMs(0);
    threaded.setRecheckMs(10);
    NOVA_CHECK_TRUE(threaded.start());
    NOVA_CHECK_FALSE(threaded.start());                    // pehle se chal raha hai
    NOVA_CHECK_TRUE(threaded.isRunning());
    threaded.stop();
    NOVA_CHECK_FALSE(threaded.isRunning());

    fs::remove_all(dir, ec);
}

// ============================================================
//  Admin ke tests
// ============================================================

AdminResource postsResource()
{
    AdminResource posts("posts", "posts", "Posts");
    posts.column("title", "Title", AdminFieldType::Text).setRequired();
    posts.column("body", "Body", AdminFieldType::TextArea);
    posts.column("status", "Status", AdminFieldType::Select)
        .setOptions({{"draft", "Draft"}, {"live", "Live"}});
    posts.column("views", "Views", AdminFieldType::Number);
    posts.column("published", "Published", AdminFieldType::Bool);
    posts.searchable({"title", "body"});
    posts.sortable({"title", "views"});
    posts.setPerPage(2);
    posts.setDefaultSort("id", true);
    return posts;
}

void seedPosts(Connection& db)
{
    db.table("posts").insert(QueryRow{{"title", "First post"},
                                      {"body", "hello world"},
                                      {"status", "draft"},
                                      {"views", 5},
                                      {"published", 0}});
    db.table("posts").insert(QueryRow{{"title", "Second post"},
                                      {"body", "another body"},
                                      {"status", "live"},
                                      {"views", 12},
                                      {"published", 1}});
    db.table("posts").insert(QueryRow{{"title", "Third post"},
                                      {"body", "hello again"},
                                      {"status", "draft"},
                                      {"views", 3},
                                      {"published", 0}});
}

void testAdmin()
{
    Connection db;
    db.open(":memory:");
    db.exec("CREATE TABLE posts (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, body TEXT, "
            "status TEXT, views INTEGER DEFAULT 0, published INTEGER DEFAULT 0)");
    seedPosts(db);

    Router router;
    Admin admin(db, router);
    admin.setPrefix("/admin").setTitle("Nova Admin");
    AdminResource posts = postsResource();
    admin.add(posts);

    NOVA_CHECK_EQ(static_cast<long long>(admin.resources().size()), 1);
    NOVA_CHECK_STR_EQ(admin.prefix(), "/admin");
    NOVA_CHECK_TRUE(admin.findResource("posts") != nullptr);
    NOVA_CHECK_TRUE(admin.findResource("nope") == nullptr);
    NOVA_CHECK_STR_EQ(admin.basePath(posts), "/admin/posts");

    // ---- routes bane ----
    std::vector<std::string> patterns = admin.routePatterns();
    bool hasIndex = false;
    bool hasCreate = false;
    bool hasEdit = false;
    bool hasStore = false;
    bool hasUpdate = false;
    bool hasDelete = false;
    for (const std::string& pattern : patterns) {
        if (pattern == "GET /admin/posts") hasIndex = true;
        if (pattern == "GET /admin/posts/create") hasCreate = true;
        if (pattern == "GET /admin/posts/{id}/edit") hasEdit = true;
        if (pattern == "POST /admin/posts") hasStore = true;
        if (pattern == "POST /admin/posts/{id}") hasUpdate = true;
        if (pattern == "POST /admin/posts/{id}/delete") hasDelete = true;
    }
    NOVA_CHECK_TRUE(hasIndex);
    NOVA_CHECK_TRUE(hasCreate);
    NOVA_CHECK_TRUE(hasEdit);
    NOVA_CHECK_TRUE(hasStore);
    NOVA_CHECK_TRUE(hasUpdate);
    NOVA_CHECK_TRUE(hasDelete);

    // ---- index: paginated table ----
    Http::Response index = send(router, "GET", "/admin/posts");
    NOVA_CHECK_EQ(index.status(), 200);
    NOVA_CHECK_TRUE(containsText(index.header("Content-Type"), "text/html"));
    NOVA_CHECK_TRUE(containsText(index.body(), "<table"));
    NOVA_CHECK_TRUE(containsText(index.body(), "Third post"));
    NOVA_CHECK_TRUE(containsText(index.body(), "Second post"));     // perPage 2, id desc -> 3,2
    NOVA_CHECK_FALSE(containsText(index.body(), "First post"));     // page 1 me nahi
    NOVA_CHECK_TRUE(containsText(index.body(), "3 record"));
    NOVA_CHECK_TRUE(containsText(index.body(), "/admin/posts/3/edit"));

    // page 2
    Http::Response page2 = send(router, "GET", "/admin/posts?page=2");
    NOVA_CHECK_EQ(page2.status(), 200);
    NOVA_CHECK_TRUE(containsText(page2.body(), "First post"));
    NOVA_CHECK_FALSE(containsText(page2.body(), "Third post"));

    // search
    Http::Response search = send(router, "GET", "/admin/posts?q=hello");
    NOVA_CHECK_EQ(search.status(), 200);
    NOVA_CHECK_TRUE(containsText(search.body(), "First post"));
    NOVA_CHECK_TRUE(containsText(search.body(), "Third post"));
    NOVA_CHECK_FALSE(containsText(search.body(), "Second post"));

    // sort by views asc
    Http::Response sorted = send(router, "GET", "/admin/posts?sort=views&dir=asc");
    NOVA_CHECK_EQ(sorted.status(), 200);
    NOVA_CHECK_TRUE(sorted.body().find("Third post") < sorted.body().find("Second post"));

    // galat sort column -> default (id) par wapas
    Http::Response badSort = send(router, "GET", "/admin/posts?sort=title;DROP TABLE posts");
    NOVA_CHECK_EQ(badSort.status(), 200);
    NOVA_CHECK_TRUE(containsText(badSort.body(), "Third post"));

    // ---- create form ----
    Http::Response form = send(router, "GET", "/admin/posts/create");
    NOVA_CHECK_EQ(form.status(), 200);
    NOVA_CHECK_TRUE(containsText(form.body(), "<form"));
    NOVA_CHECK_TRUE(containsText(form.body(), "name=\"title\""));
    NOVA_CHECK_TRUE(containsText(form.body(), "<select"));
    NOVA_CHECK_TRUE(containsText(form.body(), "type=\"checkbox\""));

    // ---- store (valid) ----
    Http::Response created = sendForm(router, "POST", "/admin/posts",
                                      "title=Fourth+post&body=hello+new&status=live&views=7&published=1");
    NOVA_CHECK_EQ(created.status(), 302);
    NOVA_CHECK_STR_EQ(created.header("Location"), "/admin/posts");
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 4);
    ResultSet inserted = db.table("posts").where("title", "Fourth post").get();
    NOVA_CHECK_EQ(static_cast<long long>(inserted.rowCount()), 1);
    NOVA_CHECK_EQ(inserted.row(0).getInt("views"), 7);
    NOVA_CHECK_STR_EQ(inserted.row(0).getString("status"), "live");
    NOVA_CHECK_EQ(inserted.row(0).getInt("published"), 1);

    // ---- store (validation fail) ----
    Http::Response invalid = sendForm(router, "POST", "/admin/posts", "title=&body=x&status=draft");
    NOVA_CHECK_EQ(invalid.status(), 422);
    NOVA_CHECK_TRUE(containsText(invalid.body(), "Title zaroori hai"));
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 4);

    // select me na ho aisi value
    Http::Response badOption = sendForm(router, "POST", "/admin/posts",
                                        "title=Bad&status=kuch_bhi");
    NOVA_CHECK_EQ(badOption.status(), 422);

    // ---- edit form ----
    Http::Response edit = send(router, "GET", "/admin/posts/1/edit");
    NOVA_CHECK_EQ(edit.status(), 200);
    NOVA_CHECK_TRUE(containsText(edit.body(), "First post"));
    NOVA_CHECK_TRUE(containsText(edit.body(), "/admin/posts/1"));
    Http::Response missingEdit = send(router, "GET", "/admin/posts/999/edit");
    NOVA_CHECK_EQ(missingEdit.status(), 404);

    // ---- update ----
    Http::Response updated = sendForm(router, "POST", "/admin/posts/1",
                                      "title=First+updated&body=badla&status=live&views=99&published=1");
    NOVA_CHECK_EQ(updated.status(), 302);
    ResultSet after = db.table("posts").where("id", 1).get();
    NOVA_CHECK_STR_EQ(after.row(0).getString("title"), "First updated");
    NOVA_CHECK_EQ(after.row(0).getInt("views"), 99);
    NOVA_CHECK_STR_EQ(after.row(0).getString("status"), "live");

    // update with missing required field -> 422, DB waisa hi
    Http::Response badUpdate = sendForm(router, "POST", "/admin/posts/1", "title=&status=live");
    NOVA_CHECK_EQ(badUpdate.status(), 422);
    NOVA_CHECK_STR_EQ(db.table("posts").where("id", 1).get().row(0).getString("title"), "First updated");

    // ---- destroy ----
    Http::Response destroyed = sendForm(router, "POST", "/admin/posts/1/delete", "");
    NOVA_CHECK_EQ(destroyed.status(), 302);
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 3);
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").where("id", 1).get().rowCount()), 0);

    // ---- HTML escape ----
    NOVA_CHECK_STR_EQ(Admin::escapeHtml("<script>&\""), "&lt;script&gt;&amp;&quot;");
}

void testAdminApi()
{
    Connection db;
    db.open(":memory:");
    db.exec("CREATE TABLE posts (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, body TEXT, "
            "status TEXT, views INTEGER DEFAULT 0, published INTEGER DEFAULT 0)");
    seedPosts(db);

    Router router;
    Admin admin(db, router);
    admin.setPrefix("/admin").setApiMode(true);
    admin.add(postsResource());

    // ---- API routes bane ----
    std::vector<std::string> patterns = admin.routePatterns();
    bool hasApiIndex = false;
    bool hasApiStore = false;
    bool hasApiShow = false;
    bool hasApiUpdate = false;
    bool hasApiDelete = false;
    for (const std::string& pattern : patterns) {
        if (pattern == "GET /admin/api/posts") hasApiIndex = true;
        if (pattern == "POST /admin/api/posts") hasApiStore = true;
        if (pattern == "GET /admin/api/posts/{id}") hasApiShow = true;
        if (pattern == "PUT /admin/api/posts/{id}") hasApiUpdate = true;
        if (pattern == "DELETE /admin/api/posts/{id}") hasApiDelete = true;
    }
    NOVA_CHECK_TRUE(hasApiIndex);
    NOVA_CHECK_TRUE(hasApiStore);
    NOVA_CHECK_TRUE(hasApiShow);
    NOVA_CHECK_TRUE(hasApiUpdate);
    NOVA_CHECK_TRUE(hasApiDelete);
    NOVA_CHECK_STR_EQ(admin.apiPath(*admin.findResource("posts")), "/admin/api/posts");

    // ---- list ----
    Http::Response list = send(router, "GET", "/admin/api/posts?per_page=2");
    NOVA_CHECK_EQ(list.status(), 200);
    NOVA_CHECK_TRUE(containsText(list.header("Content-Type"), "application/json"));
    Json listBody;
    NOVA_CHECK_TRUE(Json::tryParse(list.body(), listBody));
    NOVA_CHECK_TRUE(listBody["success"].toBool());
    NOVA_CHECK_EQ(listBody["total"].toInt(), 3);
    NOVA_CHECK_EQ(static_cast<long long>(listBody["data"].size()), 2);

    // ---- show ----
    Http::Response show = send(router, "GET", "/admin/api/posts/1");
    NOVA_CHECK_EQ(show.status(), 200);
    Json showBody;
    NOVA_CHECK_TRUE(Json::tryParse(show.body(), showBody));
    NOVA_CHECK_STR_EQ(showBody["data"]["title"].asString(), "First post");
    NOVA_CHECK_EQ(showBody["data"]["views"].toInt(), 5);
    NOVA_CHECK_EQ(send(router, "GET", "/admin/api/posts/999").status(), 404);

    // ---- create (JSON body) ----
    Http::Response apiCreated = sendJson(router, "POST", "/admin/api/posts",
                                         "{\"title\":\"API post\",\"body\":\"json body\","
                                         "\"status\":\"draft\",\"views\":4,\"published\":true}");
    NOVA_CHECK_EQ(apiCreated.status(), 201);
    Json createdBody;
    NOVA_CHECK_TRUE(Json::tryParse(apiCreated.body(), createdBody));
    NOVA_CHECK_TRUE(createdBody["success"].toBool());
    NOVA_CHECK_EQ(createdBody["id"].toInt(), 4);
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 4);
    NOVA_CHECK_EQ(db.table("posts").where("id", 4).get().row(0).getInt("published"), 1);

    // ---- create (validation fail) ----
    Http::Response apiInvalid = sendJson(router, "POST", "/admin/api/posts", "{\"title\":\"\"}");
    NOVA_CHECK_EQ(apiInvalid.status(), 422);
    Json invalidBody;
    NOVA_CHECK_TRUE(Json::tryParse(apiInvalid.body(), invalidBody));
    NOVA_CHECK_FALSE(invalidBody["success"].toBool());

    // ---- update ----
    Http::Response apiUpdated = sendJson(router, "PUT", "/admin/api/posts/4",
                                         "{\"title\":\"API updated\",\"body\":\"x\","
                                         "\"status\":\"live\",\"views\":8,\"published\":false}");
    NOVA_CHECK_EQ(apiUpdated.status(), 200);
    ResultSet afterUpdate = db.table("posts").where("id", 4).get();
    NOVA_CHECK_STR_EQ(afterUpdate.row(0).getString("title"), "API updated");
    NOVA_CHECK_EQ(afterUpdate.row(0).getInt("published"), 0);

    // ---- delete ----
    Http::Response apiDeleted = sendJson(router, "DELETE", "/admin/api/posts/4", "");
    NOVA_CHECK_EQ(apiDeleted.status(), 200);
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 3);
    NOVA_CHECK_EQ(sendJson(router, "DELETE", "/admin/api/posts/4", "").status(), 404);

    // ---- HTML routes bhi kaam karte hain (API mode me bhi) ----
    Http::Response html = send(router, "GET", "/admin/posts");
    NOVA_CHECK_EQ(html.status(), 200);
    NOVA_CHECK_TRUE(containsText(html.body(), "<table"));
}

void testAdminCsrf()
{
    Connection db;
    db.open(":memory:");
    db.exec("CREATE TABLE posts (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, body TEXT, "
            "status TEXT, views INTEGER DEFAULT 0, published INTEGER DEFAULT 0)");
    seedPosts(db);

    SessionStore sessions;
    Csrf csrf(sessions);

    Router router;
    Admin admin(db, router);
    admin.setPrefix("/secure").setCsrf(csrf);
    admin.add(postsResource());

    Session& session = sessions.create();
    const std::string sessionId = session.id();
    const std::string cookieName = sessions.cookieName();
    const std::string token = csrf.token(session);
    NOVA_CHECK_TRUE(!token.empty());

    // form me hidden field aata hai
    Http::Request formRequest = Http::Request::create("GET", "/secure/posts/create");
    formRequest.setCookie(cookieName, sessionId);
    Http::Response formResponse;
    router.handle(formRequest, formResponse);
    NOVA_CHECK_EQ(formResponse.status(), 200);
    NOVA_CHECK_TRUE(containsText(formResponse.body(), "_token"));
    NOVA_CHECK_TRUE(containsText(formResponse.body(), token));

    // bina token -> 419
    Http::Request noToken = Http::Request::create("POST", "/secure/posts");
    noToken.setHeader("Content-Type", "application/x-www-form-urlencoded");
    noToken.setBody("title=Nope&status=draft");
    noToken.setCookie(cookieName, sessionId);
    Http::Response noTokenResponse;
    router.handle(noToken, noTokenResponse);
    NOVA_CHECK_EQ(noTokenResponse.status(), 419);
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 3);

    // token ke saath -> 302
    Http::Request withToken = Http::Request::create("POST", "/secure/posts");
    withToken.setHeader("Content-Type", "application/x-www-form-urlencoded");
    withToken.setBody("title=Csrf+ok&body=b&status=draft&_token=" + token);
    withToken.setCookie(cookieName, sessionId);
    Http::Response withTokenResponse;
    router.handle(withToken, withTokenResponse);
    NOVA_CHECK_EQ(withTokenResponse.status(), 302);
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 4);

    // delete bhi CSRF ke bina nahi
    Http::Request deleteNoToken = Http::Request::create("POST", "/secure/posts/1/delete");
    deleteNoToken.setCookie(cookieName, sessionId);
    Http::Response deleteNoTokenResponse;
    router.handle(deleteNoToken, deleteNoTokenResponse);
    NOVA_CHECK_EQ(deleteNoTokenResponse.status(), 419);
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 4);

    // X-CSRF-Token header se bhi chalta hai
    Http::Request headerToken = Http::Request::create("POST", "/secure/posts/1/delete");
    headerToken.setHeader("X-CSRF-Token", token);
    headerToken.setCookie(cookieName, sessionId);
    Http::Response headerTokenResponse;
    router.handle(headerToken, headerTokenResponse);
    NOVA_CHECK_EQ(headerTokenResponse.status(), 302);
    NOVA_CHECK_EQ(static_cast<long long>(db.table("posts").count()), 3);
}

} // namespace

NOVA_TEST_MAIN("nova::App (Section K chunk 6)")
{
    testContainer();
    testPlugin();
    testDevServer();
    testAdmin();
    testAdminApi();
    testAdminCsrf();
}
NOVA_TEST_END();
