#pragma once

// ============================================================
//  <nova/DevServer.hpp> — dev server ka hot reload
//
//      #include <nova/DevServer.hpp>
//
//      nova::Router router;
//      nova::DevServer dev("public");              // is folder ko dekho
//      dev.setEndpoint("/__nova/dev")              // SSE endpoint (default yahi)
//         .setDebounceMs(150)                      // 150ms ke andar ke changes ek event
//         .onChange([](const nova::ChangeEvent& e) {
//              // rebuild / restart yahan
//          });
//      dev.attach(router);                         // SSE + script route add
//
//      // page ke HTML ke ant me daalo:
//      res.setBody(html + nova::DevServer::liveReloadScript());
//
//      // poll loop (ya dev.start() se background thread):
//      while (true) { dev.poll(); std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
//
//  Kaise chalta hai:
//      * folder ka snapshot nova::FileWatcher se poll hota hai (mtime + size,
//        koi OS API nahi — Windows par bhi chalta hai).
//      * jo changes debounce window me aate hain wo ek hi "reload" event bante hain.
//      * browser EventSource se /__nova/dev par juda rehta hai; wo endpoint
//        text/event-stream me "event: reload" bhejta hai (latest event + retry:).
//        EventSource khud reconnect karta rehta hai, isliye connection band hone
//        par browser dobara judta hai aur naya event le leta hai.
// ============================================================

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <nova/File/FileWatcher.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>

namespace nova {

// Ek badlav (ek file).
struct ChangeEvent {
    std::string path;        // jo file badli
    std::string kind;        // "created" | "modified" | "deleted"
    long long timeMs = 0;    // epoch ms
};

// ============================================================
//  nova::DevServer
// ============================================================
class DevServer {
public:
    using ChangeHandler = std::function<void(const ChangeEvent&)>;
    using ReloadHandler = std::function<void(const std::vector<ChangeEvent>&)>;

    explicit DevServer(const std::string& watchDirectory = "");
    ~DevServer();

    DevServer(const DevServer&) = delete;
    DevServer& operator=(const DevServer&) = delete;

    // ---- config (chainable) ----
    DevServer& setWatchDirectory(const std::string& directory);
    DevServer& setEndpoint(const std::string& path);              // default "/__nova/dev"
    DevServer& setScriptPath(const std::string& path);            // default "/__nova/dev.js"
    DevServer& setDebounceMs(int milliseconds);                   // default 150 (0 = turant)
    DevServer& setExtensions(std::vector<std::string> extensions);  // khaali = sab files
    DevServer& setRecursive(bool on);                             // default true
    DevServer& setRecheckMs(int milliseconds);                    // background thread ka interval

    const std::string& endpoint() const { return endpoint_; }
    const std::string& scriptPath() const { return scriptPath_; }
    const std::string& watchDirectory() const { return watchDir_; }
    int debounceMs() const { return debounceMs_; }

    // ---- hooks ----
    DevServer& onChange(ChangeHandler callback);       // har change par
    DevServer& onReload(ReloadHandler callback);       // ek debounce ke baad (batch)

    // ---- routes ----
    void attach(Router& router);                       // SSE endpoint + script route
    // page me daalne wala snippet — EventSource kholta hai, reload par page refresh
    static std::string liveReloadScript(const std::string& endpoint = "/__nova/dev");
    std::string script() const { return liveReloadScript(endpoint_); }

    // ---- polling (manual) ----
    std::vector<ChangeEvent> poll();                   // ek scan; jo fire hua wo return
    std::vector<ChangeEvent> pollFor(int milliseconds);  // jab tak kuch fire na ho ya time khatam
    std::vector<ChangeEvent> touch(const std::string& path);   // nakli change (build tool / test)

    // ---- SSE ----
    std::string ssePayload(const std::vector<ChangeEvent>& events) const;
    const std::string& lastPayload() const { return lastPayload_; }
    long long eventCount() const;                      // kitni baar reload fire hua
    bool hasPending() const;

    // ---- background thread ----
    bool start();
    void stop();
    bool isRunning() const { return running_.load(); }

private:
    void ensureWatcher();
    bool accepted(const std::string& path) const;
    void queue(const std::string& path, const std::string& kind);
    std::vector<ChangeEvent> tick(bool force, const std::string& syntheticPath);
    std::string buildPayload(const std::vector<ChangeEvent>& events) const;
    void handleSse(const Http::Request& request, Http::Response& response);

    std::string watchDir_;
    std::string endpoint_ = "/__nova/dev";
    std::string scriptPath_ = "/__nova/dev.js";
    int debounceMs_ = 150;
    int recheckMs_ = 100;
    bool recursive_ = true;
    std::vector<std::string> extensions_;

    FileWatcher watcher_;
    bool watcherReady_ = false;

    std::vector<ChangeEvent> pending_;
    long long pendingSinceMs_ = 0;
    std::string lastPayload_;
    long long eventCount_ = 0;

    ChangeHandler onChange_;
    ReloadHandler onReload_;

    mutable std::mutex mutex_;
    std::thread thread_;
    std::atomic<bool> running_{false};
};

} // namespace nova
