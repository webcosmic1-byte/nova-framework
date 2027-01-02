#pragma once

// ============================================================
//  nova::Live — server-driven reactive components (Livewire jaisa)
//
//  Wave 1 = component core: properties, lifecycle hooks, actions,
//  computed properties, validation, events, snapshot + checksum,
//  children (nested components).
//
//  Ek component = nova::Live::Component se derive hui class:
//
//      class Counter : public nova::Live::Component {
//      public:
//          Counter() {
//              addProperty("count", Json(0));                 // default value
//              addProperty("name", Json(""));
//              lockProperty("count");                          // client ise badal nahi sakta
//              addRule("name", "required|min:3");              // validation rule
//              addComputed("doubled", [this] { return Json(get("count").toInt() * 2); });
//              addAction("increment", [this](const std::vector<Json>& args) {
//                  set("count", Json(get("count").toInt() + 1));
//                  dispatch("counter-changed", Json::object({{"count", get("count")}}));
//                  return Json(true);
//              });
//          }
//          std::string render() override { return "<button>+</button>"; }
//      };
//
//  Transport (HTTP/WebSocket) agent ka kaam:
//      1. registry se component banao (LiveRegistry) -> mount()
//      2. renderComponentHtml(c) -> HTML + snapshot (base64) client ko bhejo
//      3. update aaye to handleUpdate(...) (nova/Live/LiveEnvelope.hpp)
//
//  Snapshot ka wire shape (sab agents isi par agree karte hain):
//      {"data": {..props..},
//       "memo": {"id": "...", "name": "...", "path": "/", "method": "GET",
//                "checksum": "<hex hmac>", "children": {..optional..}}}
//
//  NOTE: renderComponentHtml()/handleUpdate() bina socket ke chalte hain —
//  wo LiveEnvelope.hpp me hain, ye header sirf component ka dhancha hai.
// ============================================================

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Live {

// ============================================================
//  LiveError — nova::Live ki saari galtiyan (snapshot tamper, galat
//  shape, etc.) isi se aati hain. std::runtime_error se derive hai,
//  isliye `catch (const std::exception&)` bhi pakad leta hai.
// ============================================================
class LiveError : public std::runtime_error {
public:
    explicit LiveError(const std::string& what) : std::runtime_error(what) {}
};

// ============================================================
//  UrlSync — ek property ka query-string binding (metadata).
//  Transport agent ise padh kar URL se property set karta hai aur
//  property badalne par URL update karta hai (history push/replace).
// ============================================================
struct UrlSync {
    std::string name;              // property ka naam
    std::string alias;             // query param ka naam (khaali = name hi)
    Json defaultValue;             // query param na mile to ye value
    bool replaceHistory = false;   // true = replaceState, false = pushState
};

// ============================================================
//  ActionResult — callAction() ka natija.
//  ok = false hone par value null aur error me wajah hoti hai
//  (unknown action / action ne exception throw kiya).
// ============================================================
struct ActionResult {
    bool ok = false;
    Json value;
    std::string error;
};

// ============================================================
//  generateComponentId() — naya random component id (32 hex chars,
//  OS CSPRNG se). renderComponentHtml() khud bhi bula leta hai agar
//  component ki id khaali ho.
// ============================================================
std::string generateComponentId();

// ============================================================
//  nova::Live::Component — base class
//
//  Sab kuch ek hi jagah: properties, hooks, actions, computed,
//  validation, events, snapshot, children.
//
//  Thread-safety: ek component ek request ke andar hi use hota hai,
//  isliye koi lock nahi hai. Ek hi instance do threads me mat chalao.
// ============================================================
class Component {
public:
    // action ka signature: args = client se aaye params, return = Json
    // (ye value response ke effects.returns me chali jaati hai)
    using Action = std::function<Json(const std::vector<Json>& args)>;

    // computed property ka function — lazily chalta hai, ek request ke
    // liye cache hota hai (koi bhi property set hone par cache saaf).
    using Computed = std::function<Json()>;

    Component();
    virtual ~Component();

    Component(const Component&) = delete;
    Component& operator=(const Component&) = delete;

    // ------------------------------------------------------------
    //  1. Properties — named, JSON-typed values
    // ------------------------------------------------------------

    // property declare karo (constructor me karna sabse accha hai).
    // pehle se hai to sirf default value badal jaati hai.
    void addProperty(const std::string& name, const Json& defaultValue = Json());

    bool hasProperty(const std::string& name) const;

    // declare kiye gaye properties, declaration ke order me.
    std::vector<std::string> propertyNames() const;

    // value padho. property na ho to computed property try hoti hai;
    // wo bhi na ho to Json() (null) milta hai.
    Json get(const std::string& name) const;

    // server-side set (hooks ke saath):
    //   updating(name, value) -> false ya exception = veto, kuch nahi badalta
    //   value assign -> computed cache saaf -> updated(name)
    // return true = value lag gayi.
    // ye validation NAHI karta — client se aayi value ke liye
    // setFromClient() use karo.
    bool set(const std::string& name, const Json& value);

    // client se aayi value (handleUpdate isi ko bulata hai):
    //   1. property exist karti hai?
    //   2. locked hai? -> error, reject
    //   3. us property ke rules pass hote hain? -> nahi to error, reject
    //      (invalid change apply NAHI hota — Livewire jaisa)
    //   4. warna set() (hooks ke saath)
    // reject hone par errors() me message chala jaata hai.
    bool setFromClient(const std::string& name, const Json& value);

    // saari properties ka object (snapshot ka "data").
    Json data() const;

    // properties ko bina hook/validation ke bhar do (snapshot restore ke
    // liye fromSnapshot andar se use karta hai). jo key pehle se declare
    // nahi hai wo bhi property ban jaati hai.
    void loadData(const Json& data);

    // ---- locked property ----
    // locked = client ise kabhi badal nahi sakta (setFromClient reject
    // karta hai). Server-side set() par koi rok nahi.
    void lockProperty(const std::string& name, bool locked = true);
    bool isLocked(const std::string& name) const;
    std::vector<std::string> lockedProperties() const;

    // ---- url-synced property ----
    // property ko query-string se bind karo. alias khaali ho to name hi
    // query param banega. default = abhi ki value.
    void urlSync(const std::string& name, const std::string& alias = "",
                 bool replaceHistory = false);
    bool isUrlSynced(const std::string& name) const;
    std::vector<UrlSync> urlSynced() const;

    // ------------------------------------------------------------
    //  2. Lifecycle hooks (sab default khaali hain)
    // ------------------------------------------------------------

    // component pehli baar bana (registry se create hone ke baad transport
    // ise bulata hai). yahan initial data load karo.
    virtual void mount() {}

    // snapshot se data load hone ke BAAD chalta hai (fromSnapshot ke andar).
    virtual void hydrate() {}

    // snapshot likhne se PEHLE chalta hai (handleUpdate ke andar, updates
    // aur actions ke baad). yahan final state set karo.
    virtual void dehydrate() {}

    // property badalne se pehle. false return karo ya exception throw karo
    // -> change veto (value lagti nahi). default = allow.
    virtual bool updating(const std::string& name, const Json& value)
    {
        (void)name;
        (void)value;
        return true;
    }

    // property badal jaane ke baad.
    virtual void updated(const std::string& name) { (void)name; }

    // render() se pehle / baad.
    virtual void rendering() {}
    virtual void rendered() {}

    // pure virtual: component ka andar ka HTML (wrapper div renderComponentHtml
    // lagata hai). nova::Template ya seedha string — dono chalega.
    virtual std::string render() = 0;

    // ------------------------------------------------------------
    //  3. Actions — client se callable named methods
    // ------------------------------------------------------------

    // ek hi naam se dobara add karo to purana replace ho jaata hai.
    void addAction(const std::string& name, Action action);
    bool hasAction(const std::string& name) const;
    std::vector<std::string> actionNames() const;

    // action chalao. KABHI throw nahi karta:
    //   unknown action -> {ok:false, error:"Unknown action: ..."} + component error
    //   action ka exception -> {ok:false, error:<what>} + component error
    ActionResult callAction(const std::string& name, const std::vector<Json>& args = {});

    // ------------------------------------------------------------
    //  4. Computed properties — lazy + per-request cache
    // ------------------------------------------------------------

    void addComputed(const std::string& name, Computed fn);
    bool hasComputed(const std::string& name) const;

    // pehli baar fn chalta hai, phir cache se aata hai. property na ho to
    // LiveError throw karta hai (programmer ki galti hai).
    Json computedValue(const std::string& name) const;

    // cache me pehle se pada hai? (test/debug ke liye)
    bool isComputedCached(const std::string& name) const;

    // cache saaf karo — ek naam ka, ya saara.
    // Invalidation rule: koi bhi property set (set/setFromClient/loadData)
    // aur fromSnapshot() poora computed cache saaf kar deta hai.
    void unsetComputed(const std::string& name);
    void unsetComputed();

    // ------------------------------------------------------------
    //  5. Validation — "required|min:3|email" jaisi rule strings
    // ------------------------------------------------------------

    // Supported rules (| se jude, params : ke baad, multiple params , se):
    //   required  nullable  string  integer  numeric  boolean  array
    //   min:N     max:N     size:N  between:A,B
    //   in:a,b,c  regex:PATTERN
    //   email     url       date
    //   confirmed (field_confirmation se match)  same:otherField
    void addRule(const std::string& property, const std::string& ruleText);
    void setRules(const std::map<std::string, std::string>& rules);
    std::map<std::string, std::string> rules() const;

    // saari rules current data par chalao. errors() bhar jaata hai.
    // return true = sab pass.
    bool validate();

    // sirf di gayi properties ki rules chalao (baaki errors saaf ho jaate hain).
    bool validateOnly(const std::vector<std::string>& properties);

    // ek property ki ek value ko uske rules par tol do (data change kiye
    // bina). outMessages me fail hue messages aate hain.
    // return true = pass.
    bool validateValue(const std::string& property, const Json& value,
                       std::vector<std::string>& outMessages) const;

    // error bag saaf karo.
    void resetValidation();

    // property -> messages. component-level errors "component" key me
    // jaate hain (unknown action, hook ka exception, ...).
    const std::map<std::string, std::vector<std::string>>& errors() const;
    bool hasErrors() const;

    // custom messages: key "field.rule" ("email.required") ya sirf "rule"
    // ("required"). text me :attribute aur :value daal sakte ho.
    void setMessages(const std::map<std::string, std::string>& messages);

    // ek error message haath se daalo.
    void addError(const std::string& property, const std::string& message);
    // component-level error ("component" key ke andar).
    void addComponentError(const std::string& message);

    // ------------------------------------------------------------
    //  6. Events
    // ------------------------------------------------------------

    // client ko bhejne ke liye event record karo.
    // payload object ho to params = payload; null ho to {}; warna
    // {"value": payload}.
    void dispatch(const std::string& eventName, const Json& payload = Json());

    // dispatch + isi waqt apne listeners (listen() se jude actions) chalao.
    void dispatchLocal(const std::string& eventName, const Json& payload = Json());

    // client se aaya event -> kaunsa action chalega. ek event par kai
    // action ho sakte hain. action ko payload ek hi arg ke roop me milta hai.
    void listen(const std::string& eventName, const std::string& actionName);
    std::map<std::string, std::vector<std::string>> listeners() const;

    // registered listeners turant chalao (record nahi karta).
    // return = kitne listeners chale.
    std::size_t fireListeners(const std::string& eventName, const Json& payload = Json());

    // client ko bhejne wale events: [{"name": "...", "params": {..}}]
    std::vector<Json> dispatchedEvents() const;
    void clearDispatchedEvents();

    // ------------------------------------------------------------
    //  7. Identity + snapshot
    // ------------------------------------------------------------

    std::string id() const;                        // random, pehle render par
    void setId(const std::string& id);
    std::string name() const;                      // registry naam, e.g. "counter"
    void setName(const std::string& name);
    std::string path() const;                      // page ka path, default "/"
    void setPath(const std::string& path);
    std::string method() const;                    // "GET" / "POST" / ...
    void setMethod(const std::string& method);

    // checksum ka secret — process-wide ek hi hota hai. set na karo to
    // ek built-in default lagta hai (production me apna secret set karo,
    // warna snapshot banana kisi ke liye bhi mumkin hai).
    static void setChecksumSecret(const std::string& secret);
    static const std::string& checksumSecret();

    // canonical JSON (data + memo, checksum ke bina) par HMAC-SHA256,
    // hex me. canonical = compact dump, keys sorted (nova::Json khud
    // sorted dump karta hai).
    static std::string checksumOf(const Json& data, const Json& memo,
                                  const std::string& secret = "");

    // snapshot banao: {"data": {...}, "memo": {id,name,path,method,checksum[,children]}}
    // (dehydrate() khud se nahi chalta — handleUpdate usko bulata hai.)
    Json snapshotJson() const;

    // memo (checksum ke bina, children ke saath agar hain).
    Json memoJson() const;

    // snapshot se state restore karo:
    //   1. shape check (data object + memo object)
    //   2. checksum verify — galat/tampered ho to LiveError throw
    //   3. id/name/path/method + props + children load
    //   4. hydrate() chalao
    // throw hone par component ki state waisi hi rehti hai (kuch load nahi hota).
    bool fromSnapshot(const Json& snapshot);

    // ------------------------------------------------------------
    //  8. Children (nested components)
    // ------------------------------------------------------------

    // bacche ka snapshot memo.children me "childId" key se chala jaata hai.
    void addChild(const std::string& childId, const Json& snapshotJson);
    bool hasChild(const std::string& childId) const;
    std::map<std::string, Json> children() const;
    // children ke snapshots, id ke order me.
    std::vector<Json> childSnapshots() const;
    void clearChildren();

    // ------------------------------------------------------------
    //  9. Redirect (optional) — effects.redirect me chala jaata hai
    // ------------------------------------------------------------
    void redirectTo(const std::string& url, bool replace = false);
    std::string redirectUrl() const;
    bool redirectReplace() const;
    void clearRedirect();

private:
    // props (declaration order bhi yaad rakhte hain)
    std::map<std::string, Json> props_;
    std::vector<std::string> propOrder_;

    std::set<std::string> locked_;
    std::map<std::string, UrlSync> urlSync_;

    std::map<std::string, Computed> computed_;
    mutable std::map<std::string, Json> computedCache_;

    std::map<std::string, Action> actions_;
    std::map<std::string, std::vector<std::string>> listeners_;
    std::vector<Json> dispatched_;

    std::map<std::string, std::string> rules_;
    std::map<std::string, std::string> messages_;
    std::map<std::string, std::vector<std::string>> errors_;

    std::map<std::string, Json> children_;

    std::string id_;
    std::string name_;
    std::string path_ = "/";
    std::string method_ = "GET";
    std::string redirectUrl_;
    bool redirectReplace_ = false;
};

} // namespace Live
} // namespace nova
