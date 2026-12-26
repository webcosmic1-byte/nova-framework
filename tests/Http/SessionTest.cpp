// ============================================================
//  nova::Session + nova::SessionStore self-check
// ============================================================

#include <nova/Http/Session.hpp>

#include <cstdio>
#include <ctime>
#include <string>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

} // namespace

int main()
{
    std::printf("nova::Session self-check\n");
    std::printf("========================\n\n");

    // ---- new session ----
    {
        Session s;
        checkBool("id not empty", !s.id().empty(), true);
        checkInt("id is a uuid (36)", static_cast<long long>(s.id().size()), 36);
        checkBool("isValidId", Session::isValidId(s.id()), true);
        checkBool("isValidId bad char", Session::isValidId("a b"), false);
        checkBool("isValidId empty", Session::isValidId(""), false);
        checkBool("isValidId too long", Session::isValidId(std::string(200, 'a')), false);
        checkBool("not expired", s.isExpired(), false);
        checkInt("default lifetime", s.lifetime(), 1800);
        checkBool("isEmpty", s.isEmpty(), true);
        checkInt("count", static_cast<long long>(s.count()), 0);
        checkBool("ids differ", Session().id() != Session().id(), true);
    }

    // ---- data ----
    {
        Session s;
        s.set("user", "raj").setInt("visits", 1).setBool("admin", true).setDouble("score", 2.5);
        checkBool("has user", s.has("user"), true);
        checkStr("get user", s.get("user"), "raj");
        checkInt("getInt visits", s.getInt("visits"), 1);
        checkBool("getBool admin", s.getBool("admin"), true);
        checkBool("getBool missing default", s.getBool("nope", true), true);
        checkBool("getDouble", s.getDouble("score") == 2.5, true);
        checkStr("get missing default", s.get("nope", "d"), "d");
        checkInt("getInt bad -> default", s.getInt("user", -1), -1);
        checkInt("count", static_cast<long long>(s.count()), 4);
        checkInt("keys size", static_cast<long long>(s.keys().size()), 4);
        checkInt("values size", static_cast<long long>(s.values().size()), 4);
        checkBool("isEmpty false", s.isEmpty(), false);
        checkBool("isDirty", s.isDirty(), true);
        s.markClean();
        checkBool("markClean", s.isDirty(), false);
        checkStr("pull user", s.pull("user"), "raj");
        checkBool("pull removed it", s.has("user"), false);
        checkStr("pull missing default", s.pull("nope", "x"), "x");
        s.remove("visits");
        checkBool("remove", s.has("visits"), false);
        s.set("a", "1");
        s.forget("a");
        checkBool("forget", s.has("a"), false);
        s.setJson("cfg", Json::object({{"k", 1}}));
        checkInt("getJson", s.getJson("cfg")["k"].toInt(), 1);
        checkBool("getJson missing -> default null", s.getJson("nope").isNull(), true);
        s.setMany({{"x", "1"}, {"y", "2"}});
        checkStr("setMany", s.get("x") + s.get("y"), "12");
        s.clear();
        checkBool("clear", s.isEmpty(), true);
        s.set("z", "1");
        s.flush();
        checkBool("flush", s.isEmpty(), true);
    }

    // ---- list / counters ----
    {
        Session s;
        s.push("tags", "cpp").push("tags", "http").push("tags", "nova");
        checkStr("push", s.get("tags"), "cpp,http,nova");
        checkInt("getList size", static_cast<long long>(s.getList("tags").size()), 3);
        checkStr("getList[1]", s.getList("tags")[1], "http");
        checkInt("increment default", s.increment("n"), 1);
        checkInt("increment again", s.increment("n"), 2);
        checkInt("increment by 3", s.increment("n", 3), 5);
        checkInt("decrement", s.decrement("n"), 4);
        checkInt("decrement by 2", s.decrement("n", 2), 2);
        checkInt("counter stored", s.getInt("n"), 2);
    }

    // ---- flash ----
    {
        Session s;
        s.flash("notice", "Saved!");
        checkBool("hasFlash", s.hasFlash("notice"), true);
        checkStr("getFlash same request", s.getFlash("notice"), "Saved!");
        s.ageFlash();
        checkStr("getFlash next request", s.getFlash("notice"), "Saved!");
        s.ageFlash();
        checkBool("flash gone after next", s.hasFlash("notice"), false);
        checkStr("getFlash gone default", s.getFlash("notice", "none"), "none");
    }

    // ---- time ----
    {
        Session s;
        const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
        checkBool("createdAt ~ now", s.createdAt() >= now - 5 && s.createdAt() <= now + 5, true);
        checkBool("expiresAt > now", s.expiresAt() > now, true);
        s.setLifetime(60);
        checkInt("setLifetime", s.lifetime(), 60);
        s.setExpiresAt(now - 10);
        checkBool("isExpired past", s.isExpired(), true);
        checkBool("isExpired with now arg", s.isExpired(now), true);
        s.touch();
        checkBool("touch -> not expired", s.isExpired(), false);
        s.setExpiresAt(now + 100000);
        checkBool("isExpired(now) false", s.isExpired(now), false);
        checkBool("isExpired(future) true", s.isExpired(now + 200000), true);
    }

    // ---- id ----
    {
        Session s;
        const std::string oldId = s.id();
        s.set("k", "v");
        const std::string newId = s.regenerate();
        checkBool("regenerate changes id", newId != oldId, true);
        checkStr("regenerate keeps data", s.get("k"), "v");
        checkStr("id() is new id", s.id(), newId);
        checkStr("setId", s.setId("fixed-id").id(), "fixed-id");
    }

    // ---- serialisation ----
    {
        Session s("my-session");
        s.set("user", "raj").setInt("visits", 3);
        s.flash("notice", "hi");
        const std::string text = s.serialize();
        Session back = Session::deserialize(text);
        checkStr("deserialize id", back.id(), "my-session");
        checkStr("deserialize data", back.get("user"), "raj");
        checkInt("deserialize visits", back.getInt("visits"), 3);
        checkStr("deserialize flash", back.getFlash("notice"), "hi");
        checkInt("deserialize lifetime", back.lifetime(), s.lifetime());
        checkBool("deserialize == original", back == s, true);
        checkBool("tryDeserialize bad", Session::tryDeserialize("not json", back), false);
        checkBool("tryDeserialize non-object", Session::tryDeserialize("[1,2]", back), false);
        bool threw = false;
        try {
            (void)Session::deserialize("{bad");
        } catch (const std::exception&) {
            threw = true;
        }
        checkBool("deserialize throws on bad", threw, true);
        checkStr("toJson id", s.toJson()["id"].asString(), "my-session");
        checkStr("toCookieHeader", s.toCookieHeader(),
                 "session=my-session; Path=/; HttpOnly; SameSite=Lax");
    }

    // ---- SessionStore ----
    {
        SessionStore store;
        Session& a = store.create();
        const std::string aId = a.id();
        a.set("user", "raj");
        checkInt("store count 1", static_cast<long long>(store.count()), 1);
        checkBool("store exists", store.exists(aId), true);
        checkBool("find returns it", store.find(aId) != nullptr, true);
        checkStr("find data", store.find(aId)->get("user"), "raj");
        checkBool("find missing nullptr", store.find("nope") == nullptr, true);

        Session s2("fixed");
        s2.set("x", "1");
        checkBool("save new", store.save(s2), true);
        checkInt("store count 2", static_cast<long long>(store.count()), 2);
        checkBool("save invalid id", store.save(Session("bad id")), false);

        Session& c = store.create("chosen-id");
        checkStr("create with id", c.id(), "chosen-id");
        checkInt("store count 3", static_cast<long long>(store.count()), 3);

        // expired session find() se hat jata hai
        store.find(aId)->setExpiresAt(1);
        checkBool("expired find -> nullptr", store.find(aId) == nullptr, true);
        checkBool("expired removed from store", store.exists(aId), false);
        checkInt("store count 2 after expire", static_cast<long long>(store.count()), 2);

        checkInt("ids size", static_cast<long long>(store.ids().size()), 2);
        checkBool("destroy", store.destroy("fixed"), true);
        checkBool("destroy missing", store.destroy("fixed"), false);
        checkInt("count 1", static_cast<long long>(store.count()), 1);

        store.setLifetime(60);
        checkInt("store lifetime", store.lifetime(), 60);
        Session& d = store.create();
        checkInt("new session takes store lifetime", d.lifetime(), 60);
        checkInt("purgeExpired none", static_cast<long long>(store.purgeExpired()), 0);
        d.setExpiresAt(1);
        checkInt("purgeExpired one", static_cast<long long>(store.purgeExpired()), 1);
        store.clear();
        checkInt("clear", static_cast<long long>(store.count()), 0);

        store.setCookieName("sid");
        checkStr("cookieName", store.cookieName(), "sid");
        Cookie ck = store.cookieFor(Session("abc"));
        checkStr("cookieFor name", ck.name(), "sid");
        checkStr("cookieFor value", ck.value(), "abc");
        checkBool("cookieFor httpOnly", ck.isHttpOnly(), true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
