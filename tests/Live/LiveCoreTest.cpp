// ============================================================
//  nova::Live core (wave 1) — self-check
//
//  Sab kuch in-process hai: koi socket, koi file, koi network.
//  Har check deterministic hai (secret fixed, ids explicit).
// ============================================================

#include <nova/Encoding/Base64.hpp>
#include <nova/Live.hpp>
#include <nova/Test.hpp>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace nova;

namespace {

// ------------------------------------------------------------
//  Test component: Counter — props, hooks, action, computed, rule
// ------------------------------------------------------------
class Counter : public Live::Component {
public:
    // hook order yahan record hota hai
    std::vector<std::string> log;
    bool vetoCount = false;      // true = updating() veto karega
    int computedCalls = 0;

    Counter()
    {
        setName("counter");

        addProperty("count", Json(0));
        addProperty("name", Json(""));
        addProperty("label", Json("locked-value"));
        addProperty("tags", Json::array());

        lockProperty("label");

        addRule("name", "required|min:3");
        addRule("count", "integer|min:0");

        addComputed("doubled", [this] {
            ++computedCalls;
            return Json(get("count").toInt() * 2);
        });

        addAction("increment", [this](const std::vector<Json>& args) {
            const int by = args.empty() ? 1 : args[0].toInt();
            set("count", Json(get("count").toInt() + by));
            return Json(get("count"));
        });
        addAction("echo", [](const std::vector<Json>& args) {
            return args.empty() ? Json() : args[0];
        });
        addAction("boom", [](const std::vector<Json>&) -> Json {
            throw std::runtime_error("action phat gaya");
        });

        listen("refresh", "increment");
    }

    bool updating(const std::string& name, const Json& value) override
    {
        log.push_back("updating:" + name);
        (void)value;
        if (vetoCount && name == "count") return false;
        return true;
    }

    void updated(const std::string& name) override
    {
        log.push_back("updated:" + name);
    }

    void hydrate() override { log.push_back("hydrate"); }
    void dehydrate() override { log.push_back("dehydrate"); }
    void rendering() override { log.push_back("rendering"); }
    void rendered() override { log.push_back("rendered"); }

    std::string render() override
    {
        return "<span>count=" + get("count").dump() + "</span>";
    }
};

// ------------------------------------------------------------
//  Ek chhota component — validation rules ko ek-ek karke tolne ke liye
// ------------------------------------------------------------
class RuleBox : public Live::Component {
public:
    RuleBox()
    {
        setName("rulebox");
        addProperty("email", Json(""));
        addProperty("site", Json(""));
        addProperty("age", Json(0));
        addProperty("code", Json(""));
        addProperty("flag", Json(false));
        addProperty("when", Json(""));
        addProperty("password", Json(""));
        addProperty("password_confirmation", Json(""));
        addProperty("confirm", Json(""));
        addProperty("other", Json(""));
        addProperty("list", Json::array());
        addProperty("title", Json(""));
    }
    std::string render() override { return "<p>rules</p>"; }
};

// snapshot se props ka ek property nikalo (shortcut)
Json propOf(const Json& snapshot, const std::string& key)
{
    return snapshot["data"][key];
}

} // namespace

NOVA_TEST_MAIN("nova::Live core")

    // checksum secret fix — poore test me yahi
    Live::Component::setChecksumSecret("test-secret-key-123");

    // ============================================================
    //  1. Properties: get / set / hooks ka order
    // ============================================================
    {
        Counter c;
        NOVA_CHECK_TRUE(c.hasProperty("count"));
        NOVA_CHECK_FALSE(c.hasProperty("nope"));
        NOVA_CHECK_EQ(c.get("count").toInt(), 0);
        NOVA_CHECK_TRUE(c.get("nope").isNull());          // unknown -> null

        NOVA_CHECK_TRUE(c.set("count", Json(5)));
        NOVA_CHECK_EQ(c.get("count").toInt(), 5);

        // updating -> updated, isi order me
        NOVA_CHECK_EQ(c.log.size(), 2u);
        NOVA_CHECK_STR_EQ(c.log[0], "updating:count");
        NOVA_CHECK_STR_EQ(c.log[1], "updated:count");

        // unknown property set -> false, kuch nahi hota
        c.log.clear();
        NOVA_CHECK_FALSE(c.set("ghost", Json(1)));
        NOVA_CHECK_EQ(c.log.size(), 0u);

        // propertyNames declaration order me
        const std::vector<std::string> names = c.propertyNames();
        NOVA_CHECK_EQ(names.size(), 4u);
        NOVA_CHECK_STR_EQ(names[0], "count");
        NOVA_CHECK_STR_EQ(names[1], "name");
        NOVA_CHECK_STR_EQ(names[2], "label");

        // data() = saari props ka object
        const Json data = c.data();
        NOVA_CHECK_EQ(data["count"].toInt(), 5);
        NOVA_CHECK_TRUE(data["tags"].isArray());

        // updating() veto (false) -> value nahi badalti
        c.vetoCount = true;
        NOVA_CHECK_FALSE(c.set("count", Json(99)));
        NOVA_CHECK_EQ(c.get("count").toInt(), 5);
        c.vetoCount = false;
    }

    // updating() exception bhi veto hai, aur component error record hota hai
    {
        class Throwing : public Live::Component {
        public:
            Throwing()
            {
                setName("throwing");
                addProperty("x", Json(1));
            }
            bool updating(const std::string&, const Json&) override
            {
                throw std::runtime_error("nahi badlega");
            }
            std::string render() override { return ""; }
        };
        Throwing t;
        NOVA_CHECK_FALSE(t.set("x", Json(2)));
        NOVA_CHECK_EQ(t.get("x").toInt(), 1);
        NOVA_CHECK_TRUE(t.hasErrors());
        NOVA_CHECK_EQ(t.errors().at("component").size(), 1u);
    }

    // ============================================================
    //  2. Locked property — client badal nahi sakta
    // ============================================================
    {
        Counter c;
        NOVA_CHECK_TRUE(c.isLocked("label"));
        NOVA_CHECK_FALSE(c.isLocked("count"));
        NOVA_CHECK_EQ(c.lockedProperties().size(), 1u);

        NOVA_CHECK_FALSE(c.setFromClient("label", Json("hacked")));
        NOVA_CHECK_STR_EQ(c.get("label").asString(), "locked-value");
        NOVA_CHECK_TRUE(c.hasErrors());
        NOVA_CHECK_TRUE(c.errors().count("label") == 1);
        NOVA_CHECK_TRUE(c.errors().at("label")[0].find("locked") != std::string::npos);

        // server khud badal sakta hai (lock sirf client ke liye hai)
        NOVA_CHECK_TRUE(c.set("label", Json("server-ne-badla")));
        NOVA_CHECK_STR_EQ(c.get("label").asString(), "server-ne-badla");

        // unlock ke baad client bhi badal sakta hai
        c.resetValidation();
        c.lockProperty("label", false);
        NOVA_CHECK_TRUE(c.setFromClient("label", Json("ab-chalega")));
        NOVA_CHECK_STR_EQ(c.get("label").asString(), "ab-chalega");
    }

    // ============================================================
    //  3. Validation — pass / fail, invalid change apply nahi hota
    // ============================================================
    {
        Counter c;
        // "ab" min:3 fail karta hai -> value apply nahi hoti
        NOVA_CHECK_FALSE(c.setFromClient("name", Json("ab")));
        NOVA_CHECK_STR_EQ(c.get("name").asString(), "");
        NOVA_CHECK_TRUE(c.hasErrors());
        NOVA_CHECK_EQ(c.errors().at("name").size(), 1u);
        NOVA_CHECK_TRUE(c.errors().at("name")[0].find("at least 3") != std::string::npos);

        // theek value -> apply
        c.resetValidation();
        NOVA_CHECK_TRUE(c.setFromClient("name", Json("abc")));
        NOVA_CHECK_STR_EQ(c.get("name").asString(), "abc");
        NOVA_CHECK_FALSE(c.hasErrors());

        // required: khaali string fail
        c.resetValidation();
        NOVA_CHECK_FALSE(c.setFromClient("name", Json("")));
        NOVA_CHECK_EQ(c.errors().at("name").size(), 1u);
        NOVA_CHECK_TRUE(c.errors().at("name")[0].find("required") != std::string::npos);

        // integer|min:0 — string "abc" fail, -1 fail, 3 pass
        c.resetValidation();
        NOVA_CHECK_FALSE(c.setFromClient("count", Json("abc")));
        NOVA_CHECK_FALSE(c.setFromClient("count", Json(-1)));
        NOVA_CHECK_EQ(c.get("count").toInt(), 0);
        c.resetValidation();
        NOVA_CHECK_TRUE(c.setFromClient("count", Json(3)));
        NOVA_CHECK_EQ(c.get("count").toInt(), 3);

        // unknown property -> error
        c.resetValidation();
        NOVA_CHECK_FALSE(c.setFromClient("ghost", Json(1)));
        NOVA_CHECK_TRUE(c.errors().count("ghost") == 1);

        // validate() / validateOnly() / errors()
        Counter d;
        d.set("name", Json("x"));       // rule bypass (server-side set)
        d.set("count", Json(2));
        NOVA_CHECK_FALSE(d.validate());
        NOVA_CHECK_TRUE(d.hasErrors());
        NOVA_CHECK_TRUE(d.errors().count("name") == 1);
        NOVA_CHECK_TRUE(d.errors().count("count") == 0);

        d.set("name", Json("valid-name"));
        d.resetValidation();
        NOVA_CHECK_TRUE(d.validate());

        // validateOnly — sirf ek property
        d.set("name", Json("y"));
        d.resetValidation();
        NOVA_CHECK_TRUE(d.validateOnly(std::vector<std::string>{"count"}));
        NOVA_CHECK_FALSE(d.hasErrors());

        // custom messages
        d.setMessages(std::map<std::string, std::string>{{"name.min", "Naam :attribute chhota hai"}});
        std::vector<std::string> msgs;
        NOVA_CHECK_FALSE(d.validateValue("name", Json("ab"), msgs));
        NOVA_CHECK_EQ(msgs.size(), 1u);
        NOVA_CHECK_STR_EQ(msgs[0], "Naam name chhota hai");
    }

    // ---- rule parser ke saare rules ----
    {
        RuleBox box;

        std::vector<std::string> m;
        NOVA_CHECK_TRUE(box.validateValue("email", Json("a@b.com"), m));

        box.addRule("email", "required|email");
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("email", Json("not-an-email"), m));
        NOVA_CHECK_EQ(m.size(), 1u);
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("email", Json("a@b.com"), m));

        box.addRule("site", "url");
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("site", Json("https://nova.example.com/x"), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("site", Json("nova.example.com"), m));

        box.addRule("age", "integer|between:18,99");
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("age", Json(30), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("age", Json(12), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("age", Json(120), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("age", Json("30"), m));   // "30" integer rule pass? -> yes, between bhi

        box.addRule("code", "in:red,green,blue");
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("code", Json("green"), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("code", Json("pink"), m));

        box.addRule("flag", "boolean");
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("flag", Json(true), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("flag", Json("maybe"), m));

        box.addRule("list", "array|min:2");
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("list", Json::array({Json(1)}), m));
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("list", Json::array({Json(1), Json(2)}), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("list", Json("array-nahi"), m));

        box.addRule("title", "string|max:5|regex:^[a-z]+$");
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("title", Json("abcde"), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("title", Json("abcdef"), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("title", Json("ABC"), m));

        box.addRule("when", "date");
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("when", Json("2026-01-31"), m));
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("when", Json("2026-01-31T10:20:30"), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("when", Json("31-01-2026"), m));

        box.addRule("password", "required|confirmed");
        box.set("password_confirmation", Json("secret123"));
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("password", Json("secret123"), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("password", Json("secret124"), m));

        box.addRule("confirm", "same:password");
        box.set("password", Json("secret123"));
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("confirm", Json("secret123"), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("confirm", Json("kuch-aur"), m));

        // numeric + size
        box.addRule("other", "numeric|size:3");
        m.clear();
        NOVA_CHECK_TRUE(box.validateValue("other", Json(3), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("other", Json(4), m));
        m.clear();
        NOVA_CHECK_FALSE(box.validateValue("other", Json("abc"), m));
    }

    // ============================================================
    //  4. Computed properties — lazy cache + invalidation
    // ============================================================
    {
        Counter c;
        NOVA_CHECK_TRUE(c.hasComputed("doubled"));
        NOVA_CHECK_FALSE(c.isComputedCached("doubled"));
        NOVA_CHECK_EQ(c.computedCalls, 0);

        NOVA_CHECK_EQ(c.computedValue("doubled").toInt(), 0);
        NOVA_CHECK_EQ(c.computedCalls, 1);
        NOVA_CHECK_TRUE(c.isComputedCached("doubled"));

        // cache se — fn dobara nahi chala
        NOVA_CHECK_EQ(c.computedValue("doubled").toInt(), 0);
        NOVA_CHECK_EQ(c.computedCalls, 1);

        // get() computed ko bhi padh leta hai
        NOVA_CHECK_EQ(c.get("doubled").toInt(), 0);
        NOVA_CHECK_EQ(c.computedCalls, 1);

        // property set -> poora cache saaf
        NOVA_CHECK_TRUE(c.set("count", Json(4)));
        NOVA_CHECK_FALSE(c.isComputedCached("doubled"));
        NOVA_CHECK_EQ(c.computedValue("doubled").toInt(), 8);
        NOVA_CHECK_EQ(c.computedCalls, 2);

        // unsetComputed(name) / unsetComputed()
        c.unsetComputed("doubled");
        NOVA_CHECK_FALSE(c.isComputedCached("doubled"));
        NOVA_CHECK_EQ(c.computedValue("doubled").toInt(), 8);
        NOVA_CHECK_EQ(c.computedCalls, 3);
        c.unsetComputed();
        NOVA_CHECK_FALSE(c.isComputedCached("doubled"));

        // unknown computed -> LiveError
        NOVA_CHECK_THROWS(c.computedValue("ghost"));
    }

    // ============================================================
    //  5. Actions — args, unknown action, exception
    // ============================================================
    {
        Counter c;
        NOVA_CHECK_TRUE(c.hasAction("increment"));
        NOVA_CHECK_FALSE(c.hasAction("nope"));

        std::vector<Json> args;
        args.push_back(Json(5));
        const Live::ActionResult r1 = c.callAction("increment", args);
        NOVA_CHECK_TRUE(r1.ok);
        NOVA_CHECK_EQ(r1.value.toInt(), 5);
        NOVA_CHECK_EQ(c.get("count").toInt(), 5);

        // default arg = 1
        const Live::ActionResult r2 = c.callAction("increment");
        NOVA_CHECK_TRUE(r2.ok);
        NOVA_CHECK_EQ(r2.value.toInt(), 6);

        // args wapas
        std::vector<Json> echoArgs;
        echoArgs.push_back(Json("hello"));
        const Live::ActionResult r3 = c.callAction("echo", echoArgs);
        NOVA_CHECK_TRUE(r3.ok);
        NOVA_CHECK_STR_EQ(r3.value.asString(), "hello");

        // unknown action -> ok=false, error, crash nahi
        c.resetValidation();
        const Live::ActionResult r4 = c.callAction("kuch-nahi");
        NOVA_CHECK_FALSE(r4.ok);
        NOVA_CHECK_TRUE(r4.error.find("Unknown action") != std::string::npos);
        NOVA_CHECK_TRUE(r4.value.isNull());
        NOVA_CHECK_TRUE(c.hasErrors());
        NOVA_CHECK_EQ(c.errors().at("component").size(), 1u);

        // action ka exception -> pakda jaata hai, component error banti hai
        c.resetValidation();
        const Live::ActionResult r5 = c.callAction("boom");
        NOVA_CHECK_FALSE(r5.ok);
        NOVA_CHECK_STR_EQ(r5.error, "action phat gaya");
        NOVA_CHECK_TRUE(c.hasErrors());
        NOVA_CHECK_TRUE(c.errors().at("component")[0].find("boom") != std::string::npos);
    }

    // ============================================================
    //  6. Events — dispatch, listeners, dispatchLocal
    // ============================================================
    {
        Counter c;
        NOVA_CHECK_EQ(c.dispatchedEvents().size(), 0u);

        c.dispatch("counter-changed", Json::object({{"count", Json(7)}}));
        c.dispatch("plain");                            // payload null -> {}
        c.dispatch("raw", Json(42));                    // non-object -> {"value":42}

        const std::vector<Json> events = c.dispatchedEvents();
        NOVA_CHECK_EQ(events.size(), 3u);
        NOVA_CHECK_STR_EQ(events[0]["name"].asString(), "counter-changed");
        NOVA_CHECK_EQ(events[0]["params"]["count"].toInt(), 7);
        NOVA_CHECK_STR_EQ(events[1]["name"].asString(), "plain");
        NOVA_CHECK_TRUE(events[1]["params"].isObject());
        NOVA_CHECK_EQ(events[1]["params"].size(), 0u);
        NOVA_CHECK_EQ(events[2]["params"]["value"].toInt(), 42);

        c.clearDispatchedEvents();
        NOVA_CHECK_EQ(c.dispatchedEvents().size(), 0u);

        // listen("refresh", "increment") — payload hi action ka arg banta hai
        NOVA_CHECK_EQ(c.listeners().count("refresh"), 1u);
        const std::size_t ran = c.fireListeners("refresh", Json(3));
        NOVA_CHECK_EQ(ran, 1u);
        NOVA_CHECK_EQ(c.get("count").toInt(), 3);
        NOVA_CHECK_EQ(c.dispatchedEvents().size(), 0u);   // fireListeners record nahi karta

        // dispatchLocal — record + turant listeners
        c.dispatchLocal("refresh", Json(4));
        NOVA_CHECK_EQ(c.get("count").toInt(), 7);
        NOVA_CHECK_EQ(c.dispatchedEvents().size(), 1u);
        NOVA_CHECK_STR_EQ(c.dispatchedEvents()[0]["name"].asString(), "refresh");

        // koi listener nahi -> 0
        NOVA_CHECK_EQ(c.fireListeners("koi-nahi", Json(1)), 0u);
    }

    // ============================================================
    //  7. Snapshot round-trip + identity
    // ============================================================
    {
        Counter c;
        c.setId("abc123");
        c.setPath("/dashboard");
        c.setMethod("POST");
        c.set("count", Json(9));
        c.set("name", Json("Ramesh"));

        const Json snap = c.snapshotJson();
        NOVA_CHECK_TRUE(snap.isObject());
        NOVA_CHECK_EQ(propOf(snap, "count").toInt(), 9);
        NOVA_CHECK_STR_EQ(propOf(snap, "name").asString(), "Ramesh");

        const Json memo = snap["memo"];
        NOVA_CHECK_STR_EQ(memo["id"].asString(), "abc123");
        NOVA_CHECK_STR_EQ(memo["name"].asString(), "counter");
        NOVA_CHECK_STR_EQ(memo["path"].asString(), "/dashboard");
        NOVA_CHECK_STR_EQ(memo["method"].asString(), "POST");
        NOVA_CHECK_EQ(memo["checksum"].asString().size(), 64u);   // hex sha256
        NOVA_CHECK_FALSE(memo.contains("children"));              // children nahi hain

        // naye component me restore
        Counter d;
        d.setId("purani-id");
        NOVA_CHECK_TRUE(d.fromSnapshot(snap));
        NOVA_CHECK_STR_EQ(d.id(), "abc123");
        NOVA_CHECK_STR_EQ(d.name(), "counter");
        NOVA_CHECK_STR_EQ(d.path(), "/dashboard");
        NOVA_CHECK_STR_EQ(d.method(), "POST");
        NOVA_CHECK_EQ(d.get("count").toInt(), 9);
        NOVA_CHECK_STR_EQ(d.get("name").asString(), "Ramesh");
        NOVA_CHECK_TRUE(d.hasProperty("label"));
        // hydrate() snapshot load ke baad chala
        bool hydrated = false;
        for (std::size_t i = 0; i < d.log.size(); ++i) {
            if (d.log[i] == "hydrate") hydrated = true;
        }
        NOVA_CHECK_TRUE(hydrated);

        // wapas snapshot -> same JSON (idempotent)
        const Json snap2 = d.snapshotJson();
        NOVA_CHECK_STR_EQ(snap2.dump(), snap.dump());

        // id generate ho jaati hai agar khaali ho
        Counter e;
        NOVA_CHECK_STR_EQ(e.id(), "");
        NOVA_CHECK_EQ(Live::generateComponentId().size(), 32u);
        NOVA_CHECK_TRUE(Live::generateComponentId() != Live::generateComponentId());
    }

    // ============================================================
    //  8. Checksum — verify + tamper reject
    // ============================================================
    {
        Counter c;
        c.setId("id-1");
        c.set("count", Json(1));
        const Json snap = c.snapshotJson();

        // data tamper -> reject
        Json tampered = snap;
        tampered["data"]["count"] = Json(1000);
        NOVA_CHECK_THROWS(Counter{}.fromSnapshot(tampered));

        // checksum tamper -> reject
        Json badSum = snap;
        badSum["memo"]["checksum"] = Json(std::string(64, '0'));
        NOVA_CHECK_THROWS(Counter{}.fromSnapshot(badSum));

        // checksum hataya -> reject
        Json noSum = snap;
        noSum["memo"].erase("checksum");
        NOVA_CHECK_THROWS(Counter{}.fromSnapshot(noSum));

        // memo tamper (id badal do) -> reject
        Json badMemo = snap;
        badMemo["memo"]["id"] = Json("id-2");
        NOVA_CHECK_THROWS(Counter{}.fromSnapshot(badMemo));

        // galat shape -> reject
        NOVA_CHECK_THROWS(Counter{}.fromSnapshot(Json::object()));
        NOVA_CHECK_THROWS(Counter{}.fromSnapshot(Json("snapshot-nahi")));

        // reject hone par component ki state waisi hi rehti hai
        Counter fresh;
        fresh.setId("mera-id");
        fresh.set("count", Json(3));
        bool threw = false;
        try {
            fresh.fromSnapshot(tampered);
        } catch (const Live::LiveError&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_STR_EQ(fresh.id(), "mera-id");
        NOVA_CHECK_EQ(fresh.get("count").toInt(), 3);

        // secret badla -> purana snapshot invalid
        Live::Component::setChecksumSecret("doosra-secret");
        NOVA_CHECK_THROWS(Counter{}.fromSnapshot(snap));
        Live::Component::setChecksumSecret("test-secret-key-123");
        NOVA_CHECK_TRUE(Counter{}.fromSnapshot(snap));

        // checksumOf() khud se bhi verify kar sakte ho
        Json memoNoSum = snap["memo"];
        memoNoSum.erase("checksum");
        NOVA_CHECK_STR_EQ(Live::Component::checksumOf(snap["data"], memoNoSum),
                          snap["memo"]["checksum"].asString());
    }

    // ============================================================
    //  9. Registry
    // ============================================================
    {
        Live::LiveRegistry registry;
        NOVA_CHECK_FALSE(registry.has("counter"));
        NOVA_CHECK_EQ(registry.size(), 0u);

        registry.add("counter", [] { return std::make_shared<Counter>(); });
        registry.add("rulebox", [] { return std::make_shared<RuleBox>(); });
        NOVA_CHECK_TRUE(registry.has("counter"));
        NOVA_CHECK_EQ(registry.size(), 2u);

        const std::vector<std::string> names = registry.names();
        NOVA_CHECK_EQ(names.size(), 2u);
        NOVA_CHECK_STR_EQ(names[0], "counter");
        NOVA_CHECK_STR_EQ(names[1], "rulebox");

        std::shared_ptr<Live::Component> made = registry.create("counter");
        NOVA_CHECK_TRUE(made != nullptr);
        NOVA_CHECK_STR_EQ(made->name(), "counter");

        NOVA_CHECK_TRUE(registry.create("ghost") == nullptr);      // nullptr, throw nahi
        NOVA_CHECK_THROWS(registry.createOrThrow("ghost"));

        NOVA_CHECK_TRUE(registry.remove("rulebox"));
        NOVA_CHECK_FALSE(registry.has("rulebox"));
        NOVA_CHECK_EQ(registry.size(), 1u);

        // global registry (handleUpdate isi ko use karta hai)
        Live::LiveRegistry::instance().clear();
        Live::LiveRegistry::instance().add("counter", [] { return std::make_shared<Counter>(); });
        NOVA_CHECK_TRUE(Live::LiveRegistry::instance().has("counter"));
    }

    // ============================================================
    //  10. renderComponentHtml — wire shape
    // ============================================================
    {
        Counter c;
        NOVA_CHECK_STR_EQ(c.id(), "");
        const std::string html = Live::renderComponentHtml(c);

        NOVA_CHECK_TRUE(html.rfind("<div wire:id=\"", 0) == 0);
        NOVA_CHECK_TRUE(html.find("wire:snapshot=\"") != std::string::npos);
        NOVA_CHECK_TRUE(html.find("wire:name=\"counter\"") != std::string::npos);
        NOVA_CHECK_TRUE(html.size() > 12 && html.substr(html.size() - 6) == "</div>");
        NOVA_CHECK_TRUE(html.find("<span>count=0</span>") != std::string::npos);

        // render par id bani
        NOVA_CHECK_EQ(c.id().size(), 32u);
        NOVA_CHECK_TRUE(html.find("wire:id=\"" + c.id() + "\"") != std::string::npos);

        // HTML ke andar ka snapshot attribute base64 decode ho kar wahi snapshot deta hai
        const std::size_t at = html.find("wire:snapshot=\"");
        const std::size_t start = at + std::string("wire:snapshot=\"").size();
        const std::size_t end = html.find('"', start);
        const std::string b64 = html.substr(start, end - start);
        const Json decoded = Live::decodeSnapshot(b64);
        NOVA_CHECK_STR_EQ(decoded["memo"]["id"].asString(), c.id());
        NOVA_CHECK_STR_EQ(decoded["memo"]["name"].asString(), "counter");
        NOVA_CHECK_EQ(decoded["data"]["count"].toInt(), 0);
        NOVA_CHECK_TRUE(Live::encodeSnapshot(decoded) == b64);

        // rendering() / rendered() hooks render ke aas-paas
        c.log.clear();
        Live::renderComponentHtml(c);
        NOVA_CHECK_TRUE(c.log.size() >= 2u);
        NOVA_CHECK_STR_EQ(c.log[0], "rendering");
        NOVA_CHECK_STR_EQ(c.log[1], "rendered");

        // outSnapshot me wahi snapshot jo HTML me gaya
        Json outSnap;
        const std::string html2 = Live::renderComponentHtml(c, &outSnap);
        NOVA_CHECK_STR_EQ(Live::encodeSnapshot(outSnap), b64);
        NOVA_CHECK_TRUE(html2 == html);

        // base64 galat -> LiveError
        NOVA_CHECK_THROWS(Live::decodeSnapshot("!!!not-base64!!!"));
        NOVA_CHECK_THROWS(Live::decodeSnapshot(nova::Base64::encode("not json at all")));
    }

    // ============================================================
    //  11. handleUpdate — end-to-end
    // ============================================================
    {
        Live::LiveRegistry::instance().clear();
        Live::LiveRegistry::instance().add("counter", [] { return std::make_shared<Counter>(); });

        Counter c;
        c.setId("cid-1");
        c.setPath("/page");
        c.set("name", Json("Ramesh"));
        const Json snapshot = c.snapshotJson();

        Json updates = Json::object();
        updates["count"] = Json(10);

        Json calls = Json::array();
        Json call1 = Json::object();
        call1["method"] = Json("increment");
        call1["params"] = Json::array({Json(5)});
        calls.pushBack(call1);
        Json call2 = Json::object();
        call2["method"] = Json("echo");
        call2["params"] = Json::array({Json("namaste")});
        calls.pushBack(call2);

        Json newSnapshot;
        const Json result = Live::handleUpdate(snapshot, updates, calls, newSnapshot);

        NOVA_CHECK_TRUE(result["ok"].toBool());
        const Json effects = result["effects"];
        NOVA_CHECK_TRUE(effects["html"].isString());
        NOVA_CHECK_TRUE(effects["redirect"].isNull());
        NOVA_CHECK_TRUE(effects["errors"].isObject());

        // naya snapshot: count 10 (update) + 5 (action) = 15
        NOVA_CHECK_EQ(newSnapshot["data"]["count"].toInt(), 15);
        NOVA_CHECK_STR_EQ(newSnapshot["memo"]["id"].asString(), "cid-1");
        NOVA_CHECK_STR_EQ(newSnapshot["memo"]["name"].asString(), "counter");
        NOVA_CHECK_STR_EQ(newSnapshot["memo"]["path"].asString(), "/page");
        NOVA_CHECK_STR_EQ(newSnapshot["data"]["name"].asString(), "Ramesh");

        // effects.html me naya count aur naya snapshot (base64) hai
        const std::string html = effects["html"].asString();
        NOVA_CHECK_TRUE(html.find("<span>count=15</span>") != std::string::npos);
        NOVA_CHECK_TRUE(html.find("wire:id=\"cid-1\"") != std::string::npos);
        NOVA_CHECK_TRUE(html.find("wire:snapshot=\"" + Live::encodeSnapshot(newSnapshot) + "\"") !=
                        std::string::npos);

        // returns = dono actions ka return value, order me
        NOVA_CHECK_EQ(effects["returns"].size(), 2u);
        NOVA_CHECK_EQ(effects["returns"][0].toInt(), 15);
        NOVA_CHECK_STR_EQ(effects["returns"][1].asString(), "namaste");

        // koi error nahi
        NOVA_CHECK_EQ(effects["errors"].size(), 0u);

        // dispatches khaali (is action me dispatch nahi tha)
        NOVA_CHECK_EQ(effects["dispatches"].size(), 0u);

        // ---- validation fail: invalid change apply nahi hota, error bag aata hai ----
        Json badUpdates = Json::object();
        badUpdates["name"] = Json("ab");        // min:3 fail
        badUpdates["label"] = Json("hacked");   // locked
        Json noCalls = Json::array();
        Json snap2;
        const Json res2 = Live::handleUpdate(snapshot, badUpdates, noCalls, snap2);
        NOVA_CHECK_TRUE(res2["ok"].toBool());
        NOVA_CHECK_STR_EQ(snap2["data"]["name"].asString(), "Ramesh");
        NOVA_CHECK_STR_EQ(snap2["data"]["label"].asString(), "locked-value");
        NOVA_CHECK_EQ(res2["effects"]["errors"].size(), 2u);
        NOVA_CHECK_EQ(res2["effects"]["errors"]["name"].size(), 1u);
        NOVA_CHECK_EQ(res2["effects"]["errors"]["label"].size(), 1u);

        // ---- unknown action + exception wala action: crash nahi, errors me ----
        Json badCalls = Json::array();
        Json unknown = Json::object();
        unknown["method"] = Json("kuch-nahi");
        unknown["params"] = Json::array();
        badCalls.pushBack(unknown);
        Json boom = Json::object();
        boom["method"] = Json("boom");
        boom["params"] = Json::array();
        badCalls.pushBack(boom);
        Json snap3;
        const Json res3 = Live::handleUpdate(snapshot, Json::object(), badCalls, snap3);
        NOVA_CHECK_TRUE(res3["ok"].toBool());
        NOVA_CHECK_EQ(res3["effects"]["returns"].size(), 0u);
        NOVA_CHECK_TRUE(res3["effects"]["errors"].count("component") == 1);
        NOVA_CHECK_EQ(res3["effects"]["errors"]["component"].size(), 2u);

        // ---- tampered snapshot: ok=false, kuch apply nahi ----
        Json tampered = snapshot;
        tampered["data"]["count"] = Json(999);
        Json snap4;
        const Json res4 = Live::handleUpdate(tampered, Json::object(), Json::array(), snap4);
        NOVA_CHECK_FALSE(res4["ok"].toBool());
        NOVA_CHECK_TRUE(res4["error"].asString().find("checksum") != std::string::npos);
        NOVA_CHECK_EQ(snap4["data"]["count"].toInt(), 999);       // jo aaya wahi wapas
        NOVA_CHECK_TRUE(res4["effects"]["errors"].count("component") == 1);

        // ---- registry me naam nahi hai -> ok=false ----
        Counter unknownComp;
        unknownComp.setName("ghost-component");
        const Json ghostSnap = unknownComp.snapshotJson();
        Json snap5;
        const Json res5 = Live::handleUpdate(ghostSnap, Json::object(), Json::array(), snap5);
        NOVA_CHECK_FALSE(res5["ok"].toBool());
        NOVA_CHECK_TRUE(res5["error"].asString().find("registry") != std::string::npos);

        // ---- dehydrate() aur hooks update path me chalte hain ----
        Counter track;
        track.setId("track-1");
        const Json trackSnap = track.snapshotJson();
        track.log.clear();
        Json snap6;
        Live::handleUpdate(track, trackSnap, Json::object(), Json::array(), snap6);
        bool sawHydrate = false;
        bool sawDehydrate = false;
        bool sawRendering = false;
        for (std::size_t i = 0; i < track.log.size(); ++i) {
            if (track.log[i] == "hydrate") sawHydrate = true;
            if (track.log[i] == "dehydrate") sawDehydrate = true;
            if (track.log[i] == "rendering") sawRendering = true;
        }
        NOVA_CHECK_TRUE(sawHydrate);
        NOVA_CHECK_TRUE(sawDehydrate);
        NOVA_CHECK_TRUE(sawRendering);
    }

    // ---- dispatched events update path se effects me aate hain ----
    {
        class Emitter : public Live::Component {
        public:
            Emitter()
            {
                setName("emitter");
                addProperty("n", Json(0));
                addAction("go", [this](const std::vector<Json>&) {
                    set("n", Json(get("n").toInt() + 1));
                    dispatch("went", Json::object({{"n", Json(get("n").toInt())}}));
                    redirectTo("/done");
                    return Json(true);
                });
            }
            std::string render() override { return "<i>emitter</i>"; }
        };

        Live::LiveRegistry::instance().add("emitter", [] { return std::make_shared<Emitter>(); });

        Emitter e;
        e.setId("emit-1");
        const Json snap = e.snapshotJson();

        Json calls = Json::array();
        Json call = Json::object();
        call["method"] = Json("go");
        call["params"] = Json::array();
        calls.pushBack(call);

        Json newSnap;
        const Json res = Live::handleUpdate(snap, Json::object(), calls, newSnap);
        NOVA_CHECK_TRUE(res["ok"].toBool());
        NOVA_CHECK_EQ(newSnap["data"]["n"].toInt(), 1);

        const Json dispatches = res["effects"]["dispatches"];
        NOVA_CHECK_EQ(dispatches.size(), 1u);
        NOVA_CHECK_STR_EQ(dispatches[0]["name"].asString(), "went");
        NOVA_CHECK_EQ(dispatches[0]["params"]["n"].toInt(), 1);
        NOVA_CHECK_STR_EQ(res["effects"]["redirect"].asString(), "/done");
        NOVA_CHECK_TRUE(res["effects"]["returns"][0].toBool());
    }

    // ============================================================
    //  12. Children (nested components)
    // ============================================================
    {
        Counter parent;
        parent.setId("parent-1");
        NOVA_CHECK_EQ(parent.childSnapshots().size(), 0u);
        NOVA_CHECK_FALSE(parent.hasChild("child-1"));

        Counter child;
        child.setId("child-1");
        child.set("count", Json(7));
        const Json childSnap = child.snapshotJson();

        parent.addChild("child-1", childSnap);
        NOVA_CHECK_TRUE(parent.hasChild("child-1"));
        NOVA_CHECK_EQ(parent.childSnapshots().size(), 1u);
        NOVA_CHECK_EQ(parent.children().size(), 1u);
        NOVA_CHECK_EQ(propOf(parent.childSnapshots()[0], "count").toInt(), 7);

        // snapshot ke memo.children me chala jaata hai
        const Json snap = parent.snapshotJson();
        NOVA_CHECK_TRUE(snap["memo"].contains("children"));
        NOVA_CHECK_EQ(snap["memo"]["children"]["child-1"]["data"]["count"].toInt(), 7);

        // restore ke baad children wapas
        Counter restored;
        NOVA_CHECK_TRUE(restored.fromSnapshot(snap));
        NOVA_CHECK_TRUE(restored.hasChild("child-1"));
        NOVA_CHECK_EQ(restored.childSnapshots().size(), 1u);

        // child ka apna snapshot verify ho sakta hai
        Counter childAgain;
        NOVA_CHECK_TRUE(childAgain.fromSnapshot(restored.children()["child-1"]));
        NOVA_CHECK_STR_EQ(childAgain.id(), "child-1");
        NOVA_CHECK_EQ(childAgain.get("count").toInt(), 7);

        parent.clearChildren();
        NOVA_CHECK_EQ(parent.childSnapshots().size(), 0u);
        NOVA_CHECK_FALSE(parent.snapshotJson()["memo"].contains("children"));
    }

    // ============================================================
    //  13. handleComponentRequest — wire ka ek components[i] element
    // ============================================================
    {
        Live::LiveRegistry::instance().clear();
        Live::LiveRegistry::instance().add("counter", [] { return std::make_shared<Counter>(); });

        Counter c;
        c.setId("wire-1");
        c.set("name", Json("Sita"));
        const Json snap = c.snapshotJson();

        Json entry = Json::object();
        entry["snapshot"] = Json(Live::encodeSnapshot(snap));
        entry["updates"] = Json::object({{"count", Json(4)}});
        entry["calls"] = Json::array();

        const Json response = Live::handleComponentRequest(entry);
        NOVA_CHECK_TRUE(response.isObject());
        NOVA_CHECK_TRUE(response["snapshot"].isString());
        NOVA_CHECK_TRUE(response["effects"].isObject());

        // naya snapshot base64 decode ho kar count=4 deta hai
        const Json newSnap = Live::decodeSnapshot(response["snapshot"].asString());
        NOVA_CHECK_EQ(newSnap["data"]["count"].toInt(), 4);
        NOVA_CHECK_STR_EQ(newSnap["memo"]["id"].asString(), "wire-1");
        NOVA_CHECK_TRUE(response["effects"]["html"].asString().find("count=4") != std::string::npos);
        NOVA_CHECK_TRUE(response["effects"]["returns"].isArray());
        NOVA_CHECK_TRUE(response["effects"]["redirect"].isNull());
        NOVA_CHECK_TRUE(response["effects"]["errors"].isObject());

        // galat base64 -> wahi shape, effects.errors.component me wajah
        Json brokenEntry = Json::object();
        brokenEntry["snapshot"] = Json("@@@");
        const Json broken = Live::handleComponentRequest(brokenEntry);
        NOVA_CHECK_STR_EQ(broken["snapshot"].asString(), "@@@");
        NOVA_CHECK_TRUE(broken["effects"]["errors"].count("component") == 1);

        // tampered snapshot -> snapshot wapas wahi, error bag me checksum
        Json tamperedEntry = Json::object();
        Json tamperedSnap = snap;
        tamperedSnap["data"]["count"] = Json(100);
        tamperedEntry["snapshot"] = Json(Live::encodeSnapshot(tamperedSnap));
        const Json tamperedResponse = Live::handleComponentRequest(tamperedEntry);
        NOVA_CHECK_STR_EQ(tamperedResponse["snapshot"].asString(),
                          Live::encodeSnapshot(tamperedSnap));
        NOVA_CHECK_TRUE(tamperedResponse["effects"]["errors"]["component"][0]
                            .asString()
                            .find("checksum") != std::string::npos);
    }

    // ---- 5-arg handleUpdate apni registry le leta hai ----
    {
        // global registry khaali kar do — phir local registry hi bachti hai
        Live::LiveRegistry::instance().clear();

        Live::LiveRegistry local;
        local.add("counter", [] { return std::make_shared<Counter>(); });

        Counter c;
        c.setId("local-1");
        c.set("count", Json(2));

        Json newSnap;
        const Json res =
            Live::handleUpdate(c.snapshotJson(), Json::object(), Json::array(), newSnap, &local);
        NOVA_CHECK_TRUE(res["ok"].toBool());
        NOVA_CHECK_STR_EQ(newSnap["memo"]["id"].asString(), "local-1");
        NOVA_CHECK_EQ(newSnap["data"]["count"].toInt(), 2);

        // wahi snapshot global registry se -> component nahi mila
        Json newSnap2;
        const Json res2 = Live::handleUpdate(c.snapshotJson(), Json::object(), Json::array(),
                                             newSnap2);
        NOVA_CHECK_FALSE(res2["ok"].toBool());

        // handleComponentRequest bhi registry le leta hai
        Json entry = Json::object();
        entry["snapshot"] = Json(Live::encodeSnapshot(c.snapshotJson()));
        entry["updates"] = Json::object({{"count", Json(6)}});
        entry["calls"] = Json::array();
        const Json response = Live::handleComponentRequest(entry, &local);
        NOVA_CHECK_EQ(Live::decodeSnapshot(response["snapshot"].asString())["data"]["count"].toInt(), 6);
    }

    // ============================================================
    //  14. url-synced properties + misc flags
    // ============================================================
    {
        Counter c;
        NOVA_CHECK_FALSE(c.isUrlSynced("count"));
        c.urlSync("count", "c", true);
        c.urlSync("name");

        NOVA_CHECK_TRUE(c.isUrlSynced("count"));
        const std::vector<Live::UrlSync> synced = c.urlSynced();
        NOVA_CHECK_EQ(synced.size(), 2u);
        NOVA_CHECK_STR_EQ(synced[0].name, "count");
        NOVA_CHECK_STR_EQ(synced[0].alias, "c");
        NOVA_CHECK_TRUE(synced[0].replaceHistory);
        NOVA_CHECK_EQ(synced[0].defaultValue.toInt(), 0);
        NOVA_CHECK_STR_EQ(synced[1].name, "name");
        NOVA_CHECK_STR_EQ(synced[1].alias, "name");   // alias khaali -> name hi
        NOVA_CHECK_FALSE(synced[1].replaceHistory);

        // mount() default khaali hai — call karne par kuch nahi hota
        NOVA_CHECK_NO_THROW(c.mount());
    }

NOVA_TEST_END();
