// ============================================================
//  nova::Api (Section C — API layer upgrade) self-check
//  OpenAPI, Resource, Paginator, Versioning, Webhook, Validator, Envelope
// ============================================================

#include <nova/Api/Api.hpp>
#include <nova/Api/Envelope.hpp>
#include <nova/Api/OpenApi.hpp>
#include <nova/Api/Paginator.hpp>
#include <nova/Api/Resource.hpp>
#include <nova/Api/Versioning.hpp>
#include <nova/Api/Webhook.hpp>
#include <nova/Http/Client.hpp>
#include <nova/Http/Server.hpp>
#include <nova/Test.hpp>

#include <atomic>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

using namespace nova;
using nova::Http::Request;
using nova::Http::Response;

namespace {

// test ke liye ek chhota transformer
class UserResource : public Api::Resource {
public:
    Json toArray(const Json& record) const override
    {
        Json out = Json::object();
        out["id"] = record["id"];
        out["name"] = record["name"];
        out["email"] = record["email"];
        out["password"] = record["password"];
        return out;
    }
};

Json userRecord(int id, const std::string& name)
{
    Json record = Json::object();
    record["id"] = id;
    record["name"] = name;
    record["email"] = name + "@example.com";
    record["password"] = "hash";
    return record;
}

} // namespace

NOVA_TEST_MAIN("nova::Api upgrade (Section C)")

    // ========================================================
    //  1) OpenAPI generation
    // ========================================================
    {
        Router router;
        router.get("/api/users", [](const Request&, Response&) {}).name("users.index");
        router.get("/api/users/{id}", [](const Request&, Response&) {}).name("users.show");
        router.post("/api/users", [](const Request&, Response&) {}).name("users.store");
        router.del("/api/users/{id}", [](const Request&, Response&) {});
        router.get("/files/{path*}", [](const Request&, Response&) {});
        router.get("/static/*", [](const Request&, Response&) {});
        router.any("/api/ping", [](const Request&, Response&) {});
        router.get("/api/me", [](const Request&, Response&) {})
              .middleware(std::vector<std::string>{"auth"});

        const Json doc = Api::openApi(router, "Nova API", "1.0.0", "Test API");

        NOVA_CHECK_STR_EQ(doc["openapi"].asString(), "3.0.3");
        NOVA_CHECK_STR_EQ(doc["info"]["title"].asString(), "Nova API");
        NOVA_CHECK_STR_EQ(doc["info"]["version"].asString(), "1.0.0");
        NOVA_CHECK_STR_EQ(doc["info"]["description"].asString(), "Test API");
        NOVA_CHECK_TRUE(doc["paths"].isObject());
        NOVA_CHECK_TRUE(doc["paths"].contains("/api/users"));
        NOVA_CHECK_TRUE(doc["paths"].contains("/api/users/{id}"));
        NOVA_CHECK_TRUE(doc["paths"]["/api/users"].contains("get"));
        NOVA_CHECK_TRUE(doc["paths"]["/api/users"].contains("post"));
        NOVA_CHECK_TRUE(doc["paths"]["/api/users/{id}"].contains("delete"));

        // path params {id} se
        const Json params = doc["paths"]["/api/users/{id}"]["get"]["parameters"];
        NOVA_CHECK_TRUE(params.isArray());
        NOVA_CHECK_EQ(params.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(params[0]["name"].asString(), "id");
        NOVA_CHECK_STR_EQ(params[0]["in"].asString(), "path");
        NOVA_CHECK_TRUE(params[0]["required"].toBool());

        // {path*} -> {path}, "/static/*" -> {wildcard}
        NOVA_CHECK_TRUE(doc["paths"].contains("/files/{path}"));
        NOVA_CHECK_TRUE(doc["paths"].contains("/static/{wildcard}"));

        // tags: pehla path segment
        NOVA_CHECK_STR_EQ(doc["paths"]["/api/users"]["get"]["tags"][0].asString(), "api");
        NOVA_CHECK_STR_EQ(doc["paths"]["/files/{path}"]["get"]["tags"][0].asString(), "files");

        // route name -> operationId
        NOVA_CHECK_STR_EQ(doc["paths"]["/api/users"]["get"]["operationId"].asString(),
                          "users.index");
        NOVA_CHECK_TRUE(doc["paths"]["/api/users/{id}"]["get"]["operationId"].isString());

        // "*" route har method par
        NOVA_CHECK_TRUE(doc["paths"]["/api/ping"].contains("get"));
        NOVA_CHECK_TRUE(doc["paths"]["/api/ping"].contains("post"));
        NOVA_CHECK_TRUE(doc["paths"]["/api/ping"].contains("delete"));

        // responses
        NOVA_CHECK_TRUE(doc["paths"]["/api/users"]["get"]["responses"].contains("200"));
        NOVA_CHECK_TRUE(doc["paths"]["/api/users"]["post"]["responses"].contains("422"));
        NOVA_CHECK_FALSE(doc["paths"]["/api/users"]["get"]["responses"].contains("422"));
        NOVA_CHECK_STR_EQ(
            doc["paths"]["/api/users"]["get"]["responses"]["200"]["content"]["application/json"]
               ["schema"]["$ref"].asString(),
            "#/components/schemas/SuccessResponse");
        NOVA_CHECK_TRUE(doc["paths"]["/api/me"]["get"]["responses"].contains("401"));
        NOVA_CHECK_STR_EQ(doc["paths"]["/api/me"]["get"]["x-nova-middleware"][0].asString(),
                          "auth");

        // components + tags + servers
        NOVA_CHECK_TRUE(doc["components"]["schemas"].contains("SuccessResponse"));
        NOVA_CHECK_TRUE(doc["components"]["schemas"].contains("ErrorResponse"));
        NOVA_CHECK_TRUE(doc["components"]["schemas"].contains("ValidationErrorResponse"));
        NOVA_CHECK_TRUE(doc["tags"].isArray());
        NOVA_CHECK_EQ(doc["tags"].size(), static_cast<std::size_t>(3));
        NOVA_CHECK_STR_EQ(doc["servers"][0]["url"].asString(), "/");

        // JSON valid hai (dump -> parse wapas)
        const std::string text = Api::openApiJson(router, "Nova API", "1.0.0", 2);
        Json parsed;
        NOVA_CHECK_TRUE(Json::tryParse(text, parsed));
        NOVA_CHECK_STR_EQ(parsed["info"]["title"].asString(), "Nova API");

        const Response res = Api::openApiResponse(router, "Nova API", "1.0.0");
        NOVA_CHECK_EQ(res.status(), 200);
        NOVA_CHECK_STR_EQ(res.json()["openapi"].asString(), "3.0.3");

        // khali router bhi valid doc deta hai
        Router empty;
        const Json emptyDoc = Api::openApi(empty, "Empty", "0.1.0");
        NOVA_CHECK_TRUE(emptyDoc["paths"].isObject());
        NOVA_CHECK_EQ(emptyDoc["paths"].size(), static_cast<std::size_t>(0));
    }

    // ========================================================
    //  2) Resource / transformer
    // ========================================================
    {
        UserResource resource;
        const Json record = userRecord(7, "asha");

        // default toArray (subclass)
        const Json full = resource.transform(record);
        NOVA_CHECK_STR_EQ(full["name"].asString(), "asha");
        NOVA_CHECK_TRUE(full.contains("password"));

        // only: sirf chune hue fields, usi order me
        UserResource only;
        only.only({"id", "name"});
        const Json picked = only.transform(record);
        NOVA_CHECK_EQ(picked.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_TRUE(picked.contains("id"));
        NOVA_CHECK_TRUE(picked.contains("name"));
        NOVA_CHECK_FALSE(picked.contains("email"));
        NOVA_CHECK_FALSE(picked.contains("password"));
        NOVA_CHECK_STR_EQ(picked.keys()[0], "id");

        // except
        UserResource except;
        except.except("password");
        const Json safe = except.transform(record);
        NOVA_CHECK_FALSE(safe.contains("password"));
        NOVA_CHECK_TRUE(safe.contains("email"));
        NOVA_CHECK_EQ(safe.size(), static_cast<std::size_t>(3));

        // rename
        UserResource renamed;
        renamed.except("password").rename("name", "full_name");
        const Json re = renamed.transform(record);
        NOVA_CHECK_FALSE(re.contains("name"));
        NOVA_CHECK_STR_EQ(re["full_name"].asString(), "asha");

        // with: extras merge
        UserResource extras;
        extras.except("password").with("role", "admin");
        NOVA_CHECK_STR_EQ(extras.transform(record)["role"].asString(), "admin");

        // whenLoaded: null -> key lagti hi nahi
        UserResource loaded;
        loaded.whenLoaded("posts", Json());
        NOVA_CHECK_FALSE(loaded.transform(record).contains("posts"));

        UserResource loadedOk;
        Json posts = Json::array();
        posts.pushBack(Json("p1"));
        loadedOk.whenLoaded("posts", posts);
        const Json withPosts = loadedOk.transform(record);
        NOVA_CHECK_TRUE(withPosts.contains("posts"));
        NOVA_CHECK_EQ(withPosts["posts"].size(), static_cast<std::size_t>(1));

        // item / collection / wrap
        UserResource wrapRes;
        wrapRes.only({"id"}).with("extra", true);
        const Json item = wrapRes.item(record);
        NOVA_CHECK_TRUE(item.contains("data"));
        NOVA_CHECK_EQ(item["data"]["id"].toInt(), 7);
        NOVA_CHECK_TRUE(item["data"]["extra"].toBool());

        std::vector<Json> records;
        records.push_back(userRecord(1, "a"));
        records.push_back(userRecord(2, "b"));
        const Json collection = wrapRes.collection(records);
        NOVA_CHECK_EQ(collection["data"].size(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(collection["data"][1]["id"].toInt(), 2);

        Json arrayJson = Json::array();
        arrayJson.pushBack(userRecord(3, "c"));
        NOVA_CHECK_EQ(wrapRes.collection(arrayJson)["data"].size(), static_cast<std::size_t>(1));

        // base class default: record jaisa hi
        Api::Resource plain;
        const Json same = plain.transform(record);
        NOVA_CHECK_STR_EQ(same["password"].asString(), "hash");
        NOVA_CHECK_EQ(Api::Resource::wrap(record)["data"]["id"].toInt(), 7);
    }

    // ========================================================
    //  3) Paginator
    // ========================================================
    {
        std::vector<Json> all;
        for (int i = 1; i <= 40; ++i) all.push_back(userRecord(i, "u" + std::to_string(i)));

        // default: page 1, per_page 15
        Request req = Request::create("GET", "/api/users");
        Api::Paginator p = Api::Paginator::fromRequest(req, all);
        NOVA_CHECK_EQ(p.page(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(p.perPage(), static_cast<std::size_t>(15));
        NOVA_CHECK_EQ(p.total(), static_cast<std::size_t>(40));
        NOVA_CHECK_EQ(p.lastPage(), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(p.items().size(), static_cast<std::size_t>(15));
        NOVA_CHECK_EQ(p.from(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(p.to(), static_cast<std::size_t>(15));
        NOVA_CHECK_TRUE(p.hasMore());
        NOVA_CHECK_EQ(p.meta()["total"].toInt(), 40);
        NOVA_CHECK_EQ(p.meta()["lastPage"].toInt(), 3);
        NOVA_CHECK_EQ(p.meta()["from"].toInt(), 1);
        NOVA_CHECK_EQ(p.meta()["to"].toInt(), 15);

        // page=2&per_page=10
        Request req2 = Request::create("GET", "/api/users?page=2&per_page=10");
        Api::Paginator p2 = Api::Paginator::fromRequest(req2, all);
        NOVA_CHECK_EQ(p2.page(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(p2.perPage(), static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(p2.lastPage(), static_cast<std::size_t>(4));
        NOVA_CHECK_EQ(p2.items().size(), static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(p2.items()[0]["id"].toInt(), 11);
        NOVA_CHECK_EQ(p2.from(), static_cast<std::size_t>(11));
        NOVA_CHECK_EQ(p2.to(), static_cast<std::size_t>(20));

        // links
        const Json links = p2.links();
        NOVA_CHECK_STR_EQ(links["self"].asString(), "/api/users?page=2&per_page=10");
        NOVA_CHECK_STR_EQ(links["first"].asString(), "/api/users?page=1&per_page=10");
        NOVA_CHECK_STR_EQ(links["last"].asString(), "/api/users?page=4&per_page=10");
        NOVA_CHECK_STR_EQ(links["prev"].asString(), "/api/users?page=1&per_page=10");
        NOVA_CHECK_STR_EQ(links["next"].asString(), "/api/users?page=3&per_page=10");
        NOVA_CHECK_FALSE(p.links().contains("prev"));
        NOVA_CHECK_TRUE(p.links().contains("next"));

        // bounds: per_page 1000 -> 100 ; page 0 -> 1 ; page 999 -> lastPage
        Request big = Request::create("GET", "/api/users?per_page=1000&page=0");
        Api::Paginator pb = Api::Paginator::fromRequest(big, all);
        NOVA_CHECK_EQ(pb.perPage(), static_cast<std::size_t>(100));
        NOVA_CHECK_EQ(pb.page(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(pb.items().size(), static_cast<std::size_t>(40));

        Request far = Request::create("GET", "/api/users?page=999&per_page=15");
        Api::Paginator pf = Api::Paginator::fromRequest(far, all);
        NOVA_CHECK_EQ(pf.page(), static_cast<std::size_t>(3));
        NOVA_CHECK_EQ(pf.items().size(), static_cast<std::size_t>(10));

        // galat values -> default
        NOVA_CHECK_EQ(Api::Paginator::clampPerPage("abc", 15, 100), static_cast<std::size_t>(15));
        NOVA_CHECK_EQ(Api::Paginator::clampPerPage("-5", 15, 100), static_cast<std::size_t>(15));
        NOVA_CHECK_EQ(Api::Paginator::clampPerPage("", 15, 100), static_cast<std::size_t>(15));
        NOVA_CHECK_EQ(Api::Paginator::clampPage("0", 40, 15), static_cast<std::size_t>(1));

        // khali collection
        std::vector<Json> none;
        Api::Paginator pe = Api::Paginator::fromRequest(req, none);
        NOVA_CHECK_EQ(pe.total(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(pe.lastPage(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(pe.items().size(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(pe.from(), static_cast<std::size_t>(0));
        NOVA_CHECK_EQ(pe.to(), static_cast<std::size_t>(0));
        NOVA_CHECK_FALSE(pe.hasMore());

        // Json array overload + response envelope
        Json arrayJson = Json::array();
        for (const auto& item : all) arrayJson.pushBack(item);
        Api::Paginator pj = Api::Paginator::fromRequest(req2, arrayJson, 20, 50);
        NOVA_CHECK_EQ(pj.perPage(), static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(pj.total(), static_cast<std::size_t>(40));

        const Response res = p2.response();
        NOVA_CHECK_EQ(res.status(), 200);
        const Json body = res.json();
        NOVA_CHECK_TRUE(body["success"].toBool());
        NOVA_CHECK_EQ(body["data"].size(), static_cast<std::size_t>(10));
        NOVA_CHECK_EQ(body["meta"]["page"].toInt(), 2);
        NOVA_CHECK_EQ(body["meta"]["perPage"].toInt(), 10);
        NOVA_CHECK_TRUE(body.contains("links"));
        NOVA_CHECK_EQ(Api::Paginator::fromRequest(req, all).response().json()["meta"]
                          ["perPage"].toInt(), 15);
    }

    // ========================================================
    //  4) API versioning
    // ========================================================
    {
        NOVA_CHECK_STR_EQ(Api::normalizeVersion("2"), "v2");
        NOVA_CHECK_STR_EQ(Api::normalizeVersion("V3"), "v3");
        NOVA_CHECK_STR_EQ(Api::normalizeVersion(" v1 "), "v1");
        NOVA_CHECK_STR_EQ(Api::normalizeVersion(""), "");
        NOVA_CHECK_STR_EQ(Api::normalizeVersion("abc"), "");

        Request plain = Request::create("GET", "/users");
        NOVA_CHECK_STR_EQ(Api::versionFromRequest(plain), "v1");

        Request byHeader = Request::create("GET", "/users");
        byHeader.setHeader("X-API-Version", "2");
        NOVA_CHECK_STR_EQ(Api::versionFromRequest(byHeader), "v2");

        Request byAccept = Request::create("GET", "/users");
        byAccept.setHeader("Accept", "application/vnd.api+json;version=2");
        NOVA_CHECK_STR_EQ(Api::versionFromRequest(byAccept), "v2");

        Request byAcceptVendor = Request::create("GET", "/users");
        byAcceptVendor.setHeader("Accept", "application/vnd.nova.v3+json");
        NOVA_CHECK_STR_EQ(Api::versionFromRequest(byAcceptVendor), "v3");

        Request byAcceptPlain = Request::create("GET", "/users");
        byAcceptPlain.setHeader("Accept", "application/json");
        NOVA_CHECK_STR_EQ(Api::versionFromRequest(byAcceptPlain, "v2"), "v2");

        // versioned() se routes /v1/... par
        Router router;
        Api::versioned(router, "v1", [](Router& r) {
            r.get("/users", [](const Request&, Response& res) { res.setBody("v1 users"); });
        });
        Api::versioned(router, "2", [](Router& r) {
            r.get("/users", [](const Request&, Response& res) { res.setBody("v2 users"); });
        });
        Api::versioned(router, {"v3", "v4"}, [](Router& r) {
            r.get("/health", [](const Request&, Response& res) { res.setBody("ok"); });
        });

        Request v1 = Request::create("GET", "/v1/users");
        Response r1;
        router.handle(v1, r1);
        NOVA_CHECK_STR_EQ(r1.body(), "v1 users");

        Request v2 = Request::create("GET", "/v2/users");
        Response r2;
        router.handle(v2, r2);
        NOVA_CHECK_STR_EQ(r2.body(), "v2 users");

        Request v4 = Request::create("GET", "/v4/health");
        Response r4;
        router.handle(v4, r4);
        NOVA_CHECK_STR_EQ(r4.body(), "ok");

        // dispatchVersioned: /users + X-API-Version: 2 -> /v2/users
        Request loose = Request::create("GET", "/users");
        loose.setHeader("X-API-Version", "2");
        Response rl;
        NOVA_CHECK_TRUE(Api::dispatchVersioned(router, loose, rl));
        NOVA_CHECK_STR_EQ(rl.body(), "v2 users");

        // prefix pehle se hai to dobara nahi lagta
        Request already = Request::create("GET", "/v1/users");
        Response ra;
        NOVA_CHECK_TRUE(Api::dispatchVersioned(router, already, ra));
        NOVA_CHECK_STR_EQ(ra.body(), "v1 users");
        NOVA_CHECK_STR_EQ(already.path(), "/v1/users");

        // version middleware
        const RouteMiddleware mw = Api::apiVersion({"v1", "v2"});
        Request okReq = Request::create("GET", "/v2/users");
        okReq.setHeader("X-API-Version", "2");
        Response okRes;
        NOVA_CHECK_TRUE(mw(okReq, okRes));
        NOVA_CHECK_STR_EQ(okRes.header("X-API-Version"), "v2");

        Request badReq = Request::create("GET", "/users");
        badReq.setHeader("X-API-Version", "9");
        Response badRes;
        NOVA_CHECK_FALSE(mw(badReq, badRes));
        NOVA_CHECK_EQ(badRes.status(), 406);
        NOVA_CHECK_STR_EQ(badRes.json()["code"].asString(), "BAD_REQUEST");
        NOVA_CHECK_FALSE(badRes.json()["success"].toBool());
    }

    // ========================================================
    //  5) Webhook signing / verification
    // ========================================================
    {
        const std::string secret = "whsec_test_key";
        const std::string payload = R"({"event":"order.paid","id":42})";
        const long long ts = 1700000000;

        const std::string header = Api::signWebhook(payload, secret, ts);
        NOVA_CHECK_TRUE(header.rfind("t=1700000000,v1=", 0) == 0);
        NOVA_CHECK_STR_EQ(header.substr(0, 16), "t=1700000000,v1=");
        NOVA_CHECK_EQ(header.size(), static_cast<std::size_t>(16 + 64));
        NOVA_CHECK_STR_EQ(Api::webhookSignature(payload, secret, ts),
                          header.substr(header.find("v1=") + 3));
        NOVA_CHECK_STR_EQ(std::string(Api::webhookHeaderName()), "X-Nova-Signature");

        // valid
        std::string reason;
        NOVA_CHECK_TRUE(Api::verifyWebhook(payload, header, secret, 300, ts + 10, &reason));
        NOVA_CHECK_STR_EQ(reason, "");

        // exact tolerance edge
        NOVA_CHECK_TRUE(Api::verifyWebhook(payload, header, secret, 300, ts + 300));
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload, header, secret, 300, ts + 301, &reason));
        NOVA_CHECK_STR_EQ(reason, "timestamp outside tolerance");
        // purana timestamp (future side bhi)
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload, header, secret, 300, ts - 500));

        // galat secret
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload, header, "wrong", 300, ts + 1, &reason));
        NOVA_CHECK_STR_EQ(reason, "signature mismatch");

        // payload tampered
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload + " ", header, secret, 300, ts + 1));

        // header galat / khali
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload, "", secret, 300, ts + 1, &reason));
        NOVA_CHECK_STR_EQ(reason, "missing signature header");
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload, "garbage", secret, 300, ts + 1, &reason));
        NOVA_CHECK_STR_EQ(reason, "missing timestamp");
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload, "t=1700000000", secret, 300, ts + 1, &reason));
        NOVA_CHECK_STR_EQ(reason, "missing v1 signature");
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload, "t=abc,v1=deadbeef", secret, 300, ts + 1, &reason));
        NOVA_CHECK_STR_EQ(reason, "invalid timestamp");
        NOVA_CHECK_FALSE(Api::verifyWebhook(payload, header, "", 300, ts + 1, &reason));
        NOVA_CHECK_STR_EQ(reason, "empty secret");

        // spaces + extra v1 (key rotation)
        const std::string rotated = "t=1700000000, v1=deadbeef, v1=" + Api::webhookSignature(payload, secret, ts);
        NOVA_CHECK_TRUE(Api::verifyWebhook(payload, rotated, secret, 300, ts + 5));

        // tolerance 0 -> timestamp check band
        NOVA_CHECK_TRUE(Api::verifyWebhook(payload, header, secret, 0, ts + 999999));

        // timestamp 0 -> abhi ka time
        const std::string live = Api::signWebhook(payload, secret);
        NOVA_CHECK_TRUE(live.rfind("t=", 0) == 0);
        NOVA_CHECK_TRUE(Api::verifyWebhook(payload, live, secret, 300));
        NOVA_CHECK_TRUE(Api::verifyWebhook("", Api::signWebhook("", secret), secret, 300));
    }

    // ========================================================
    //  6) Webhook delivery + retry (local fake server)
    // ========================================================
    {
        std::atomic<int> hits{0};
        std::atomic<int> failuresLeft{2};
        std::mutex seenMutex;
        std::string lastSignature;
        std::string lastBody;
        auto seenSignature = [&]() {
            std::lock_guard<std::mutex> lock(seenMutex);
            return lastSignature;
        };
        auto seenBody = [&]() {
            std::lock_guard<std::mutex> lock(seenMutex);
            return lastBody;
        };

        Server server;
        server.setHost("127.0.0.1").setPort(0).setTimeout(5);
        server.onRequest([&](const Request& req, Response& res) {
            hits.fetch_add(1);
            {
                std::lock_guard<std::mutex> lock(seenMutex);
                lastSignature = req.header("X-Nova-Signature");
                lastBody = req.body();
            }
            if (failuresLeft.load() > 0) {
                failuresLeft.fetch_sub(1);
                res = Response::json(Json::object(), 500);
                return;
            }
            res = Response::json(Json::object(), 200);
        });
        NOVA_CHECK_TRUE(server.startAsync());
        const std::string url = "http://127.0.0.1:" + std::to_string(server.boundPort()) + "/hook";

        Json payload = Json::object();
        payload["event"] = "user.created";
        payload["id"] = 5;

        // pehle 2 attempts 500, teesra 200 -> delivered
        Api::WebhookDelivery d = Api::deliverWebhook(url, payload, "secret", 5, 5, 5);
        NOVA_CHECK_TRUE(d.delivered);
        NOVA_CHECK_EQ(d.attempts, 3);
        NOVA_CHECK_EQ(d.status, 200);
        NOVA_CHECK_EQ(hits.load(), 3);
        NOVA_CHECK_STR_EQ(d.error, "");
        NOVA_CHECK_STR_EQ(seenBody(), payload.dump());
        NOVA_CHECK_TRUE(Api::verifyWebhook(payload.dump(), seenSignature(), "secret", 300));

        // ab server 200 deta hai -> pehli hi baar me
        Api::WebhookDelivery d2 = Api::deliverWebhook(url, payload, "secret", 3, 5, 5);
        NOVA_CHECK_TRUE(d2.delivered);
        NOVA_CHECK_EQ(d2.attempts, 1);
        NOVA_CHECK_EQ(d2.status, 200);

        // 4xx par retry nahi
        std::atomic<int> notFoundHits{0};
        Server reject;
        reject.setHost("127.0.0.1").setPort(0).setTimeout(5);
        reject.onRequest([&](const Request&, Response& res) {
            notFoundHits.fetch_add(1);
            res = Response::json(Json::object(), 404);
        });
        NOVA_CHECK_TRUE(reject.startAsync());
        const std::string rejectUrl =
            "http://127.0.0.1:" + std::to_string(reject.boundPort()) + "/hook";
        Api::WebhookDelivery d3 = Api::deliverWebhook(rejectUrl, payload, "secret", 4, 5, 5);
        NOVA_CHECK_FALSE(d3.delivered);
        NOVA_CHECK_EQ(d3.attempts, 1);
        NOVA_CHECK_EQ(notFoundHits.load(), 1);
        NOVA_CHECK_EQ(d3.status, 404);
        NOVA_CHECK_STR_EQ(d3.error, "HTTP 404");

        // connection refused -> maxAttempts tak try, delivered false
        reject.stop();
        Api::WebhookDelivery d4 = Api::deliverWebhook(rejectUrl, payload, "secret", 2, 2, 5);
        NOVA_CHECK_FALSE(d4.delivered);
        NOVA_CHECK_EQ(d4.attempts, 2);
        NOVA_CHECK_EQ(d4.status, 0);
        NOVA_CHECK_TRUE(!d4.error.empty());

        // raw payload: signed bytes == bheje gaye bytes
        Api::WebhookDelivery d5 = Api::deliverWebhookRaw(url, R"({"a":1})", "secret", 1, 5, 0);
        NOVA_CHECK_TRUE(d5.delivered);
        NOVA_CHECK_STR_EQ(seenBody(), R"({"a":1})");
        NOVA_CHECK_TRUE(Api::verifyWebhook(R"({"a":1})", seenSignature(), "secret", 300));

        server.stop();
    }

    // ========================================================
    //  7) Validator upgrade
    // ========================================================
    {
        // ---- nested (dot notation) ----
        Json data = Json::object();
        Json user = Json::object();
        user["email"] = "not-an-email";
        user["name"] = "asha";
        data["user"] = user;

        Api::Validator v = Api::Validator::make(data, {
            {"user.email", "required|email"},
            {"user.name", "required|string|min:3"},
        });
        NOVA_CHECK_TRUE(v.fails());
        NOVA_CHECK_TRUE(v.errors().count("user.email") == 1);
        NOVA_CHECK_TRUE(v.errors().count("user.name") == 0);
        NOVA_CHECK_STR_EQ(v.errors().at("user.email").at(0),
                          "The user email field must be a valid email address.");

        Json good = Json::object();
        Json goodUser = Json::object();
        goodUser["email"] = "asha@example.com";
        goodUser["name"] = "asha";
        good["user"] = goodUser;
        Api::Validator vOk = Api::Validator::make(good, {
            {"user.email", "required|email"},
            {"user.name", "required|string|min:3"},
        });
        NOVA_CHECK_TRUE(vOk.passes());
        NOVA_CHECK_EQ(vOk.errors().size(), static_cast<std::size_t>(0));
        NOVA_CHECK_STR_EQ(vOk.firstError(), "");
        const Json cleanUser = vOk.validated();
        NOVA_CHECK_STR_EQ(cleanUser["user"]["email"].asString(), "asha@example.com");
        NOVA_CHECK_STR_EQ(cleanUser["user"]["name"].asString(), "asha");

        // missing nested field
        Api::Validator vMissing = Api::Validator::make(good, {{"user.phone", "required"}});
        NOVA_CHECK_TRUE(vMissing.fails());
        NOVA_CHECK_STR_EQ(vMissing.errors().at("user.phone").at(0),
                          "The user phone field is required.");

        // array index bhi chalega
        Json listData = Json::object();
        Json list = Json::array();
        list.pushBack(Json("a"));
        list.pushBack(Json("b"));
        listData["tags"] = list;
        Api::Validator vIndex = Api::Validator::make(listData, {{"tags.1", "required|string"}});
        NOVA_CHECK_TRUE(vIndex.passes());
        Api::Validator vIndexBad = Api::Validator::make(listData, {{"tags.5", "required"}});
        NOVA_CHECK_TRUE(vIndexBad.fails());

        // ---- wildcard rules ----
        Json order = Json::object();
        Json items = Json::array();
        Json i1 = Json::object();
        i1["name"] = "pen";
        i1["qty"] = 2;
        Json i2 = Json::object();
        i2["name"] = "";
        i2["qty"] = 0;
        items.pushBack(i1);
        items.pushBack(i2);
        order["items"] = items;

        Api::Validator vw = Api::Validator::make(order, {
            {"items.*.name", "required|string|min:2"},
            {"items.*.qty", "required|integer|min:1"},
        });
        NOVA_CHECK_TRUE(vw.fails());
        NOVA_CHECK_TRUE(vw.errors().count("items.1.name") == 1);
        NOVA_CHECK_TRUE(vw.errors().count("items.1.qty") == 1);
        NOVA_CHECK_TRUE(vw.errors().count("items.0.name") == 0);
        NOVA_CHECK_STR_EQ(vw.errors().at("items.1.name").at(0),
                          "The items 1 name field must be at least 2.");

        Json cleanOrder = Json::object();
        Json cleanItems = Json::array();
        cleanItems.pushBack(i1);
        cleanOrder["items"] = cleanItems;
        Api::Validator vwOk = Api::Validator::make(cleanOrder, {
            {"items.*.name", "required|string|min:2"},
            {"items.*.qty", "required|integer|min:1"},
        });
        NOVA_CHECK_TRUE(vwOk.passes());

        // khali array -> wildcard rule koi error nahi
        Json emptyOrder = Json::object();
        emptyOrder["items"] = Json::array();
        Api::Validator vwEmpty = Api::Validator::make(emptyOrder, {{"items.*.name", "required"}});
        NOVA_CHECK_TRUE(vwEmpty.passes());

        // ---- custom messages ----
        Json badData = Json::object();
        badData["email"] = "nope";
        Api::Validator vm = Api::Validator::make(badData, {
            {"email", "required|email"},
            {"name", "required"},
        });
        vm.messages({
            {"email.email", "Email galat hai: :value"},
            {"name.required", ":attribute chahiye"},
        });
        NOVA_CHECK_TRUE(vm.fails());
        NOVA_CHECK_STR_EQ(vm.errors().at("email").at(0), "Email galat hai: nope");
        NOVA_CHECK_STR_EQ(vm.errors().at("name").at(0), "name chahiye");

        // sirf rule se message (sab fields par)
        Api::Validator vr = Api::Validator::make(badData, {{"name", "required"}});
        vr.message("required", "Kuch to bharo");
        NOVA_CHECK_STR_EQ(vr.errors().at("name").at(0), "Kuch to bharo");

        // wildcard par custom message
        Api::Validator vwm = Api::Validator::make(order, {{"items.*.name", "min:2"}});
        vwm.message("items.*.name.min", "Har item ka naam do");
        NOVA_CHECK_STR_EQ(vwm.errors().at("items.1.name").at(0), "Har item ka naam do");

        // ---- file / image / mimes ----
        Json upload = Json::object();
        upload["size"] = 2048;
        upload["mime"] = "image/png";
        upload["name"] = "photo.png";

        Json fileData = Json::object();
        fileData["avatar"] = upload;
        Api::Validator vf = Api::Validator::make(fileData, {
            {"avatar", "required|file|image|mimes:png,jpg"},
        });
        NOVA_CHECK_TRUE(vf.passes());

        Api::Validator vfMax = Api::Validator::make(fileData, {{"avatar", "file|max:1024"}});
        NOVA_CHECK_TRUE(vfMax.fails());
        NOVA_CHECK_STR_EQ(vfMax.errors().at("avatar").at(0),
                          "The avatar field must not be greater than 1024.");

        Json pdf = Json::object();
        pdf["size"] = 100;
        pdf["mime"] = "application/pdf";
        pdf["name"] = "doc.pdf";
        Json pdfData = Json::object();
        pdfData["avatar"] = pdf;
        Api::Validator vImage = Api::Validator::make(pdfData, {{"avatar", "image"}});
        NOVA_CHECK_TRUE(vImage.fails());
        NOVA_CHECK_STR_EQ(vImage.errors().at("avatar").at(0),
                          "The avatar field must be an image.");
        Api::Validator vMimes = Api::Validator::make(pdfData, {{"avatar", "mimes:png,jpg"}});
        NOVA_CHECK_TRUE(vMimes.fails());
        NOVA_CHECK_STR_EQ(vMimes.errors().at("avatar").at(0),
                          "The avatar field must be a file of type: png,jpg.");
        Api::Validator vMimesOk = Api::Validator::make(pdfData, {{"avatar", "mimes:pdf"}});
        NOVA_CHECK_TRUE(vMimesOk.passes());

        // size 0 -> file nahi hai
        Json emptyFile = Json::object();
        emptyFile["size"] = 0;
        emptyFile["name"] = "x.png";
        Json emptyData = Json::object();
        emptyData["avatar"] = emptyFile;
        Api::Validator vEmpty = Api::Validator::make(emptyData, {{"avatar", "file"}});
        NOVA_CHECK_TRUE(vEmpty.fails());
        NOVA_CHECK_STR_EQ(vEmpty.errors().at("avatar").at(0),
                          "The avatar field must be a file.");

        // string path bhi file maana jaata hai
        Json pathData = Json::object();
        pathData["avatar"] = "/tmp/uploads/cat.jpg";
        NOVA_CHECK_TRUE(Api::Validator::make(pathData, {{"avatar", "file|image"}}).passes());
        NOVA_CHECK_FALSE(Api::Validator::make(pathData, {{"avatar", "mimes:png"}}).passes());

        // ---- unique / exists (callback) ----
        Json uniqueData = Json::object();
        uniqueData["email"] = "taken@example.com";
        uniqueData["id"] = 9;

        Api::Validator vu = Api::Validator::make(uniqueData, {{"email", "required|email|unique"}});
        vu.unique("email", [](const Json& value) { return value.asString() != "taken@example.com"; });
        NOVA_CHECK_TRUE(vu.fails());
        NOVA_CHECK_STR_EQ(vu.errors().at("email").at(0),
                          "The email has already been taken.");

        Json freeData = Json::object();
        freeData["email"] = "free@example.com";
        Api::Validator vuOk = Api::Validator::make(freeData, {{"email", "required|email|unique"}});
        vuOk.unique("email", [](const Json& value) { return value.asString() != "taken@example.com"; });
        NOVA_CHECK_TRUE(vuOk.passes());

        // callback na do -> rule skip (fail nahi)
        Api::Validator vuSkip = Api::Validator::make(uniqueData, {{"email", "unique"}});
        NOVA_CHECK_TRUE(vuSkip.passes());

        // exists
        Api::Validator ve = Api::Validator::make(uniqueData, {{"id", "integer|exists"}});
        ve.exists("id", [](const Json& value) { return value.toInt() == 9; });
        NOVA_CHECK_TRUE(ve.passes());
        Api::Validator veBad = Api::Validator::make(uniqueData, {{"id", "integer|exists"}});
        veBad.exists("id", [](const Json& value) { return value.toInt() == 1; });
        NOVA_CHECK_TRUE(veBad.fails());
        NOVA_CHECK_STR_EQ(veBad.errors().at("id").at(0), "The selected id is invalid.");

        // purane rules abhi bhi chalte hain
        Json oldData = Json::object();
        oldData["name"] = "nova";
        oldData["age"] = 30;
        oldData["role"] = "admin";
        Api::Validator old = Api::Validator::make(oldData, {
            {"name", "required|string|min:3|max:10"},
            {"age", "required|integer|between:1,120"},
            {"role", "in:admin,user"},
            {"missing", "nullable"},
        });
        NOVA_CHECK_TRUE(old.passes());
        NOVA_CHECK_STR_EQ(old.validated()["name"].asString(), "nova");
        NOVA_CHECK_FALSE(old.validated().contains("missing"));

        // non-object body
        Api::Validator vBad = Api::Validator::make(Json("text"), {{"name", "required"}});
        NOVA_CHECK_TRUE(vBad.fails());
        NOVA_CHECK_TRUE(vBad.errors().count("_") == 1);

        // validationError envelope
        const Response vres = Api::validationError(vm.errors());
        NOVA_CHECK_EQ(vres.status(), 422);
        NOVA_CHECK_FALSE(vres.json()["success"].toBool());
        NOVA_CHECK_TRUE(vres.json()["errors"].isObject());
    }

    // ========================================================
    //  8) Response envelope + error codes
    // ========================================================
    {
        NOVA_CHECK_STR_EQ(std::string(Api::errorCodeName(Api::ErrorCode::Ok)), "OK");
        NOVA_CHECK_STR_EQ(std::string(Api::errorCodeName(Api::ErrorCode::ValidationFailed)),
                          "VALIDATION_FAILED");
        NOVA_CHECK_STR_EQ(std::string(Api::errorCodeName(Api::ErrorCode::NotFound)), "NOT_FOUND");
        NOVA_CHECK_EQ(Api::errorCodeStatus(Api::ErrorCode::ValidationFailed), 422);
        NOVA_CHECK_EQ(Api::errorCodeStatus(Api::ErrorCode::NotFound), 404);
        NOVA_CHECK_EQ(Api::errorCodeStatus(Api::ErrorCode::Forbidden), 403);
        NOVA_CHECK_EQ(Api::errorCodeStatus(Api::ErrorCode::TooManyRequests), 429);
        NOVA_CHECK_EQ(Api::errorCodeStatus(Api::ErrorCode::InternalError), 500);
        NOVA_CHECK_TRUE(Api::errorCodeFromStatus(404) == Api::ErrorCode::NotFound);
        NOVA_CHECK_TRUE(Api::errorCodeFromStatus(422) == Api::ErrorCode::ValidationFailed);
        NOVA_CHECK_TRUE(Api::errorCodeFromStatus(503) == Api::ErrorCode::ServiceUnavailable);
        NOVA_CHECK_TRUE(Api::errorCodeFromStatus(500) == Api::ErrorCode::InternalError);

        Json payload = Json::object();
        payload["id"] = 3;

        const Json env = Api::envelope(payload, "Fetched");
        NOVA_CHECK_TRUE(env["success"].toBool());
        NOVA_CHECK_STR_EQ(env["message"].asString(), "Fetched");
        NOVA_CHECK_STR_EQ(env["code"].asString(), "OK");
        NOVA_CHECK_EQ(env["data"]["id"].toInt(), 3);

        const Json envErr = Api::envelopeError(Api::ErrorCode::NotFound, "Nahi mila");
        NOVA_CHECK_FALSE(envErr["success"].toBool());
        NOVA_CHECK_STR_EQ(envErr["code"].asString(), "NOT_FOUND");
        NOVA_CHECK_FALSE(envErr.contains("errors"));

        const Response okRes = Api::success(payload);
        NOVA_CHECK_EQ(okRes.status(), 200);
        NOVA_CHECK_STR_EQ(okRes.json()["code"].asString(), "OK");
        NOVA_CHECK_TRUE(okRes.isJson());

        Json errors = Json::object();
        Json list = Json::array();
        list.pushBack("Email chahiye");
        errors["email"] = list;
        const Response failRes = Api::failure(Api::ErrorCode::ValidationFailed, "Invalid", errors);
        NOVA_CHECK_EQ(failRes.status(), 422);
        NOVA_CHECK_STR_EQ(failRes.json()["code"].asString(), "VALIDATION_FAILED");
        NOVA_CHECK_STR_EQ(failRes.json()["errors"]["email"][0].asString(), "Email chahiye");

        // exception mapper
        const Response mapped = Api::guarded([]() -> Response {
            throw std::runtime_error("boom");
        });
        NOVA_CHECK_EQ(mapped.status(), 500);
        NOVA_CHECK_FALSE(mapped.json()["success"].toBool());
        NOVA_CHECK_STR_EQ(mapped.json()["code"].asString(), "INTERNAL_ERROR");
        NOVA_CHECK_STR_EQ(mapped.json()["message"].asString(), "Internal server error");
        NOVA_CHECK_STR_EQ(mapped.json()["errors"]["detail"][0].asString(), "boom");

        // ApiException apna code/status rakhta hai
        const Response apiErr = Api::guarded([]() -> Response {
            throw Api::ApiException(Api::ErrorCode::Forbidden, "Banned");
        });
        NOVA_CHECK_EQ(apiErr.status(), 403);
        NOVA_CHECK_STR_EQ(apiErr.json()["code"].asString(), "FORBIDDEN");
        NOVA_CHECK_STR_EQ(apiErr.json()["message"].asString(), "Banned");

        // guarded: happy path
        const Response fine = Api::guarded([]() -> Response {
            return Api::success(Json::object(), "All good");
        });
        NOVA_CHECK_EQ(fine.status(), 200);
        NOVA_CHECK_STR_EQ(fine.json()["message"].asString(), "All good");

        // fromException direct
        Api::ApiException ex(Api::ErrorCode::Conflict, "Duplicate", errors);
        const Response exRes = Api::fromException(ex);
        NOVA_CHECK_EQ(exRes.status(), 409);
        NOVA_CHECK_STR_EQ(exRes.json()["code"].asString(), "CONFLICT");
        NOVA_CHECK_STR_EQ(exRes.json()["errors"]["email"][0].asString(), "Email chahiye");
        NOVA_CHECK_EQ(ex.status(), 409);

        // non-ApiException exception
        const Response stdRes = Api::fromException(std::logic_error("bad logic"));
        NOVA_CHECK_EQ(stdRes.status(), 500);
        NOVA_CHECK_STR_EQ(stdRes.json()["errors"]["detail"][0].asString(), "bad logic");

        // purane helpers abhi bhi wahi shape dete hain
        const Response legacy = Api::ok(payload, "OK");
        NOVA_CHECK_TRUE(legacy.json()["success"].toBool());
        NOVA_CHECK_EQ(legacy.status(), 200);
        const Response legacyErr = Api::notFound("missing");
        NOVA_CHECK_EQ(legacyErr.status(), 404);
        NOVA_CHECK_FALSE(legacyErr.json()["success"].toBool());
    }

NOVA_TEST_END()
