// ============================================================
//  src/Live/Testing.cpp — LiveTest (fluent component testing)
// ============================================================

#include <nova/Live/Testing.hpp>

#include <nova/Live/Authorize.hpp>

#include <sstream>
#include <string>

namespace nova {
namespace Live {

namespace {

// LiveTest ke liye naam ki ginti ("live-test-1", "live-test-2", ...)
unsigned long long& testNameCounter()
{
    static unsigned long long counter = 0;
    return counter;
}

std::string show(const Json& value)
{
    return value.dump();
}

// effects["dispatches"] ka ek entry -> event ka naam (shape ke liye tolerant)
std::string eventNameOf(const Json& entry)
{
    if (entry.isString()) return entry.asString();
    if (!entry.isObject()) return std::string();
    if (entry.contains("event") && entry["event"].isString()) return entry["event"].asString();
    if (entry.contains("name") && entry["name"].isString()) return entry["name"].asString();
    return std::string();
}

// Wire shape (docs/live-core.md): dispatch entry = {"name":.., "params":{..}}
// jisme object payload waisa hi aur scalar payload {"value": x} me wrap hota
// hai; null payload -> {}. Extras ka purana helper "payload" key maan raha tha.
Json payloadOf(const Json& entry)
{
    if (!entry.isObject()) return Json();
    if (entry.contains("payload")) return entry["payload"];
    if (!entry.contains("params")) return Json();
    const Json params = entry["params"];
    if (!params.isObject()) return params;
    if (params.getObject().empty()) return Json();
    if (params.getObject().size() == 1 && params.contains("value")) return params["value"];
    return params;
}

} // namespace

// ============================================================
//  banawat
// ============================================================

LiveTest::LiveTest(Factory factory) : factory_(std::move(factory))
{
    if (!factory_) throw TestFailure("LiveTest: factory khaali hai");
    std::unique_ptr<Component> component = factory_();
    if (!component) throw TestFailure("LiveTest: factory ne component nahi lautaya");

    // handleUpdate snapshot.memo.name se hi component dhoondhta hai, isliye
    // naam zaroori hai. Asli core me Component ka naam explicit hota hai
    // (setName) — factory ne nahi diya to yahan ek naam bana dete hain aur
    // factory se bane har component par wahi naam lagate hain.
    std::string name = component->name();
    if (name.empty()) {
        name = "live-test-" + std::to_string(++testNameCounter());
        component->setName(name);
    }

    // registry se bana naya component bhi wahi naam rakhta hai
    const Factory userFactory = factory_;
    LiveRegistry::instance().add(name, [userFactory, name]() -> std::shared_ptr<Component> {
        std::shared_ptr<Component> made = userFactory();
        if (made && made->name().empty()) made->setName(name);
        return made;
    });

    component->mount();
    snapshot_ = component->snapshotJson();
    initialData_ = snapshot_.contains("data") ? snapshot_["data"] : Json::object();
}

LiveTest LiveTest::test(Factory factory)
{
    return LiveTest(std::move(factory));
}

// ============================================================
//  setup (queue)
// ============================================================

LiveTest& LiveTest::set(const std::string& property, const Json& value)
{
    if (locked_.find(property) != locked_.end()) {
        // locked property client se likhi nahi ja sakti — bhejte hi nahi
        blocked_ = true;
        return *this;
    }
    pendingUpdates_[property] = value;
    dirty_ = true;
    return *this;
}

LiveTest& LiveTest::lock(const std::string& property)
{
    locked_.insert(property);
    return *this;
}

LiveTest& LiveTest::unlock(const std::string& property)
{
    locked_.erase(property);
    return *this;
}

LiveTest& LiveTest::call(const std::string& method, const Json& params)
{
    Json entry = Json::object();
    entry["method"] = method;
    Json list = Json::array();
    if (params.isArray()) {
        for (const Json& item : params.getArray()) list.pushBack(item);
    } else if (!params.isNull()) {
        list.pushBack(params);   // ek hi param diya -> array me daal do
    }
    entry["params"] = list;
    pendingCalls_.push_back(entry);
    dirty_ = true;
    return *this;
}

// ============================================================
//  flush — ek wire request
// ============================================================

void LiveTest::flush()
{
    if (ran_ && !dirty_ && pendingUpdates_.empty() && pendingCalls_.empty()) return;

    Json updates = Json::object();
    for (const auto& kv : pendingUpdates_) updates[kv.first] = kv.second;

    Json calls = Json::array();
    for (const Json& entry : pendingCalls_) calls.pushBack(entry);

    Json outSnapshot;
    const Json result = handleUpdate(snapshot_, updates, calls, outSnapshot);
    snapshot_ = outSnapshot;

    // Asli core ka handleUpdate() wire envelope lautata hai
    // ({"ok":..,"error":..,"effects":{..}}), stub seedha effects deta tha.
    // LiveTest ka poora andar effects par chalta hai — isliye envelope kholo.
    if (result.isObject() && result.contains("effects") && result["effects"].isObject()) {
        lastEffects_ = result["effects"];
    } else {
        lastEffects_ = result;
    }

    pendingUpdates_.clear();
    pendingCalls_.clear();
    ran_ = true;
    dirty_ = false;
}

void LiveTest::fail(const std::string& message) const
{
    throw TestFailure("LiveTest: " + message);
}

// ============================================================
//  assertions
// ============================================================

LiveTest& LiveTest::assertSet(const std::string& property, const Json& expected)
{
    flush();
    const Json bag = data();
    if (!bag.isObject() || !bag.contains(property)) {
        fail("assertSet(\"" + property + "\") — snapshot.data me ye property nahi hai. Data: " +
             show(bag));
    }
    if (!(bag[property] == expected)) {
        fail("assertSet(\"" + property + "\") fail — mila " + show(bag[property]) + ", chahiye " +
             show(expected));
    }
    return *this;
}

Json LiveTest::htmlValue()
{
    flush();
    if (!lastEffects_.isObject() || !lastEffects_.contains("html")) return std::string();
    const Json value = lastEffects_["html"];
    return value.isString() ? value : Json(value.dump());
}

std::string LiveTest::html()
{
    return htmlValue().asString();
}

LiveTest& LiveTest::assertSee(const std::string& text)
{
    const std::string page = html();
    if (page.find(text) == std::string::npos) {
        fail("assertSee(\"" + text + "\") fail — html me ye text nahi mila. Html: " + page);
    }
    return *this;
}

LiveTest& LiveTest::assertDontSee(const std::string& text)
{
    const std::string page = html();
    if (page.find(text) != std::string::npos) {
        fail("assertDontSee(\"" + text + "\") fail — ye text html me hai. Html: " + page);
    }
    return *this;
}

std::vector<Json> LiveTest::dispatches() const
{
    std::vector<Json> out;
    if (!lastEffects_.isObject() || !lastEffects_.contains("dispatches")) return out;
    const Json list = lastEffects_["dispatches"];
    if (!list.isArray()) return out;
    return list.getArray();
}

LiveTest& LiveTest::assertDispatched(const std::string& event, const Json& payload)
{
    flush();
    for (const Json& entry : dispatches()) {
        if (eventNameOf(entry) != event) continue;
        if (!payload.isNull() && !(payloadOf(entry) == payload)) continue;
        return *this;
    }
    std::string seen;
    for (const Json& entry : dispatches()) {
        if (!seen.empty()) seen += ", ";
        seen += eventNameOf(entry);
    }
    fail("assertDispatched(\"" + event + "\") fail — ye event dispatch nahi hua. Hue events: [" +
         seen + "]");
}

LiveTest& LiveTest::assertNotDispatched(const std::string& event)
{
    flush();
    for (const Json& entry : dispatches()) {
        if (eventNameOf(entry) == event) {
            fail("assertNotDispatched(\"" + event + "\") fail — ye event dispatch ho gaya");
        }
    }
    return *this;
}

Json LiveTest::errorBag() const
{
    if (!lastEffects_.isObject() || !lastEffects_.contains("errors")) return Json::object();
    return lastEffects_["errors"];
}

LiveTest& LiveTest::assertHasErrors(const std::string& field)
{
    flush();
    const Json bag = errorBag();
    if (!bag.isObject()) fail("assertHasErrors: effects.errors ek object nahi hai: " + show(bag));

    if (field.empty()) {
        for (const auto& kv : bag.getObject()) {
            if (kv.second.isArray() && !kv.second.getArray().empty()) return *this;
        }
        fail("assertHasErrors() fail — koi error nahi hai");
    }

    if (!bag.contains(field)) {
        fail("assertHasErrors(\"" + field + "\") fail — is field par koi error nahi. Errors: " +
             show(bag));
    }
    const Json list = bag[field];
    if (list.isArray() && list.getArray().empty()) {
        fail("assertHasErrors(\"" + field + "\") fail — error list khaali hai");
    }
    return *this;
}

LiveTest& LiveTest::assertNoErrors()
{
    flush();
    const Json bag = errorBag();
    if (bag.isObject()) {
        for (const auto& kv : bag.getObject()) {
            if (kv.second.isArray() && !kv.second.getArray().empty()) {
                fail("assertNoErrors() fail — \"" + kv.first + "\" par error hai: " + show(kv.second));
            }
        }
        return *this;
    }
    if (bag.isArray() && !bag.getArray().empty()) {
        fail("assertNoErrors() fail — errors: " + show(bag));
    }
    return *this;
}

LiveTest& LiveTest::assertReturned(std::size_t index, const Json& expected)
{
    flush();
    if (!lastEffects_.isObject() || !lastEffects_.contains("returns")) {
        fail("assertReturned(" + std::to_string(index) + ") fail — koi return value nahi");
    }
    const Json returns = lastEffects_["returns"];
    if (!returns.isArray() || returns.getArray().size() <= index) {
        fail("assertReturned(" + std::to_string(index) + ") fail — sirf " +
             std::to_string(returns.isArray() ? returns.getArray().size() : 0) +
             " return value hain. Returns: " + show(returns));
    }
    const Json got = returns[index];
    if (!(got == expected)) {
        fail("assertReturned(" + std::to_string(index) + ") fail — mila " + show(got) +
             ", chahiye " + show(expected));
    }
    return *this;
}

LiveTest& LiveTest::assertRedirect(const std::string& url)
{
    flush();
    std::string got;
    if (lastEffects_.isObject() && lastEffects_.contains("redirect")) {
        const Json value = lastEffects_["redirect"];
        if (value.isString()) got = value.asString();
        else if (value.isObject() && value.contains("url") && value["url"].isString()) {
            got = value["url"].asString();
        }
    }
    if (got != url) {
        fail("assertRedirect(\"" + url + "\") fail — mila \"" + got + "\"");
    }
    return *this;
}

LiveTest& LiveTest::assertNoRedirect()
{
    flush();
    if (lastEffects_.isObject() && lastEffects_.contains("redirect")) {
        const Json value = lastEffects_["redirect"];
        if (!value.isNull() && !(value.isString() && value.asString().empty())) {
            fail("assertNoRedirect() fail — redirect mila: " + show(value));
        }
    }
    return *this;
}

LiveTest& LiveTest::assertSnapshotValid()
{
    flush();

    if (!snapshot_.isObject()) fail("assertSnapshotValid: snapshot object nahi hai");
    if (!snapshot_.contains("data") || !snapshot_["data"].isObject()) {
        fail("assertSnapshotValid: snapshot.data missing/object nahi hai");
    }
    if (!snapshot_.contains("memo") || !snapshot_["memo"].isObject()) {
        fail("assertSnapshotValid: snapshot.memo missing/object nahi hai");
    }
    const Json memo = snapshot_["memo"];
    for (const char* key : {"id", "name", "path", "method", "checksum"}) {
        if (!memo.contains(key) || !memo[key].isString() || memo[key].asString().empty()) {
            fail(std::string("assertSnapshotValid: memo.") + key + " khaali/missing hai: " +
                 show(memo));
        }
    }

    // snapshot dobara load ho jaata hai? (asli core checksum bhi yahi check karta hai)
    const Json savedSnapshot = snapshot_;
    const Json savedEffects = lastEffects_;
    std::string why;
    bool ok = true;
    try {
        Json out;
        handleUpdate(snapshot_, Json::object(), Json::array(), out);
    } catch (const std::exception& error) {
        ok = false;
        why = error.what();
    }
    snapshot_ = savedSnapshot;
    lastEffects_ = savedEffects;
    if (!ok) fail("assertSnapshotValid: snapshot dobara load nahi hua — " + why);

    return *this;
}

LiveTest& LiveTest::assertPropertyLocked(const std::string& property)
{
    flush();
    if (locked_.find(property) == locked_.end()) {
        fail("assertPropertyLocked(\"" + property + "\") fail — ye property lock() nahi ki gayi");
    }
    const Json bag = data();
    const Json before = initialData_.contains(property) ? initialData_[property] : Json();
    const Json after = (bag.isObject() && bag.contains(property)) ? bag[property] : Json();
    if (!(before == after)) {
        fail("assertPropertyLocked(\"" + property + "\") fail — value badal gayi (" +
             show(before) + " -> " + show(after) + ")");
    }
    return *this;
}

LiveTest& LiveTest::assertForbidden()
{
    flush();
    if (!Authorize::isForbidden(lastEffects_)) {
        fail("assertForbidden() fail — effects me 403 nahi mila. Effects: " + show(lastEffects_));
    }
    return *this;
}

LiveTest& LiveTest::assertOk()
{
    flush();
    if (Authorize::isForbidden(lastEffects_)) {
        fail("assertOk() fail — effects 403 (forbidden) hain");
    }
    assertNoErrors();
    return *this;
}

// ============================================================
//  output
// ============================================================

LiveTest& LiveTest::render()
{
    flush();
    return *this;
}

Json LiveTest::snapshot() const
{
    return snapshot_;
}

Json LiveTest::data() const
{
    return snapshot_.isObject() && snapshot_.contains("data") ? snapshot_["data"] : Json::object();
}

Json LiveTest::effects() const
{
    return lastEffects_;
}

std::size_t LiveTest::returnCount() const
{
    if (!lastEffects_.isObject() || !lastEffects_.contains("returns")) return 0;
    const Json returns = lastEffects_["returns"];
    return returns.isArray() ? returns.getArray().size() : 0;
}

Json LiveTest::lastReturn() const
{
    const std::size_t count = returnCount();
    if (count == 0) return Json();
    return lastEffects_["returns"][count - 1];
}

bool LiveTest::hasProperty(const std::string& property) const
{
    const Json bag = data();
    return bag.isObject() && bag.contains(property);
}

} // namespace Live
} // namespace nova
