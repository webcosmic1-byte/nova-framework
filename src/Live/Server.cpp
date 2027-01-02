// ============================================================
//  nova::Live::LiveServer — HTTP + WebSocket transport (implementation)
//
//  Yahan kya hai:
//    * POST {prefix}/message  -> wire request JSON -> components envelope
//    * POST {prefix}/upload   -> multipart upload -> temp-file descriptor
//    * GET  {prefix}/live.js  -> nova::Live::script()
//    * WS   {prefix}/ws       -> har text message = wire request JSON
//    * per-IP rate limit (memory fixed window)
//    * CSRF check (fixed token, constant-time compare)
//    * effects me "diff" (jab full HTML se chhota ho)
// ============================================================

#include <nova/Live/Server.hpp>

#include <algorithm>
#include <cctype>
#include <exception>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Encoding/Base64.hpp>
#include <nova/Format/Mime.hpp>
#include <nova/Http/Multipart.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Live/Assets.hpp>
#include <nova/Live/Component.hpp>
#include <nova/Live/Diff.hpp>
#include <nova/Live/LiveEnvelope.hpp>
#include <nova/Live/LiveRegistry.hpp>
#include <nova/RateLimiter.hpp>
#include <nova/Storage/Disk.hpp>
#include <nova/Storage/Upload.hpp>

namespace nova {
namespace Live {

namespace {

// ---------- chhote helpers ----------

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool containsCI(const std::string& haystack, const std::string& needle)
{
    return lowerCopy(haystack).find(lowerCopy(needle)) != std::string::npos;
}

// constant-time compare (token timing leak se bachne ke liye)
bool constantTimeEquals(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

std::string jsonString(const Json& object, const std::string& key,
                       const std::string& fallback = "")
{
    if (!object.isObject()) return fallback;
    const Json value = object.value(key, Json());
    return value.isString() ? value.asString() : fallback;
}

Json transportError(const std::string& message)
{
    Json out = Json::object();
    out["ok"] = false;
    out["error"] = message;
    return out;
}

Json effectsSkeleton()
{
    Json effects = Json::object();
    effects["dispatches"] = Json::array();
    effects["returns"] = Json::array();
    effects["redirect"] = Json();
    effects["errors"] = Json::object();
    return effects;
}

// effects me 4 fixed keys hamesha hone chahiye (client unhe bina check kiye padhta hai)
Json normaliseEffects(const Json& in)
{
    Json effects = in.isObject() ? in : Json::object();
    if (!effects.contains("dispatches")) effects["dispatches"] = Json::array();
    if (!effects.contains("returns")) effects["returns"] = Json::array();
    if (!effects.contains("redirect")) effects["redirect"] = Json();
    if (!effects.contains("errors")) effects["errors"] = Json::object();
    return effects;
}

// effects.errors["__live"] me ek message jodo (array of strings)
void pushLiveError(Json& effects, const std::string& message)
{
    Json errors = effects.value("errors", Json::object());
    if (!errors.isObject()) errors = Json::object();
    Json list = errors.value("__live", Json::array());
    if (!list.isArray()) list = Json::array();
    list.pushBack(Json(message));
    errors["__live"] = list;
    effects["errors"] = errors;
}

Json invalidSnapshotEntry()
{
    Json errors = Json::object();
    errors["__live"] = Json::array({Json(std::string("invalid snapshot"))});
    Json effects = effectsSkeleton();
    effects["errors"] = errors;
    Json entry = Json::object();
    entry["snapshot"] = Json();
    entry["effects"] = effects;
    return entry;
}

Json invalidSnapshotEnvelope()
{
    Json components = Json::array();
    components.pushBack(invalidSnapshotEntry());
    Json out = Json::object();
    out["components"] = components;
    return out;
}

// ---------- default handlers (nova::Live core par) ----------

// Default update engine: nova::Live::handleUpdate() ko seedha call karta hai.
// false = snapshot/checksum invalid (transport 419 bhejta hai).
bool defaultUpdateHandler(const Json& snapshotJson, const Json& updates, const Json& calls,
                          Json& outSnapshot, Json& outEffects)
{
    const Json result = nova::Live::handleUpdate(snapshotJson, updates, calls, outSnapshot);
    if (!result.isObject()) return false;
    const Json ok = result.value("ok", Json(false));
    if (!ok.isBoolean() || !ok.toBool()) return false;
    outEffects = result.value("effects", Json::object());
    if (!outEffects.isObject()) outEffects = Json::object();
    return true;
}

// Default render: snapshot ke memo.name se component banao, data bharo, render karo.
std::string defaultRenderHandler(const Json& snapshotJson)
{
    const Json memo = snapshotJson.value("memo", Json());
    if (!memo.isObject()) return "";
    const std::string name = jsonString(memo, "name");
    if (name.empty()) return "";

    std::shared_ptr<Component> component = LiveRegistry::instance().create(name);
    if (!component) return "";
    component->loadData(snapshotJson.value("data", Json::object()));
    return renderComponentHtml(*component);
}

// ---------- upload ----------

// UploadedFile -> temp-file descriptor. Kabhi throw nahi karta: fail hone par
// error descriptor milta hai (jise property me daal diya jaata hai).
Json storeUploadFile(const std::string& uploadDir, const Http::UploadedFile& file)
{
    const std::string rawName = file.filename.empty() ? std::string("upload.bin") : file.filename;
    std::string safeName = Storage::sanitiseFilename(rawName);
    if (safeName.empty()) safeName = "upload.bin";

    std::string mime = Mime::normalize(file.contentType);
    if (mime.empty() || mime == Mime::fallback()) mime = Mime::fromFileName(safeName);
    if (mime.empty()) mime = Mime::fallback();

    Json descriptor = Json::object();
    descriptor["name"] = safeName;
    descriptor["tmp"] = Json();
    descriptor["size"] = Json(0);
    descriptor["mime"] = mime;
    descriptor["error"] = Json();

    try {
        Storage::Disk disk(uploadDir);
        const Storage::StoredUpload stored = Storage::storeUpload(disk, safeName, file.data, "", false);
        descriptor["tmp"] = disk.path(stored.key);
        descriptor["size"] = Json(static_cast<long long>(stored.size));
    } catch (const std::exception& error) {
        descriptor["tmp"] = Json();
        descriptor["size"] = Json(0);
        descriptor["error"] = std::string(error.what());
    } catch (...) {
        descriptor["tmp"] = Json();
        descriptor["size"] = Json(0);
        descriptor["error"] = std::string("upload save nahi hua");
    }
    return descriptor;
}

} // namespace

// ============================================================
//  State — saara config + handlers + rate limiter yahan
// ============================================================

struct LiveServer::State {
    std::string prefix = "/live";
    bool csrf = true;
    std::string csrfToken;
    std::string uploadDir = "storage/live-uploads";
    std::size_t maxUploadBytes = 5u * 1024u * 1024u;
    int rateMax = 120;
    int rateWindow = 60;
    bool diff = true;
    UpdateHandler updateHandler;
    RenderHandler renderHandler;
    RateLimiter limiter;                    // memory cache (fixed window)
    std::unique_ptr<Router> router;         // mount() ka apna router

    State() : updateHandler(&defaultUpdateHandler), renderHandler(&defaultRenderHandler) {}
};

namespace {

// ---------- rate limit / csrf ----------

bool rateLimitAllow(LiveServer::State& state, const std::string& key, int& retryAfter)
{
    retryAfter = 0;
    if (state.rateMax <= 0) return true;          // band
    const RateLimitResult result = state.limiter.attempt("live:" + key, state.rateMax,
                                                         state.rateWindow > 0 ? state.rateWindow : 60);
    if (result.allowed) return true;
    retryAfter = result.retryAfter > 0 ? result.retryAfter : 1;
    return false;
}

// CSRF: token configure nahi hai to fail-closed (419) — chupchap allow nahi.
bool csrfTokenOk(const LiveServer::State& state, const std::string& token)
{
    if (state.csrfToken.empty()) return false;
    if (token.empty()) return false;
    return constantTimeEquals(state.csrfToken, token);
}

// request ka client key (rate limit ke liye): IP, na ho to "local"
std::string clientKeyOf(const Http::Request& request)
{
    const std::string& address = request.remoteAddress();
    if (!address.empty()) return address;
    const std::string forwarded = request.header("X-Forwarded-For");
    if (!forwarded.empty()) {
        const std::size_t comma = forwarded.find(',');
        return lowerCopy(forwarded.substr(0, comma));
    }
    return "local";
}

// ---------- ek component ka update ----------

// ek component entry (snapshot/updates/calls) ko response entry me badalta hai.
// badSnapshot = true -> transport 419 bhejta hai (checksum/snapshot galat).
Json buildComponentEntry(LiveServer::State& state, const Json& entry, bool& badSnapshot)
{
    badSnapshot = false;
    if (!entry.isObject()) {
        badSnapshot = true;
        return invalidSnapshotEntry();
    }

    const std::string snapshotText = jsonString(entry, "snapshot");
    if (snapshotText.empty()) {
        badSnapshot = true;
        return invalidSnapshotEntry();
    }

    std::string decoded;
    if (!Base64::tryDecode(snapshotText, decoded)) {
        badSnapshot = true;
        return invalidSnapshotEntry();
    }

    Json snapshotJson;
    if (!Json::tryParse(decoded, snapshotJson) || !snapshotJson.isObject()
        || !snapshotJson.contains("memo") || !snapshotJson.contains("data")) {
        badSnapshot = true;
        return invalidSnapshotEntry();
    }

    Json updates = entry.value("updates", Json());
    if (!updates.isObject()) updates = Json::object();
    Json calls = entry.value("calls", Json());
    if (!calls.isArray()) calls = Json::array();

    Json outSnapshot;
    Json outEffects;
    bool ok = false;
    std::string actionError;
    try {
        ok = state.updateHandler(snapshotJson, updates, calls, outSnapshot, outEffects);
    } catch (const std::exception& error) {
        const std::string message = error.what();
        // checksum/snapshot wali galti = invalid snapshot (419)
        if (containsCI(message, "checksum") || containsCI(message, "snapshot")) {
            badSnapshot = true;
            return invalidSnapshotEntry();
        }
        actionError = message.empty() ? std::string("component error") : message;
    } catch (...) {
        actionError = "component error";
    }

    if (!actionError.empty()) {
        // action ne throw kiya: purana snapshot waisa hi wapas, error effects me
        Json effects = effectsSkeleton();
        pushLiveError(effects, actionError);
        Json out = Json::object();
        out["snapshot"] = snapshotText;
        out["effects"] = effects;
        return out;
    }

    if (!ok || !outSnapshot.isObject()) {
        badSnapshot = true;
        return invalidSnapshotEntry();
    }

    Json effects = normaliseEffects(outEffects);

    // naya HTML
    std::string newHtml;
    try {
        newHtml = state.renderHandler(outSnapshot);
    } catch (...) {
        newHtml.clear();
    }
    if (!newHtml.empty()) {
        effects["html"] = newHtml;
    } else if (!effects.contains("html")) {
        effects["html"] = std::string();
    }

    // diff (sirf tab jab purana HTML bhi ban sakta ho aur diff chhota ho)
    if (state.diff && !newHtml.empty()) {
        std::string oldHtml;
        try {
            oldHtml = state.renderHandler(snapshotJson);
        } catch (...) {
            oldHtml.clear();
        }
        if (!oldHtml.empty() && oldHtml != newHtml) {
            const HtmlDiff diff = diffHtml(oldHtml, newHtml);
            if (diff.changed) {
                const Json diffJson = diff.toJson();
                if (diffJson.dump().size() < newHtml.size()) effects["diff"] = diffJson;
            }
        }
    }

    Json out = Json::object();
    out["snapshot"] = Base64::encode(outSnapshot.dump());
    out["effects"] = effects;
    return out;
}

// ---------- wire request -> wire response ----------

// payload = wire request JSON (object). status = 200 / 400 / 419.
Json processMessagePayload(LiveServer::State& state, const Json& payload,
                           const std::string& headerToken, int& status)
{
    status = 200;

    if (!payload.isObject()) {
        status = 400;
        return transportError("malformed request body");
    }

    if (state.csrf) {
        std::string token = jsonString(payload, "_token");
        if (token.empty()) token = headerToken;
        if (!csrfTokenOk(state, token)) {
            status = 419;
            return transportError("csrf token mismatch");
        }
    }

    const Json components = payload.value("components", Json());
    if (!components.isArray()) {
        status = 400;
        return transportError("components array missing");
    }

    Json outComponents = Json::array();
    bool anyBadSnapshot = false;
    for (const Json& entry : components.getArray()) {
        bool badSnapshot = false;
        Json built;
        try {
            built = buildComponentEntry(state, entry, badSnapshot);
        } catch (...) {
            badSnapshot = true;
            built = invalidSnapshotEntry();
        }
        if (badSnapshot) anyBadSnapshot = true;
        outComponents.pushBack(built);
    }

    Json out = Json::object();
    out["components"] = outComponents;
    if (anyBadSnapshot) status = 419;
    return out;
}

// WebSocket ka ek text message -> reply text (kabhi throw nahi karta)
std::string socketMessageFor(LiveServer::State& state, const std::string& message)
{
    try {
        int retryAfter = 0;
        if (!rateLimitAllow(state, "ws", retryAfter)) {
            Json out = transportError("too many requests");
            out["retryAfter"] = Json(retryAfter);
            return out.dump();
        }
        Json payload;
        if (!Json::tryParse(message, payload)) return transportError("malformed JSON body").dump();

        int status = 200;
        const Json out = processMessagePayload(state, payload, "", status);
        return out.dump();
    } catch (...) {
        return transportError("component error").dump();
    }
}

// ---------- response likhne ke helpers ----------

void writeJson(Http::Response& response, int status, const Json& body)
{
    response.setStatus(status);
    response.setContentType("application/json; charset=utf-8");
    response.setBody(body.dump());
}

void writeRateLimited(Http::Response& response, int retryAfter)
{
    Json body = transportError("too many requests");
    body["retryAfter"] = Json(retryAfter);
    response.setHeader("Retry-After", std::to_string(retryAfter));
    writeJson(response, 429, body);
}

} // namespace

// ============================================================
//  LiveServer — construction / config
// ============================================================

LiveServer::LiveServer() : state_(std::make_shared<State>()) {}

LiveServer::~LiveServer() = default;

LiveServer::LiveServer(const LiveServer& other) : state_(other.state_) {}

LiveServer& LiveServer::operator=(const LiveServer& other)
{
    if (this != &other) state_ = other.state_;
    return *this;
}

LiveServer& LiveServer::setPrefix(const std::string& prefix)
{
    std::string clean = prefix;
    while (!clean.empty() && clean.back() == '/') clean.pop_back();
    while (!clean.empty() && clean.front() != '/') clean.insert(clean.begin(), '/');
    state_->prefix = clean.empty() ? std::string("/live") : clean;
    return *this;
}

LiveServer& LiveServer::setCsrf(bool enabled)
{
    state_->csrf = enabled;
    return *this;
}

LiveServer& LiveServer::setCsrfToken(const std::string& token)
{
    state_->csrfToken = token;
    return *this;
}

LiveServer& LiveServer::setUploadDir(const std::string& dir)
{
    if (!dir.empty()) state_->uploadDir = dir;
    return *this;
}

LiveServer& LiveServer::setMaxUploadBytes(std::size_t bytes)
{
    state_->maxUploadBytes = bytes;
    return *this;
}

LiveServer& LiveServer::setRateLimit(int maxRequests, int perSeconds)
{
    state_->rateMax = maxRequests;
    state_->rateWindow = perSeconds > 0 ? perSeconds : 60;
    return *this;
}

LiveServer& LiveServer::setDiffEnabled(bool enabled)
{
    state_->diff = enabled;
    return *this;
}

LiveServer& LiveServer::setUpdateHandler(UpdateHandler handler)
{
    if (handler) state_->updateHandler = std::move(handler);
    return *this;
}

LiveServer& LiveServer::setRenderHandler(RenderHandler handler)
{
    if (handler) state_->renderHandler = std::move(handler);
    return *this;
}

const std::string& LiveServer::prefix() const { return state_->prefix; }
bool LiveServer::csrfEnabled() const { return state_->csrf; }
std::string LiveServer::uploadDir() const { return state_->uploadDir; }
std::size_t LiveServer::maxUploadBytes() const { return state_->maxUploadBytes; }
int LiveServer::rateLimitMax() const { return state_->rateMax; }
int LiveServer::rateLimitWindow() const { return state_->rateWindow; }
bool LiveServer::diffEnabled() const { return state_->diff; }

std::string LiveServer::messagePath() const { return state_->prefix + "/message"; }
std::string LiveServer::uploadPath() const { return state_->prefix + "/upload"; }
std::string LiveServer::scriptPath() const { return state_->prefix + "/live.js"; }
std::string LiveServer::socketPath() const { return state_->prefix + "/ws"; }

void LiveServer::resetRateLimit() { state_->limiter = RateLimiter(); }

// ============================================================
//  Wiring
// ============================================================

void LiveServer::registerRoutes(Router& router)
{
    // copy state share karti hai (shared_ptr), isliye lambda me copy rakhna safe hai
    LiveServer self = *this;
    router.post(messagePath(), [self](const Http::Request& request, Http::Response& response) mutable {
        self.handleMessage(request, response);
    });
    router.post(uploadPath(), [self](const Http::Request& request, Http::Response& response) mutable {
        self.handleUpload(request, response);
    });
    router.get(scriptPath(), [self](const Http::Request& request, Http::Response& response) mutable {
        self.handleScript(request, response);
    });
}

void LiveServer::mount(Server& server)
{
    if (!state_->router) state_->router.reset(new Router());
    registerRoutes(*state_->router);
    server.setRouter(*state_->router);

    LiveServer self = *this;
    server.onWebSocket(socketPath(),
                       [self](WebSocketConnection& socket, const Http::Request& request) mutable {
                           self.attachWebSocket(socket, request);
                       });
}

// ============================================================
//  POST {prefix}/message
// ============================================================

void LiveServer::handleMessage(const Http::Request& request, Http::Response& response)
{
    State& state = *state_;
    try {
        int retryAfter = 0;
        if (!rateLimitAllow(state, clientKeyOf(request), retryAfter)) {
            writeRateLimited(response, retryAfter);
            return;
        }

        // body: JSON, ya form me "payload" field (bina-JS form ke liye)
        const std::string body = request.body();
        const std::string contentType = lowerCopy(request.contentType());
        std::string payloadText;

        const bool looksJson = contentType.find("application/json") != std::string::npos
                               || (!body.empty() && (body[0] == '{' || body[0] == '['));
        if (looksJson) {
            payloadText = body;
        } else {
            const std::map<std::string, std::string> form = request.form();
            auto it = form.find("payload");
            if (it == form.end()) it = form.find("_payload");
            if (it == form.end() || it->second.empty()) {
                writeJson(response, 400, transportError("malformed request body"));
                return;
            }
            payloadText = it->second;
        }

        Json payload;
        if (!Json::tryParse(payloadText, payload)) {
            writeJson(response, 400, transportError("malformed JSON body"));
            return;
        }

        int status = 200;
        const Json out = processMessagePayload(state, payload, request.header("X-CSRF-Token"), status);
        writeJson(response, status, out);
    } catch (const std::exception& error) {
        // transport me kuch bhi gadbad ho: JSON error, crash nahi
        writeJson(response, 500, transportError(std::string("live error: ") + error.what()));
    } catch (...) {
        writeJson(response, 500, transportError("live error"));
    }
}

// ============================================================
//  POST {prefix}/upload
// ============================================================

void LiveServer::handleUpload(const Http::Request& request, Http::Response& response)
{
    State& state = *state_;
    try {
        int retryAfter = 0;
        if (!rateLimitAllow(state, clientKeyOf(request), retryAfter)) {
            writeRateLimited(response, retryAfter);
            return;
        }

        Http::MultipartForm form;
        std::string parseError;
        if (!Http::MultipartForm::parseRequest(request, form, &parseError)) {
            writeJson(response, 400, transportError("multipart/form-data body expected"));
            return;
        }

        if (state.csrf) {
            std::string token = form.field("_token");
            if (token.empty()) token = request.header("X-CSRF-Token");
            if (!csrfTokenOk(state, token)) {
                writeJson(response, 419, transportError("csrf token mismatch"));
                return;
            }
        }

        const std::string snapshotText = form.field("snapshot");
        const std::string property = form.field("property");
        const Http::UploadedFile* file = form.file("file");

        if (snapshotText.empty()) {
            writeJson(response, 419, invalidSnapshotEnvelope());
            return;
        }
        std::string decoded;
        Json snapshotJson;
        if (!Base64::tryDecode(snapshotText, decoded) || !Json::tryParse(decoded, snapshotJson)
            || !snapshotJson.isObject() || !snapshotJson.contains("memo")) {
            writeJson(response, 419, invalidSnapshotEnvelope());
            return;
        }
        if (property.empty()) {
            writeJson(response, 400, transportError("property field missing"));
            return;
        }
        if (file == nullptr) {
            writeJson(response, 400, transportError("file field missing"));
            return;
        }
        if (file->size() > state.maxUploadBytes) {
            Json body = transportError("upload too large");
            body["max"] = Json(static_cast<long long>(state.maxUploadBytes));
            writeJson(response, 413, body);
            return;
        }

        // file save + temp-file descriptor
        const Json descriptor = storeUploadFile(state.uploadDir, *file);

        // property set: wahi update engine (checksum naya ban jaata hai)
        Json updates = Json::object();
        updates[property] = descriptor;
        Json outSnapshot;
        Json outEffects;
        bool ok = false;
        try {
            ok = state.updateHandler(snapshotJson, updates, Json::array(), outSnapshot, outEffects);
        } catch (const std::exception& error) {
            if (containsCI(error.what(), "checksum") || containsCI(error.what(), "snapshot")) ok = false;
            else ok = false;
        } catch (...) {
            ok = false;
        }
        if (!ok || !outSnapshot.isObject()) {
            writeJson(response, 419, invalidSnapshotEnvelope());
            return;
        }

        Json effects = normaliseEffects(outEffects);
        std::string newHtml;
        try {
            newHtml = state.renderHandler(outSnapshot);
        } catch (...) {
            newHtml.clear();
        }
        if (!newHtml.empty()) effects["html"] = newHtml;
        else if (!effects.contains("html")) effects["html"] = std::string();

        Json uploadInfo = Json::object();
        uploadInfo["property"] = property;
        uploadInfo["descriptor"] = descriptor;
        effects["upload"] = uploadInfo;

        Json entry = Json::object();
        entry["snapshot"] = Base64::encode(outSnapshot.dump());
        entry["effects"] = effects;

        Json components = Json::array();
        components.pushBack(entry);
        Json out = Json::object();
        out["components"] = components;
        writeJson(response, 200, out);
    } catch (const std::exception& error) {
        writeJson(response, 500, transportError(std::string("live upload error: ") + error.what()));
    } catch (...) {
        writeJson(response, 500, transportError("live upload error"));
    }
}

// ============================================================
//  GET {prefix}/live.js
// ============================================================

void LiveServer::handleScript(const Http::Request&, Http::Response& response)
{
    response.setStatus(200);
    response.setHeader("Content-Type", "application/javascript; charset=utf-8");
    response.setCacheControl("public, max-age=3600");
    response.setBody(nova::Live::script());
}

// ============================================================
//  WebSocket {prefix}/ws
// ============================================================

std::string LiveServer::handleSocketMessage(const std::string& message)
{
    return socketMessageFor(*state_, message);
}

void LiveServer::attachWebSocket(WebSocketConnection& socket, const Http::Request&)
{
    const std::shared_ptr<State> state = state_;
    socket.setOnMessage([state, &socket](const WebSocketMessage& message) {
        if (message.opcode != WebSocketOpcode::Text) return;   // binary frames ignore
        socket.sendText(socketMessageFor(*state, message.data));
    });
}

} // namespace Live
} // namespace nova
