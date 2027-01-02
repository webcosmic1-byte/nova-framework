// ============================================================
//  example: nova::Live transport (LiveServer) — chalta hua chhota server
//
//  Chalao:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build --target example_live_server
//      ./build/example_live_server            # http://127.0.0.1:8080
//
//  Kya milta hai:
//      GET  /                  -> ek chhota page (live.js + wire component)
//      POST /live/message      -> wire request JSON -> components envelope
//      POST /live/upload       -> multipart upload -> temp-file descriptor
//      GET  /live/live.js      -> nova::Live::script()
//      WS   /live/ws           -> har text message = wire request JSON
//
//  NOTE: is example me component ka engine chhota-sa haath se likha hai
//  (setUpdateHandler / setRenderHandler). Asli app me ye do handlers mat
//  lagao — default handlers nova::Live::handleUpdate() + LiveRegistry
//  (i.e. aapka asli component) use karte hain. Dekho docs/live-core.md.
// ============================================================

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include <nova/Encoding/Base64.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Live/Server.hpp>

using nova::Http::Request;
using nova::Http::Response;
using nova::Json;
using nova::Live::LiveServer;

namespace {

const char* kCsrfToken = "demo-csrf-token";   // asli app me session ke saath banao (nova::Csrf)

// ---- demo component: counter ----
// snapshot = {"data":{"count":N},"memo":{"id","name","path","method","checksum"}}

std::string checksumFor(const Json& data)
{
    return "demo:" + data.dump();   // asli app me ye kaam core component karta hai
}

bool demoUpdate(const Json& snapshotJson, const Json& updates, const Json& calls,
                Json& outSnapshot, Json& outEffects)
{
    if (!snapshotJson.isObject() || !snapshotJson.contains("memo")
        || !snapshotJson.contains("data")) {
        return false;
    }
    Json data = snapshotJson["data"];
    Json memo = snapshotJson["memo"];
    if (memo.value("checksum", Json("")).asString() != checksumFor(data)) return false;   // -> 419

    if (updates.isObject()) {
        const std::vector<std::pair<std::string, Json>> items = updates.items();
        for (const auto& item : items) data[item.first] = item.second;
    }

    Json errors = Json::object();
    if (calls.isArray()) {
        const std::vector<Json> list = calls.getArray();
        for (const Json& call : list) {
            const std::string method = call.value("method", Json("")).asString();
            if (method == "increment") data["count"] = data.value("count", Json(0)).toLong() + 1;
            else if (method == "decrement") data["count"] = data.value("count", Json(0)).toLong() - 1;
            else errors["__live"] = Json::array({Json("unknown method: " + method)});
        }
    }

    memo["checksum"] = checksumFor(data);
    outSnapshot = Json::object();
    outSnapshot["data"] = data;
    outSnapshot["memo"] = memo;

    outEffects = Json::object();
    outEffects["dispatches"] = Json::array();
    outEffects["returns"] = Json::array();
    outEffects["redirect"] = Json();
    outEffects["errors"] = errors;
    return true;
}

std::string demoRender(const Json& snapshotJson)
{
    const Json data = snapshotJson.value("data", Json::object());
    const long long count = data.value("count", Json(0)).toLong();
    return "<div wire:id=\"counter-1\" wire:name=\"counter\"><span class=\"count\">count: "
           + std::to_string(count) + "</span></div>";
}

// pehla snapshot banao (asli app me component ka snapshotJson() aata hai)
std::string demoSnapshot(long long count)
{
    Json data = Json::object();
    data["count"] = count;

    Json memo = Json::object();
    memo["id"] = "counter-1";
    memo["name"] = "counter";
    memo["path"] = "/";
    memo["method"] = "GET";
    memo["checksum"] = checksumFor(data);

    Json snapshot = Json::object();
    snapshot["data"] = data;
    snapshot["memo"] = memo;
    return nova::Base64::encode(snapshot.dump());
}

} // namespace

int main(int argc, char** argv)
{
    const int port = argc > 1 ? std::atoi(argv[1]) : 8080;

    // ---- transport ----
    LiveServer live;
    live.setPrefix("/live")                       // default hi hai
        .setCsrfToken(kCsrfToken)                 // CSRF on (token ke bina fail-closed)
        .setUploadDir("storage/live-uploads")     // uploads yahan jaate hain
        .setMaxUploadBytes(2u * 1024u * 1024u)    // 2 MB se bada -> 413
        .setRateLimit(120, 60)                    // 60 second me 120 request -> 429
        .setUpdateHandler(&demoUpdate)            // asli app me ye line hata do (default = core)
        .setRenderHandler(&demoRender);

    // ---- routes ----
    nova::Router router;
    live.registerRoutes(router);                  // /live/message, /live/upload, /live/live.js

    router.get("/", [](const Request&, Response& res) {
        const std::string snapshot = demoSnapshot(0);
        res.setHeader("Content-Type", "text/html; charset=utf-8");
        res.setBody(
            "<!doctype html>\n<html><head><meta charset=\"utf-8\"><title>nova::Live demo</title></head>\n"
            "<body>\n"
            "  <h1>nova::Live demo</h1>\n"
            "  <div wire:id=\"counter-1\" wire:snapshot=\"" + snapshot + "\" wire:name=\"counter\">\n"
            "    <span class=\"count\">count: 0</span>\n"
            "    <button wire:click=\"increment\">+1</button>\n"
            "  </div>\n"
            "  <script src=\"/live/live.js\"></script>\n"
            "  <script>window.NovaLive = window.NovaLive || {uri: '/live/message',"
            " csrf: '" + std::string(kCsrfToken) + "'};</script>\n"
            "</body></html>\n");
    });

    // ---- server ----
    nova::Server server(router);
    server.setHost("127.0.0.1").setPort(port);
    live.mount(server);                           // websocket (/live/ws) bhi lag jaata hai

    std::cout << "nova::Live demo -> http://127.0.0.1:" << port << "\n"
              << "  GET  /              (page)\n"
              << "  GET  /live/live.js  (client script)\n"
              << "  POST /live/message  (wire JSON)\n"
              << "  POST /live/upload   (multipart)\n"
              << "  WS   /live/ws       (wire JSON per message)\n"
              << "  CSRF token: " << kCsrfToken << "\n"
              << "Ctrl+C se band karo.\n"
              << std::flush;

    if (!server.start()) {                        // blocking
        std::cerr << "server start nahi hua: " << server.lastError() << "\n";
        return 1;
    }
    return 0;
}
