// ============================================================
//  nova::Live — Counter component ka chhota example (wave 1 core)
//
//  Dikhaata hai: property, locked property, validation rule, action,
//  computed property, event dispatch, snapshot (base64) + HTML.
//
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_live_counter
// ============================================================

#include <nova/Live.hpp>

#include <iostream>
#include <memory>
#include <string>
#include <vector>

using nova::Json;

// ============================================================
//  Counter — ek Live component
// ============================================================
class Counter : public nova::Live::Component {
public:
    Counter()
    {
        setName("counter");                       // registry me yahi naam hai

        // ---- properties ----
        addProperty("count", Json(0));
        addProperty("label", Json("Nova Live"));
        lockProperty("label");                    // client ise badal nahi sakta
        addProperty("title", Json("Nova"));

        // ---- validation ----
        addRule("title", "required|string|min:3");

        // ---- computed property (lazy + cached per request) ----
        addComputed("doubled", [this] { return Json(get("count").toInt() * 2); });

        // ---- actions ----
        addAction("increment", [this](const std::vector<Json>& args) {
            const int by = args.empty() ? 1 : args[0].toInt();
            set("count", Json(get("count").toInt() + by));
            dispatch("counter-changed", Json::object({{"count", get("count")}}));
            return Json(get("count"));
        });
        addAction("reset", [this](const std::vector<Json>&) {
            set("count", Json(0));
            return Json(true);
        });
    }

    void mount() override
    {
        std::cout << "  [hook] mount()\n";
    }

    void hydrate() override
    {
        std::cout << "  [hook] hydrate()\n";
    }

    void updated(const std::string& name) override
    {
        std::cout << "  [hook] updated(" << name << ")\n";
    }

    std::string render() override
    {
        return "<button wire:click=\"increment\">+1</button>"
               "<span class=\"count\">" + get("count").dump() + "</span>"
               "<span class=\"doubled\">" + computedValue("doubled").dump() + "</span>"
               "<span class=\"label\">" + get("label").asString() + "</span>";
    }
};

int main()
{
    using namespace nova::Live;

    // checksum ka secret (production me .env se aana chahiye)
    Component::setChecksumSecret("example-secret");

    // ---- registry: naam -> factory ----
    LiveRegistry registry;
    registry.add("counter", [] { return std::make_shared<Counter>(); });

    std::cout << "=== 1. pehla render ===\n";
    std::shared_ptr<Component> counter = registry.create("counter");
    counter->mount();

    Json snapshot;
    const std::string html = renderComponentHtml(*counter, &snapshot);
    std::cout << "  HTML     : " << html << "\n";
    std::cout << "  snapshot : " << snapshot.dump() << "\n";
    std::cout << "  base64   : " << encodeSnapshot(snapshot) << "\n";

    // ---- client ne increment(2) bheja + label badalne ki koshish ki ----
    std::cout << "\n=== 2. update request: count=5 + increment(2) + locked label ===\n";
    Json updates = Json::object();
    updates["count"] = Json(5);
    updates["label"] = Json("hacked");          // locked -> reject hoga

    Json calls = Json::array();
    Json call = Json::object();
    call["method"] = Json("increment");
    call["params"] = Json::array({Json(2)});
    calls.pushBack(call);

    Json newSnapshot;
    // 5-arg form: apni registry do (na do to LiveRegistry::instance() use hoti hai)
    const Json result = handleUpdate(snapshot, updates, calls, newSnapshot, &registry);
    std::cout << "  ok       : " << (result["ok"].toBool() ? "true" : "false") << "\n";
    std::cout << "  errors   : " << result["effects"]["errors"].dump() << "\n";
    std::cout << "  returns  : " << result["effects"]["returns"].dump() << "\n";
    std::cout << "  dispatch : " << result["effects"]["dispatches"].dump() << "\n";
    std::cout << "  html     : " << result["effects"]["html"].asString() << "\n";
    std::cout << "  new data : " << newSnapshot["data"].dump() << "\n";

    // ---- validation fail: title "ab" min:3 todta hai -> change apply nahi ----
    std::cout << "\n=== 3. validation fail (title = \"ab\") ===\n";
    Json badUpdates = Json::object();
    badUpdates["title"] = Json("ab");
    Json snapshot2;
    const Json bad =
        handleUpdate(newSnapshot, badUpdates, Json::array(), snapshot2, &registry);
    std::cout << "  errors   : " << bad["effects"]["errors"].dump() << "\n";
    std::cout << "  title    : " << snapshot2["data"]["title"].asString() << " (nahi badla)\n";

    // ---- tampered snapshot -> reject, crash nahi ----
    std::cout << "\n=== 4. tampered snapshot ===\n";
    Json tampered = newSnapshot;
    tampered["data"]["count"] = Json(9999);
    Json snapshot3;
    const Json rejected =
        handleUpdate(tampered, Json::object(), Json::array(), snapshot3, &registry);
    std::cout << "  ok       : " << (rejected["ok"].toBool() ? "true" : "false") << "\n";
    std::cout << "  error    : " << rejected["error"].asString() << "\n";

    return 0;
}
