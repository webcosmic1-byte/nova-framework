#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Http/Cookie.hpp>
#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Session — ek user ki session (data + flash + expiry)
//
//  Usage:
//      nova::Session s;                       // naya session (random id)
//      s.set("user_id", "42").setInt("visits", 1);
//      s.get("user_id");                      // "42"
//      s.flash("notice", "Saved!");           // sirf agle request tak
//      s.increment("visits");                 // 2
//      s.toJson();                            // save karne ke liye text
//
//  SessionStore sessions ko yaad rakhta hai (in-memory):
//      nova::SessionStore store;
//      nova::Session& s = store.create();
//      store.find(s.id());                    // expired session -> nullptr
// ============================================================

class SessionStore;

class Session {
private:
    friend class SessionStore;                      // rekey/owner ke liye
    // is session ka owner store (null = store me nahi hai). SessionStore::create/find/save
    // isko set karta hai, taaki regenerate() purani key store se hata sake.
    SessionStore* owner_ = nullptr;
    std::string id_;
    std::map<std::string, std::string> data_;
    std::map<std::string, std::string> flash_;      // pichhle request ke flash
    std::map<std::string, std::string> newFlash_;   // is request me daale gaye flash
    std::int64_t createdAt_ = 0;
    std::int64_t lastActivity_ = 0;
    std::int64_t expiresAt_ = 0;
    int lifetime_ = 1800;                           // seconds (30 min)
    bool dirty_ = false;

    static std::int64_t nowSeconds();

public:
    Session();                                      // naya random id
    explicit Session(const std::string& id);

    // ---- id ----
    const std::string& id() const;
    Session& setId(const std::string& id);
    // naya id, data wahi. Agar session kisi SessionStore me hai to store bhi
    // re-key hota hai aur purana id poori tarah mit jata hai (session fixation se bachao).
    std::string regenerate();
    static std::string generateId();                // random UUID v4
    static bool isValidId(const std::string& id);

    // ---- data ----
    bool has(const std::string& key) const;
    std::string get(const std::string& key, const std::string& defaultValue = "") const;
    int getInt(const std::string& key, int defaultValue = 0) const;
    bool getBool(const std::string& key, bool defaultValue = false) const;
    double getDouble(const std::string& key, double defaultValue = 0.0) const;
    Json getJson(const std::string& key, const Json& defaultValue = Json()) const;

    Session& set(const std::string& key, const std::string& value);
    Session& set(const std::string& key, const char* value);
    Session& setInt(const std::string& key, int value);
    Session& setBool(const std::string& key, bool value);
    Session& setDouble(const std::string& key, double value);
    Session& setJson(const std::string& key, const Json& value);
    Session& setMany(const std::map<std::string, std::string>& values);
    Session& remove(const std::string& key);
    Session& forget(const std::string& key);        // remove ka doosra naam
    Session& clear();                               // data + flash sab khali
    Session& flush();                               // clear ka doosra naam
    std::string pull(const std::string& key, const std::string& defaultValue = "");   // get + remove

    const std::map<std::string, std::string>& all() const;
    std::vector<std::string> keys() const;
    std::vector<std::string> values() const;
    std::size_t count() const;
    bool isEmpty() const;

    Session& push(const std::string& key, const std::string& value);   // list me add (comma se juda)
    std::vector<std::string> getList(const std::string& key) const;
    int increment(const std::string& key, int by = 1);
    int decrement(const std::string& key, int by = 1);

    // ---- flash (sirf agle request tak) ----
    Session& flash(const std::string& key, const std::string& value);
    std::string getFlash(const std::string& key, const std::string& defaultValue = "") const;
    bool hasFlash(const std::string& key) const;
    const std::map<std::string, std::string>& flashes() const;
    void ageFlash();                                // newFlash -> flash, purane flash hat jate hain

    // ---- time ----
    std::int64_t createdAt() const;
    std::int64_t lastActivity() const;
    std::int64_t expiresAt() const;
    int lifetime() const;
    Session& setLifetime(int seconds);
    Session& setExpiresAt(std::int64_t epochSeconds);
    bool isExpired(std::int64_t now = 0) const;
    Session& touch();                               // lastActivity = now, expiresAt = now + lifetime
    bool isDirty() const;
    Session& markClean();

    // ---- serialisation ----
    Json toJson() const;
    std::string serialize() const;
    static Session deserialize(const std::string& text);       // throws on bad text
    static bool tryDeserialize(const std::string& text, Session& out);
    std::string toCookieHeader() const;             // "session=<id>; Path=/; HttpOnly; SameSite=Lax"

    bool operator==(const Session& other) const;
    bool operator!=(const Session& other) const;
};

// ============================================================
//  nova::SessionStore — sessions ka in-memory store
// ============================================================
class SessionStore {
private:
    // Server worker pool se ek saath kai threads store use karte hain — map
    // insert/erase concurrent find ke saath UB thi. Har method mutex ke andar.
    // (Lautaye gaye Session&/Session* tab tak valid hain jab tak koi doosra
    //  thread usi entry ko erase/update na kare.)
    mutable std::recursive_mutex mutex_;
    std::map<std::string, Session> sessions_;
    int lifetime_ = 1800;
    std::string cookieName_ = "session";

public:
    SessionStore();

    Session& create();                              // naya session banao aur store me rakho
    Session& create(const std::string& id);
    Session* find(const std::string& id);           // expired -> nullptr (hata bhi deta hai)
    const Session* find(const std::string& id) const;
    bool exists(const std::string& id) const;
    bool destroy(const std::string& id);
    bool save(const Session& session);              // store me daalo / update karo
    // purani key hatao aur nayi key par session rakho (regenerate ke liye)
    bool rekey(const std::string& oldId, const Session& session);
    std::size_t count() const;
    std::size_t purgeExpired();
    void clear();
    std::vector<std::string> ids() const;

    int lifetime() const;
    SessionStore& setLifetime(int seconds);
    const std::string& cookieName() const;
    SessionStore& setCookieName(const std::string& name);
    Cookie cookieFor(const Session& session) const; // session id wala cookie
};

} // namespace nova
