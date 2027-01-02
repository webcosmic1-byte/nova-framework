// ============================================================
//  nova::Live::LiveServer + HtmlDiff self-check
//
//  Offline + deterministic: koi network nahi (127.0.0.1 loopback chhod kar),
//  koi time-dependent check nahi. Component engine fake hai (setUpdateHandler /
//  setRenderHandler se) — transport ka apna kaam (CSRF, rate limit, upload,
//  envelope, 419/400/413/429) isi se test hota hai.
// ============================================================

#include <nova/Live/Diff.hpp>
#include <nova/Live/Server.hpp>

#include <nova/Encoding/Base64.hpp>
#include <nova/Live/Assets.hpp>
#include <nova/Http/Multipart.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Storage/Upload.hpp>
#include <nova/Test.hpp>

#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

using namespace nova;
using nova::Http::Request;
using nova::Http::Response;
using nova::Live::HtmlChange;
using nova::Live::HtmlDiff;
using nova::Live::LiveServer;

namespace {

// ---- fake component engine (deterministic; core agent ka asli engine
//      setUpdateHandler/setRenderHandler se replace ho jaata hai) ----

std::string checksumFor(const Json& data)
{
    return "cs:" + data.dump();
}

std::string makeSnapshot(const std::string& name, const Json& data)
{
    Json memo = Json::object();
    memo["id"] = "c1";
    memo["name"] = name;
    memo["path"] = "/";
    memo["method"] = "GET";
    memo["checksum"] = checksumFor(data);

    Json snapshot = Json::object();
    snapshot["data"] = data;
    snapshot["memo"] = memo;
    return Base64::encode(snapshot.dump());
}

bool fakeUpdate(const Json& snapshotJson, const Json& updates, const Json& calls,
                Json& outSnapshot, Json& outEffects)
{
    if (!snapshotJson.isObject() || !snapshotJson.contains("memo")
        || !snapshotJson.contains("data")) {
        return false;
    }
    Json data = snapshotJson["data"];
    Json memo = snapshotJson["memo"];

    // checksum galat -> invalid snapshot (transport 419 bhejta hai)
    if (memo.value("checksum", Json("")).asString() != checksumFor(data)) return false;

    if (updates.isObject()) {
        const std::vector<std::pair<std::string, Json>> items = updates.items();
        for (const auto& item : items) data[item.first] = item.second;
    }

    Json errors = Json::object();
    if (calls.isArray()) {
        const std::vector<Json> list = calls.getArray();
        for (const Json& call : list) {
            const std::string method = call.value("method", Json("")).asString();
            const Json params = call.value("params", Json::array());
            if (method == "increment") {
                data["count"] = data.value("count", Json(0)).toLong() + 1;
            } else if (method == "setTotal") {
                const std::vector<Json> args = params.isArray() ? params.getArray() : std::vector<Json>();
                if (!args.empty()) data["total"] = args[0];
            } else if (method == "boom") {
                throw std::runtime_error("boom from action");   // action ne throw kiya
            } else {
                errors["__live"] = Json::array({Json("unknown method: " + method)});
            }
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

std::string fakeRender(const Json& snapshotJson)
{
    const Json memo = snapshotJson.value("memo", Json::object());
    const Json data = snapshotJson.value("data", Json::object());
    const std::string name = memo.value("name", Json("")).asString();

    if (name == "counter") {
        return "<div wire:id=\"c1\" wire:name=\"counter\"><span class=\"count\">count: "
               + std::to_string(data.value("count", Json(0)).toLong()) + "</span></div>";
    }
    if (name == "list") {
        std::string html = "<ul wire:id=\"l1\" wire:name=\"list\">";
        for (int i = 0; i < 40; ++i) {
            html += "<li class=\"row\">row number " + std::to_string(i)
                    + " with some padding text</li>";
        }
        html += "<li class=\"total\">total: "
                + std::to_string(data.value("total", Json(0)).toLong()) + "</li></ul>";
        return html;
    }
    return "";
}

LiveServer makeLive()
{
    LiveServer live;
    live.setCsrfToken("test-csrf-token");
    live.setUpdateHandler(&fakeUpdate);
    live.setRenderHandler(&fakeRender);
    return live;
}

// ---- wire helpers ----

Json counterData(long long count)
{
    Json data = Json::object();
    data["count"] = count;
    return data;
}

Json wireRequest(const std::string& snapshot, const Json& updates, const Json& calls,
                 const std::string& token)
{
    Json component = Json::object();
    component["snapshot"] = snapshot;
    component["updates"] = updates;
    component["calls"] = calls;

    Json components = Json::array();
    components.pushBack(component);

    Json out = Json::object();
    out["_token"] = token;
    out["components"] = components;
    return out;
}

Response postMessage(LiveServer& live, const Json& payload)
{
    Request req = Request::create("POST", live.messagePath());
    req.setHeader("Content-Type", "application/json");
    req.setBody(payload.dump());
    Response res;
    live.handleMessage(req, res);
    return res;
}

Response postRaw(LiveServer& live, const std::string& body, const std::string& contentType)
{
    Request req = Request::create("POST", live.messagePath());
    req.setHeader("Content-Type", contentType);
    req.setBody(body);
    Response res;
    live.handleMessage(req, res);
    return res;
}

Json bodyJson(const Response& res)
{
    Json out;
    if (!Json::tryParse(res.body(), out)) return Json::object();
    return out;
}

std::string firstComponentError(const Json& body)
{
    const Json components = body.value("components", Json::array());
    if (!components.isArray() || components.empty()) return "";
    const Json entry = components[0];
    const Json effects = entry.value("effects", Json::object());
    const Json errors = effects.value("errors", Json::object());
    const Json live = errors.value("__live", Json::array());
    if (!live.isArray() || live.empty()) return "";
    return live[0].asString();
}

// ---- multipart body banane ka helper ----

std::string multipartBody(const std::string& boundary, const std::string& snapshot,
                          const std::string& property, const std::string& token,
                          const std::string& filename, const std::string& fileBytes)
{
    std::string body;
    body += "--" + boundary + "\r\n";
    body += "Content-Disposition: form-data; name=\"_token\"\r\n\r\n" + token + "\r\n";
    body += "--" + boundary + "\r\n";
    body += "Content-Disposition: form-data; name=\"snapshot\"\r\n\r\n" + snapshot + "\r\n";
    body += "--" + boundary + "\r\n";
    body += "Content-Disposition: form-data; name=\"property\"\r\n\r\n" + property + "\r\n";
    body += "--" + boundary + "\r\n";
    body += "Content-Disposition: form-data; name=\"file\"; filename=\"" + filename + "\"\r\n";
    body += "Content-Type: image/png\r\n\r\n" + fileBytes + "\r\n";
    body += "--" + boundary + "--\r\n";
    return body;
}

Response postUpload(LiveServer& live, const std::string& body, const std::string& boundary)
{
    Request req = Request::create("POST", live.uploadPath());
    req.setHeader("Content-Type", "multipart/form-data; boundary=" + boundary);
    req.setBody(body);
    Response res;
    live.handleUpload(req, res);
    return res;
}

// ---- loopback HTTP (asli socket, ek hi request) ----

std::string sendRaw(int port, const std::string& rawRequest)
{
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) return "";
#else
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return "";
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
#if defined(_WIN32)
        ::closesocket(fd);
        WSACleanup();
#else
        ::close(fd);
#endif
        return "";
    }

    ::send(fd, rawRequest.data(), static_cast<int>(rawRequest.size()), 0);

    // Keep-alive on hai, isliye EOF ka intezaar nahi — Content-Length jitna
    // body aa gaya to response poora hai.
    std::string out;
    char buffer[4096];
    while (true) {
        const int n = static_cast<int>(::recv(fd, buffer, sizeof(buffer), 0));
        if (n <= 0) break;
        out.append(buffer, static_cast<std::size_t>(n));

        const std::size_t sep = out.find("\r\n\r\n");
        if (sep != std::string::npos) {
            const std::size_t cl = out.find("Content-Length: ");
            if (cl != std::string::npos && cl < sep) {
                const std::size_t eol = out.find("\r\n", cl);
                if (eol != std::string::npos) {
                    std::size_t len = 0;
                    for (std::size_t k = cl + 16; k < eol && out[k] >= '0' && out[k] <= '9'; ++k) {
                        len = len * 10 + static_cast<std::size_t>(out[k] - '0');
                    }
                    if (out.size() >= sep + 4 + len) break;
                }
            }
        }
    }

#if defined(_WIN32)
    ::closesocket(fd);
    WSACleanup();
#else
    ::close(fd);
#endif
    return out;
}

std::string bodyOf(const std::string& rawResponse)
{
    const std::size_t sep = rawResponse.find("\r\n\r\n");
    return sep == std::string::npos ? std::string() : rawResponse.substr(sep + 4);
}

} // namespace

NOVA_TEST_MAIN("nova::Live transport (LiveServer + HtmlDiff)")
{
    // ============================================================
    //  1. message round-trip: update + call -> naya snapshot + html
    // ============================================================
    {
        LiveServer live = makeLive();

        const std::string snapshot = makeSnapshot("counter", counterData(0));
        Json updates = Json::object();
        updates["label"] = "hello";

        Json calls = Json::array();
        Json call = Json::object();
        call["method"] = "increment";
        call["params"] = Json::array();
        calls.pushBack(call);

        const Response res = postMessage(live, wireRequest(snapshot, updates, calls, "test-csrf-token"));
        NOVA_CHECK_EQ(res.status(), 200);

        const Json body = bodyJson(res);
        const Json components = body.value("components", Json::array());
        NOVA_CHECK_EQ(components.size(), static_cast<std::size_t>(1));

        const Json entry = components[0];
        NOVA_CHECK_TRUE(entry.value("snapshot", Json()).isString());

        const std::string newSnapshotText = entry.value("snapshot", Json("")).asString();
        NOVA_CHECK_TRUE(!newSnapshotText.empty());

        std::string decoded;
        NOVA_CHECK_TRUE(Base64::tryDecode(newSnapshotText, decoded));
        Json newSnapshot;
        NOVA_CHECK_TRUE(Json::tryParse(decoded, newSnapshot));
        NOVA_CHECK_EQ(newSnapshot["data"].value("count", Json(0)).toLong(), 1);
        NOVA_CHECK_STR_EQ(newSnapshot["data"].value("label", Json("")).asString(), "hello");

        const Json effects = entry.value("effects", Json::object());
        NOVA_CHECK_TRUE(effects.value("html", Json()).isString());
        NOVA_CHECK_TRUE(effects.value("html", Json("")).asString().find("count: 1") != std::string::npos);
        NOVA_CHECK_TRUE(effects.contains("dispatches"));
        NOVA_CHECK_TRUE(effects.contains("returns"));
        NOVA_CHECK_TRUE(effects.contains("redirect"));
        NOVA_CHECK_TRUE(effects.contains("errors"));
        NOVA_CHECK_TRUE(effects.value("redirect", Json("x")).isNull());
        NOVA_CHECK_EQ(effects.value("errors", Json::object()).size(), static_cast<std::size_t>(0));

        // chhote HTML me diff bada padta hai -> "diff" key nahi aani chahiye
        NOVA_CHECK_FALSE(effects.contains("diff"));
    }

    // ============================================================
    //  2. ek hi request me do components
    // ============================================================
    {
        LiveServer live = makeLive();

        Json components = Json::array();
        for (int i = 0; i < 2; ++i) {
            Json entry = Json::object();
            entry["snapshot"] = makeSnapshot("counter", counterData(i));
            entry["updates"] = Json::object();
            Json calls = Json::array();
            Json call = Json::object();
            call["method"] = "increment";
            call["params"] = Json::array();
            calls.pushBack(call);
            entry["calls"] = calls;
            components.pushBack(entry);
        }
        Json payload = Json::object();
        payload["_token"] = "test-csrf-token";
        payload["components"] = components;

        const Response res = postMessage(live, payload);
        NOVA_CHECK_EQ(res.status(), 200);
        const Json body = bodyJson(res);
        NOVA_CHECK_EQ(body.value("components", Json::array()).size(), static_cast<std::size_t>(2));
    }

    // ============================================================
    //  3. galat snapshot / checksum -> 419
    // ============================================================
    {
        LiveServer live = makeLive();

        // (a) base64 hi galat
        const Response bad64 = postMessage(live, wireRequest("%%% not base64 %%%", Json::object(),
                                                             Json::array(), "test-csrf-token"));
        NOVA_CHECK_EQ(bad64.status(), 419);
        const Json body = bodyJson(bad64);
        NOVA_CHECK_TRUE(body["components"][0].value("snapshot", Json("x")).isNull());
        NOVA_CHECK_STR_EQ(firstComponentError(body), "invalid snapshot");

        // (b) base64 theek par andar JSON nahi
        const Response notJson = postMessage(live, wireRequest(Base64::encode("this is not json"),
                                                               Json::object(), Json::array(),
                                                               "test-csrf-token"));
        NOVA_CHECK_EQ(notJson.status(), 419);
        NOVA_CHECK_STR_EQ(firstComponentError(bodyJson(notJson)), "invalid snapshot");

        // (c) snapshot theek par checksum galat
        Json data = counterData(0);
        Json memo = Json::object();
        memo["id"] = "c1";
        memo["name"] = "counter";
        memo["path"] = "/";
        memo["method"] = "GET";
        memo["checksum"] = "cs:galat";
        Json snapshot = Json::object();
        snapshot["data"] = data;
        snapshot["memo"] = memo;
        const std::string badChecksum = Base64::encode(snapshot.dump());

        const Response badSum = postMessage(live, wireRequest(badChecksum, Json::object(),
                                                              Json::array(), "test-csrf-token"));
        NOVA_CHECK_EQ(badSum.status(), 419);
        NOVA_CHECK_STR_EQ(firstComponentError(bodyJson(badSum)), "invalid snapshot");

        // (d) snapshot field hi missing
        Json component = Json::object();
        component["updates"] = Json::object();
        Json components = Json::array();
        components.pushBack(component);
        Json payload = Json::object();
        payload["_token"] = "test-csrf-token";
        payload["components"] = components;
        const Response missing = postMessage(live, payload);
        NOVA_CHECK_EQ(missing.status(), 419);
    }

    // ============================================================
    //  4. malformed body -> 400
    // ============================================================
    {
        LiveServer live = makeLive();

        const Response badJson = postRaw(live, "{not json at all", "application/json");
        NOVA_CHECK_EQ(badJson.status(), 400);
        const Json body = bodyJson(badJson);
        NOVA_CHECK_FALSE(body.value("ok", Json(true)).toBool());
        NOVA_CHECK_TRUE(body.value("error", Json()).isString());

        // components array hi nahi
        Json payload = Json::object();
        payload["_token"] = "test-csrf-token";
        const Response noComponents = postMessage(live, payload);
        NOVA_CHECK_EQ(noComponents.status(), 400);

        // body me na JSON na form payload
        const Response garbage = postRaw(live, "just some text", "text/plain");
        NOVA_CHECK_EQ(garbage.status(), 400);

        // form-urlencoded with payload field (bina-JS form) -> chalta hai
        Json formPayload = wireRequest(makeSnapshot("counter", counterData(3)), Json::object(),
                                       Json::array(), "test-csrf-token");
        const std::string encoded = "payload=" + Request::urlEncode(formPayload.dump());
        const Response viaForm = postRaw(live, encoded, "application/x-www-form-urlencoded");
        NOVA_CHECK_EQ(viaForm.status(), 200);
        const Json formBody = bodyJson(viaForm);
        NOVA_CHECK_EQ(formBody.value("components", Json::array()).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_TRUE(formBody["components"][0].value("effects", Json::object())
                            .value("html", Json("")).asString().find("count: 3") != std::string::npos);
    }

    // ============================================================
    //  5. CSRF on / off
    // ============================================================
    {
        LiveServer live = makeLive();
        const std::string snapshot = makeSnapshot("counter", counterData(0));

        // sahi token
        NOVA_CHECK_EQ(postMessage(live, wireRequest(snapshot, Json::object(), Json::array(),
                                                    "test-csrf-token")).status(), 200);
        // galat token
        const Response wrong = postMessage(live, wireRequest(snapshot, Json::object(),
                                                             Json::array(), "galat-token"));
        NOVA_CHECK_EQ(wrong.status(), 419);
        NOVA_CHECK_STR_EQ(bodyJson(wrong).value("error", Json("")).asString(), "csrf token mismatch");
        // token hi nahi
        NOVA_CHECK_EQ(postMessage(live, wireRequest(snapshot, Json::object(), Json::array(), "")).status(), 419);

        // header se token (X-CSRF-Token) bhi chalta hai
        {
            Request req = Request::create("POST", live.messagePath());
            req.setHeader("Content-Type", "application/json");
            req.setHeader("X-CSRF-Token", "test-csrf-token");
            req.setBody(wireRequest(snapshot, Json::object(), Json::array(), "").dump());
            Response res;
            live.handleMessage(req, res);
            NOVA_CHECK_EQ(res.status(), 200);
        }

        // CSRF off -> token ke bina bhi chal jaata hai
        LiveServer open = makeLive();
        open.setCsrf(false);
        NOVA_CHECK_FALSE(open.csrfEnabled());
        NOVA_CHECK_EQ(postMessage(open, wireRequest(snapshot, Json::object(), Json::array(), "")).status(), 200);

        // CSRF on par token configure hi nahi -> fail closed (419)
        LiveServer unconfigured;
        unconfigured.setUpdateHandler(&fakeUpdate);
        unconfigured.setRenderHandler(&fakeRender);
        NOVA_CHECK_EQ(postMessage(unconfigured, wireRequest(snapshot, Json::object(), Json::array(),
                                                            "kuch-bhi")).status(), 419);
    }

    // ============================================================
    //  6. action ne exception phenka -> 200 + error, 500 nahi
    // ============================================================
    {
        LiveServer live = makeLive();
        const std::string snapshot = makeSnapshot("counter", counterData(0));

        Json calls = Json::array();
        Json call = Json::object();
        call["method"] = "boom";
        call["params"] = Json::array();
        calls.pushBack(call);

        const Response res = postMessage(live, wireRequest(snapshot, Json::object(), calls,
                                                           "test-csrf-token"));
        NOVA_CHECK_EQ(res.status(), 200);
        const Json body = bodyJson(res);
        NOVA_CHECK_TRUE(firstComponentError(body).find("boom from action") != std::string::npos);
        // purana snapshot waisa hi wapas milta hai
        NOVA_CHECK_STR_EQ(body["components"][0].value("snapshot", Json("")).asString(), snapshot);
    }

    // ============================================================
    //  7. effects me "diff" — bade HTML me chhota change
    // ============================================================
    {
        LiveServer live = makeLive();
        Json data = Json::object();
        data["total"] = 0;
        const std::string snapshot = makeSnapshot("list", data);

        Json calls = Json::array();
        Json call = Json::object();
        call["method"] = "setTotal";
        call["params"] = Json::array({Json(1)});
        calls.pushBack(call);

        const Response res = postMessage(live, wireRequest(snapshot, Json::object(), calls,
                                                           "test-csrf-token"));
        NOVA_CHECK_EQ(res.status(), 200);
        const Json effects = bodyJson(res)["components"][0].value("effects", Json::object());
        NOVA_CHECK_TRUE(effects.contains("diff"));

        const Json diff = effects.value("diff", Json::object());
        NOVA_CHECK_TRUE(diff.value("changed", Json(false)).toBool());
        const Json changes = diff.value("changes", Json::array());
        NOVA_CHECK_EQ(changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(changes[0].value("kind", Json("")).asString(), "text");
        NOVA_CHECK_TRUE(changes[0].value("new", Json("")).asString().find("total: 1") != std::string::npos);
        // full html bhi saath hi jaata hai
        NOVA_CHECK_TRUE(effects.value("html", Json("")).asString().find("total: 1") != std::string::npos);

        // diff band -> koi "diff" key nahi
        LiveServer noDiff = makeLive();
        noDiff.setDiffEnabled(false);
        const Response plain = postMessage(noDiff, wireRequest(snapshot, Json::object(), calls,
                                                               "test-csrf-token"));
        NOVA_CHECK_EQ(plain.status(), 200);
        NOVA_CHECK_FALSE(bodyJson(plain)["components"][0].value("effects", Json::object()).contains("diff"));
    }

    // ============================================================
    //  8. upload: happy path / 413 / CSRF / galat snapshot
    // ============================================================
    {
        LiveServer live = makeLive();
        live.setUploadDir("nova-live-test-uploads").setMaxUploadBytes(1024);
        const std::string boundary = "----novaLiveBoundary";
        const std::string snapshot = makeSnapshot("counter", counterData(0));
        const std::string fileBytes = "PNG-ish bytes yahan hain";

        const Response res = postUpload(live,
                                        multipartBody(boundary, snapshot, "avatar", "test-csrf-token",
                                                      "my photo.png", fileBytes),
                                        boundary);
        NOVA_CHECK_EQ(res.status(), 200);

        const Json body = bodyJson(res);
        const Json entry = body["components"][0];
        const Json effects = entry.value("effects", Json::object());
        const Json upload = effects.value("upload", Json::object());
        NOVA_CHECK_STR_EQ(upload.value("property", Json("")).asString(), "avatar");

        const Json descriptor = upload.value("descriptor", Json::object());
        NOVA_CHECK_STR_EQ(descriptor.value("name", Json("")).asString(),
                          Storage::sanitiseFilename("my photo.png"));
        NOVA_CHECK_EQ(descriptor.value("size", Json(0)).toLong(),
                      static_cast<long long>(fileBytes.size()));
        NOVA_CHECK_TRUE(descriptor.value("error", Json("x")).isNull());
        NOVA_CHECK_TRUE(descriptor.value("tmp", Json()).isString());
        NOVA_CHECK_STR_EQ(descriptor.value("mime", Json("")).asString(), "image/png");

        // file asli disk par pahunchi
        const std::string tmpPath = descriptor.value("tmp", Json("")).asString();
        std::ifstream in(tmpPath.c_str(), std::ios::binary);
        std::string onDisk((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        NOVA_CHECK_STR_EQ(onDisk, fileBytes);

        // naya snapshot me property set ho gayi (wahi update engine)
        std::string decoded;
        NOVA_CHECK_TRUE(Base64::tryDecode(entry.value("snapshot", Json("")).asString(), decoded));
        Json newSnapshot;
        NOVA_CHECK_TRUE(Json::tryParse(decoded, newSnapshot));
        NOVA_CHECK_STR_EQ(newSnapshot["data"].value("avatar", Json::object()).value("name", Json("")).asString(),
                          Storage::sanitiseFilename("my photo.png"));

        // CSRF galat -> 419
        const Response badCsrf = postUpload(live,
                                            multipartBody(boundary, snapshot, "avatar", "galat",
                                                          "a.png", fileBytes),
                                            boundary);
        NOVA_CHECK_EQ(badCsrf.status(), 419);

        // snapshot galat -> 419 envelope
        const Response badSnap = postUpload(live,
                                            multipartBody(boundary, "!!!not-base64!!!", "avatar",
                                                          "test-csrf-token", "a.png", fileBytes),
                                            boundary);
        NOVA_CHECK_EQ(badSnap.status(), 419);
        NOVA_CHECK_STR_EQ(firstComponentError(bodyJson(badSnap)), "invalid snapshot");

        // bahut badi file -> 413
        const std::string huge(2048, 'x');
        const Response tooBig = postUpload(live,
                                           multipartBody(boundary, snapshot, "avatar", "test-csrf-token",
                                                         "big.png", huge),
                                           boundary);
        NOVA_CHECK_EQ(tooBig.status(), 413);
        NOVA_CHECK_STR_EQ(bodyJson(tooBig).value("error", Json("")).asString(), "upload too large");

        // multipart hi nahi -> 400
        const Response notMultipart = postUpload(live, "plain body", boundary);
        NOVA_CHECK_EQ(notMultipart.status(), 400);
    }

    // ============================================================
    //  9. /live/live.js — content type + cache header + script()
    // ============================================================
    {
        LiveServer live = makeLive();
        Request req = Request::create("GET", live.scriptPath());
        Response res;
        live.handleScript(req, res);

        NOVA_CHECK_EQ(res.status(), 200);
        NOVA_CHECK_STR_EQ(res.header("Content-Type"), "application/javascript; charset=utf-8");
        NOVA_CHECK_STR_EQ(res.header("Cache-Control"), "public, max-age=3600");
        NOVA_CHECK_STR_EQ(res.body(), nova::Live::script());
        NOVA_CHECK_TRUE(!res.body().empty());
    }

    // ============================================================
    //  10. rate limit -> 429
    // ============================================================
    {
        LiveServer live = makeLive();
        live.setRateLimit(3, 60);
        NOVA_CHECK_EQ(live.rateLimitMax(), 3);
        NOVA_CHECK_EQ(live.rateLimitWindow(), 60);

        const std::string snapshot = makeSnapshot("counter", counterData(0));
        const Json payload = wireRequest(snapshot, Json::object(), Json::array(), "test-csrf-token");

        NOVA_CHECK_EQ(postMessage(live, payload).status(), 200);
        NOVA_CHECK_EQ(postMessage(live, payload).status(), 200);
        NOVA_CHECK_EQ(postMessage(live, payload).status(), 200);

        const Response limited = postMessage(live, payload);
        NOVA_CHECK_EQ(limited.status(), 429);
        const Json body = bodyJson(limited);
        NOVA_CHECK_STR_EQ(body.value("error", Json("")).asString(), "too many requests");
        NOVA_CHECK_TRUE(body.value("retryAfter", Json(0)).toLong() > 0);
        NOVA_CHECK_TRUE(!limited.header("Retry-After").empty());

        // reset ke baad phir se allowed
        live.resetRateLimit();
        NOVA_CHECK_EQ(postMessage(live, payload).status(), 200);

        // rate limit 0 = band
        LiveServer unlimited = makeLive();
        unlimited.setRateLimit(0, 60);
        for (int i = 0; i < 8; ++i) {
            NOVA_CHECK_EQ(postMessage(unlimited, payload).status(), 200);
        }
    }

    // ============================================================
    //  11. WebSocket handler function
    // ============================================================
    {
        LiveServer live = makeLive();
        const std::string snapshot = makeSnapshot("counter", counterData(0));
        const Json payload = wireRequest(snapshot, Json::object(), Json::array(), "test-csrf-token");

        const std::string reply = live.handleSocketMessage(payload.dump());
        Json replyJson;
        NOVA_CHECK_TRUE(Json::tryParse(reply, replyJson));
        NOVA_CHECK_EQ(replyJson.value("components", Json::array()).size(), static_cast<std::size_t>(1));
        NOVA_CHECK_TRUE(replyJson["components"][0].value("effects", Json::object())
                            .value("html", Json("")).asString().find("count: 0") != std::string::npos);

        // galat JSON -> error JSON (crash nahi)
        Json badReply;
        NOVA_CHECK_TRUE(Json::tryParse(live.handleSocketMessage("{{{"), badReply));
        NOVA_CHECK_FALSE(badReply.value("ok", Json(true)).toBool());

        // galat checksum -> invalid snapshot entry
        Json memo = Json::object();
        memo["id"] = "c1";
        memo["name"] = "counter";
        memo["checksum"] = "galat";
        Json badSnap = Json::object();
        badSnap["data"] = counterData(0);
        badSnap["memo"] = memo;
        const std::string badSnapshot = Base64::encode(badSnap.dump());
        Json badPayload = wireRequest(badSnapshot, Json::object(), Json::array(), "test-csrf-token");
        Json badOut;
        NOVA_CHECK_TRUE(Json::tryParse(live.handleSocketMessage(badPayload.dump()), badOut));
        NOVA_CHECK_TRUE(badOut["components"][0].value("snapshot", Json("x")).isNull());
        NOVA_CHECK_STR_EQ(firstComponentError(badOut), "invalid snapshot");

        // socket par bhi CSRF token chahiye
        Json noToken = wireRequest(snapshot, Json::object(), Json::array(), "");
        Json noTokenOut;
        NOVA_CHECK_TRUE(Json::tryParse(live.handleSocketMessage(noToken.dump()), noTokenOut));
        NOVA_CHECK_STR_EQ(noTokenOut.value("error", Json("")).asString(), "csrf token mismatch");
    }

    // ============================================================
    //  12. prefix + paths
    // ============================================================
    {
        LiveServer live;
        NOVA_CHECK_STR_EQ(live.prefix(), "/live");
        NOVA_CHECK_STR_EQ(live.messagePath(), "/live/message");
        NOVA_CHECK_STR_EQ(live.uploadPath(), "/live/upload");
        NOVA_CHECK_STR_EQ(live.scriptPath(), "/live/live.js");
        NOVA_CHECK_STR_EQ(live.socketPath(), "/live/ws");
        NOVA_CHECK_TRUE(live.csrfEnabled());
        NOVA_CHECK_EQ(live.maxUploadBytes(), static_cast<std::size_t>(5u * 1024u * 1024u));
        NOVA_CHECK_EQ(live.rateLimitMax(), 120);

        live.setPrefix("/x/");
        NOVA_CHECK_STR_EQ(live.prefix(), "/x");
        NOVA_CHECK_STR_EQ(live.messagePath(), "/x/message");
        NOVA_CHECK_STR_EQ(live.socketPath(), "/x/ws");

        Router router;
        live.registerRoutes(router);
        NOVA_CHECK_TRUE(router.has("POST", "/x/message"));
        NOVA_CHECK_TRUE(router.has("POST", "/x/upload"));
        NOVA_CHECK_TRUE(router.has("GET", "/x/live.js"));
        NOVA_CHECK_FALSE(router.has("GET", "/live/live.js"));
    }

    // ============================================================
    //  13. HtmlDiff — text / attr / add / remove / unchanged
    // ============================================================
    {
        // unchanged
        const HtmlDiff same = Live::diffHtml("<div class=\"a\"><p>hi</p></div>",
                                             "<div class=\"a\"><p>hi</p></div>");
        NOVA_CHECK_FALSE(same.changed);
        NOVA_CHECK_EQ(same.changes.size(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(same.toJson().value("changed", Json(true)).toBool());

        // text change
        const HtmlDiff text = Live::diffHtml("<div><span class=\"c\">count: 0</span></div>",
                                             "<div><span class=\"c\">count: 1</span></div>");
        NOVA_CHECK_TRUE(text.changed);
        NOVA_CHECK_EQ(text.changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(text.changes[0].kind, "text");
        NOVA_CHECK_STR_EQ(text.changes[0].path, "0/0");
        NOVA_CHECK_STR_EQ(text.changes[0].oldValue, "count: 0");
        NOVA_CHECK_STR_EQ(text.changes[0].newValue, "count: 1");

        // attribute change
        const HtmlDiff attr = Live::diffHtml("<div class=\"a\">x</div>", "<div class=\"b\">x</div>");
        NOVA_CHECK_TRUE(attr.changed);
        NOVA_CHECK_EQ(attr.changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(attr.changes[0].kind, "attr");
        NOVA_CHECK_STR_EQ(attr.changes[0].name, "class");
        NOVA_CHECK_STR_EQ(attr.changes[0].oldValue, "a");
        NOVA_CHECK_STR_EQ(attr.changes[0].newValue, "b");

        // naya attribute juda
        const HtmlDiff attrAdd = Live::diffHtml("<div>x</div>", "<div id=\"k\">x</div>");
        NOVA_CHECK_EQ(attrAdd.changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(attrAdd.changes[0].kind, "attr");
        NOVA_CHECK_STR_EQ(attrAdd.changes[0].name, "id");
        NOVA_CHECK_STR_EQ(attrAdd.changes[0].oldValue, "");
        NOVA_CHECK_STR_EQ(attrAdd.changes[0].newValue, "k");

        // node add
        const HtmlDiff added = Live::diffHtml("<ul><li>a</li></ul>",
                                              "<ul><li>a</li><li>b</li></ul>");
        NOVA_CHECK_TRUE(added.changed);
        NOVA_CHECK_EQ(added.changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(added.changes[0].kind, "add");
        NOVA_CHECK_STR_EQ(added.changes[0].path, "0/1");
        NOVA_CHECK_TRUE(added.changes[0].newValue.find("<li>") != std::string::npos);

        // node remove
        const HtmlDiff removed = Live::diffHtml("<ul><li>a</li><li>b</li></ul>",
                                                "<ul><li>a</li></ul>");
        NOVA_CHECK_TRUE(removed.changed);
        NOVA_CHECK_EQ(removed.changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(removed.changes[0].kind, "remove");
        NOVA_CHECK_STR_EQ(removed.changes[0].path, "0/1");
        NOVA_CHECK_TRUE(removed.changes[0].oldValue.find("<li>") != std::string::npos);

        // tag replace
        const HtmlDiff replaced = Live::diffHtml("<div><p>x</p></div>", "<div><h1>x</h1></div>");
        NOVA_CHECK_EQ(replaced.changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(replaced.changes[0].kind, "replace");
        NOVA_CHECK_STR_EQ(replaced.changes[0].path, "0/0");

        // wire:* attributes ignore hote hain (snapshot har baar badalta hai)
        const HtmlDiff wire = Live::diffHtml(
            "<div wire:id=\"c1\" wire:snapshot=\"AAA\" wire:name=\"counter\"><span>x</span></div>",
            "<div wire:id=\"c1\" wire:snapshot=\"BBB\" wire:name=\"counter\"><span>x</span></div>");
        NOVA_CHECK_FALSE(wire.changed);

        // ...par ignoreWireAttributes = false se dikhte hain
        Live::HtmlDiffOptions opts;
        opts.ignoreWireAttributes = false;
        const HtmlDiff wireShown = Live::diffHtml(
            "<div wire:snapshot=\"AAA\"><span>x</span></div>",
            "<div wire:snapshot=\"BBB\"><span>x</span></div>", opts);
        NOVA_CHECK_TRUE(wireShown.changed);
        NOVA_CHECK_EQ(wireShown.changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(wireShown.changes[0].kind, "attr");

        // JSON round-trip
        const Json json = text.toJson();
        NOVA_CHECK_TRUE(json.value("changed", Json(false)).toBool());
        NOVA_CHECK_EQ(json.value("changes", Json::array()).size(), static_cast<std::size_t>(1));
        const HtmlDiff back = HtmlDiff::fromJson(json);
        NOVA_CHECK_TRUE(back.changed);
        NOVA_CHECK_EQ(back.changes.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(back.changes[0].kind, "text");
        NOVA_CHECK_STR_EQ(back.changes[0].newValue, "count: 1");
        NOVA_CHECK_STR_EQ(back.changes[0].path, "0/0");
        NOVA_CHECK_EQ(HtmlDiff::fromJson(Json::object()).changes.size(), static_cast<std::size_t>(0));

        // dono khali
        NOVA_CHECK_FALSE(Live::diffHtml("", "").changed);
        // ek khali, ek bhara
        NOVA_CHECK_TRUE(Live::diffHtml("", "<p>a</p>").changed);
        NOVA_CHECK_TRUE(Live::diffHtml("<p>a</p>", "").changed);
    }

    // ============================================================
    //  14. asli socket: Router + Server par routes chalte hain
    // ============================================================
    {
        LiveServer live = makeLive();
        Router router;
        live.registerRoutes(router);

        Server server(router);
        server.setHost("127.0.0.1").setPort(0).setTimeout(5);
        NOVA_CHECK_TRUE(server.startAsync());
        const int port = server.boundPort();
        NOVA_CHECK_TRUE(port > 0);

        // GET /live/live.js
        {
            const std::string raw = sendRaw(port, "GET /live/live.js HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            NOVA_CHECK_TRUE(raw.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_TRUE(raw.find("Content-Type: application/javascript; charset=utf-8\r\n")
                            != std::string::npos);
            NOVA_CHECK_TRUE(raw.find("Cache-Control: public, max-age=3600\r\n") != std::string::npos);
            NOVA_CHECK_STR_EQ(bodyOf(raw), nova::Live::script());
        }

        // POST /live/message
        {
            const std::string snapshot = makeSnapshot("counter", counterData(0));
            const std::string payload = wireRequest(snapshot, Json::object(), Json::array(),
                                                    "test-csrf-token").dump();
            const std::string raw = sendRaw(port,
                                            "POST /live/message HTTP/1.1\r\n"
                                            "Host: 127.0.0.1\r\n"
                                            "Content-Type: application/json\r\n"
                                            "Content-Length: " + std::to_string(payload.size()) + "\r\n"
                                            "Connection: close\r\n\r\n" + payload);
            NOVA_CHECK_TRUE(raw.rfind("HTTP/1.1 200 OK", 0) == 0);
            NOVA_CHECK_TRUE(raw.find("Content-Type: application/json; charset=utf-8\r\n")
                            != std::string::npos);
            Json body;
            NOVA_CHECK_TRUE(Json::tryParse(bodyOf(raw), body));
            NOVA_CHECK_EQ(body.value("components", Json::array()).size(), static_cast<std::size_t>(1));
        }

        // galat snapshot socket par bhi 419 deta hai
        {
            const std::string payload = wireRequest("%%%bad%%%", Json::object(), Json::array(),
                                                    "test-csrf-token").dump();
            const std::string raw = sendRaw(port,
                                            "POST /live/message HTTP/1.1\r\n"
                                            "Host: 127.0.0.1\r\n"
                                            "Content-Type: application/json\r\n"
                                            "Content-Length: " + std::to_string(payload.size()) + "\r\n"
                                            "Connection: close\r\n\r\n" + payload);
            NOVA_CHECK_TRUE(raw.rfind("HTTP/1.1 419", 0) == 0);
        }

        // unknown path -> 404
        {
            const std::string raw = sendRaw(port, "GET /live/nope HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            NOVA_CHECK_TRUE(raw.rfind("HTTP/1.1 404", 0) == 0);
        }

        server.stop();
        server.wait();
    }
}
NOVA_TEST_END();
