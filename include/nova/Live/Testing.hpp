#pragma once

// ============================================================
//  nova::Live::Testing — LiveTest (fluent component testing)
//
//      #include <nova/Live/Testing.hpp>
//
//      auto t = nova::Live::LiveTest::test([] { return std::make_unique<Counter>(); });
//      t.set("count", 5)
//       .call("increment")
//       .assertSet("count", 6)
//       .assertSee("Count: 6")
//       .assertDispatched("counter:changed");
//
//  LiveTest component ko usi handleUpdate() se chalata hai jo transport
//  use karta hai — isliye test asli wire path hi exercise karta hai.
//  Har assert fail par nova::Live::TestFailure (std::runtime_error)
//  throw karta hai, saaf message ke saath.
//
//  Request kab jaata hai?
//      set()/call() sirf queue karte hain. Pehla assert (ya render())
//      ek hi wire request bhejta hai jisme saare queued updates + calls
//      hote hain. Uske baad phir se set()/call() karo to naya request
//      usi latest snapshot se chalta hai.
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Live/CoreCompat.hpp>

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace nova {
namespace Live {

// ============================================================
//  TestFailure — assert fail hone par yahi throw hota hai
// ============================================================
class TestFailure : public std::runtime_error {
public:
    explicit TestFailure(const std::string& what) : std::runtime_error(what) {}
};

// ============================================================
//  LiveTest
// ============================================================
class LiveTest {
public:
    using Factory = std::function<std::unique_ptr<Component>()>;

    explicit LiveTest(Factory factory);
    static LiveTest test(Factory factory);

    // ---- setup (queue) ----
    LiveTest& set(const std::string& property, const Json& value);
    LiveTest& lock(const std::string& property);      // client se likha nahi ja sakta
    LiveTest& unlock(const std::string& property);
    LiveTest& call(const std::string& method, const Json& params = Json::array());

    // ---- assertions (har ek pehle request bhejta hai) ----
    LiveTest& assertSet(const std::string& property, const Json& expected);
    LiveTest& assertSee(const std::string& text);
    LiveTest& assertDontSee(const std::string& text);
    LiveTest& assertDispatched(const std::string& event, const Json& payload = Json());
    LiveTest& assertNotDispatched(const std::string& event);
    LiveTest& assertHasErrors(const std::string& field = "");
    LiveTest& assertNoErrors();
    LiveTest& assertReturned(std::size_t index, const Json& expected);
    LiveTest& assertRedirect(const std::string& url);
    LiveTest& assertNoRedirect();
    LiveTest& assertSnapshotValid();
    LiveTest& assertPropertyLocked(const std::string& property);
    LiveTest& assertForbidden();
    LiveTest& assertOk();

    // ---- output ----
    LiveTest& render();                // request bhejo (agar zaroorat ho)
    std::string html();                // effects ka html
    Json snapshot() const;             // maujooda snapshot (data + memo)
    Json data() const;                 // snapshot["data"]
    Json effects() const;              // aakhri request ke effects
    Json lastReturn() const;           // aakhri return value (koi nahi -> null)
    std::size_t returnCount() const;
    bool hasProperty(const std::string& property) const;
    bool wasBlocked() const { return blocked_; }   // locked property par set() aaya tha?

private:
    void flush();
    [[noreturn]] void fail(const std::string& message) const;
    Json htmlValue();
    std::vector<Json> dispatches() const;
    Json errorBag() const;

    Factory factory_;
    Json snapshot_;
    Json initialData_;
    Json lastEffects_;
    std::map<std::string, Json> pendingUpdates_;
    std::vector<Json> pendingCalls_;
    std::set<std::string> locked_;
    bool ran_ = false;
    bool dirty_ = false;
    bool blocked_ = false;
};

} // namespace Live
} // namespace nova
