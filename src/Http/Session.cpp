// ============================================================
//  nova::Session + nova::SessionStore — implementation
// ============================================================

#include <nova/Http/Session.hpp>

#include <nova/Config.hpp>

#include <cstdlib>
#include <ctime>

#include <nova/Uuid.hpp>

namespace nova {

namespace {

std::string joinList(const std::vector<std::string>& items)
{
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) out += ',';
        out += items[i];
    }
    return out;
}

std::vector<std::string> splitList(const std::string& text)
{
    std::vector<std::string> out;
    if (text.empty()) return out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t comma = text.find(',', start);
        const std::string part = (comma == std::string::npos)
                                     ? text.substr(start)
                                     : text.substr(start, comma - start);
        if (!part.empty()) out.push_back(part);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out;
}

} // namespace

// ============================================================
//  Session
// ============================================================

std::int64_t Session::nowSeconds()
{
    return static_cast<std::int64_t>(std::time(nullptr));
}

Session::Session()
    : id_(generateId()),
      createdAt_(nowSeconds()),
      lastActivity_(createdAt_)
{
    lifetime_ = Config::envInt("NOVA_SESSION_LIFETIME", lifetime_);
    expiresAt_ = createdAt_ + lifetime_;
}

Session::Session(const std::string& id)
    : id_(id),
      createdAt_(nowSeconds()),
      lastActivity_(createdAt_)
{
    lifetime_ = Config::envInt("NOVA_SESSION_LIFETIME", lifetime_);
    expiresAt_ = createdAt_ + lifetime_;
}

std::string Session::generateId()
{
    return Uuid::v4().toString();
}

bool Session::isValidId(const std::string& id)
{
    if (id.empty() || id.size() > 128) return false;
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                     || c == '-' || c == '_' || c == '.';
        if (!ok) return false;
    }
    return true;
}

// ---- id ----

const std::string& Session::id() const
{
    return id_;
}

Session& Session::setId(const std::string& id)
{
    id_ = id;
    dirty_ = true;
    return *this;
}

std::string Session::regenerate()
{
    const std::string oldId = id_;
    id_ = generateId();
    dirty_ = true;
    // Session fixation fix: pehle sirf id_ badalta tha aur store me purani key par
    // wahi object pada rehta tha — purane cookie se bhi logged-in session mil jata tha.
    // Ab store ko bolo ki purani key hata kar nayi par re-key kare.
    // naya id pehle local me le lo — rekey() purani key wala map node erase kar
    // deta hai, yaani `*this` uske baad freed memory hai. Pehle `return id_`
    // freed node se padhta tha (use-after-free).
    const std::string newId = id_;
    if (owner_ != nullptr && oldId != newId) {
        owner_->rekey(oldId, *this);      // iske baad `this` ko chhuo mat
    }
    return newId;
}

// ---- data ----

bool Session::has(const std::string& key) const
{
    return data_.find(key) != data_.end();
}

std::string Session::get(const std::string& key, const std::string& defaultValue) const
{
    const auto it = data_.find(key);
    return it == data_.end() ? defaultValue : it->second;
}

int Session::getInt(const std::string& key, int defaultValue) const
{
    const auto it = data_.find(key);
    if (it == data_.end() || it->second.empty()) return defaultValue;
    try {
        std::size_t used = 0;
        const int value = std::stoi(it->second, &used);
        if (used != it->second.size()) return defaultValue;
        return value;
    } catch (...) {
        return defaultValue;
    }
}

bool Session::getBool(const std::string& key, bool defaultValue) const
{
    const auto it = data_.find(key);
    if (it == data_.end()) return defaultValue;
    return it->second == "1" || it->second == "true";
}

double Session::getDouble(const std::string& key, double defaultValue) const
{
    const auto it = data_.find(key);
    if (it == data_.end() || it->second.empty()) return defaultValue;
    try {
        std::size_t used = 0;
        const double value = std::stod(it->second, &used);
        if (used != it->second.size()) return defaultValue;
        return value;
    } catch (...) {
        return defaultValue;
    }
}

Json Session::getJson(const std::string& key, const Json& defaultValue) const
{
    const auto it = data_.find(key);
    if (it == data_.end()) return defaultValue;
    Json out;
    if (!Json::tryParse(it->second, out)) return defaultValue;
    return out;
}

Session& Session::set(const std::string& key, const std::string& value)
{
    data_[key] = value;
    dirty_ = true;
    return *this;
}

Session& Session::set(const std::string& key, const char* value)
{
    return set(key, std::string(value == nullptr ? "" : value));
}

Session& Session::setInt(const std::string& key, int value)
{
    return set(key, std::to_string(value));
}

Session& Session::setBool(const std::string& key, bool value)
{
    return set(key, value ? "1" : "0");
}

Session& Session::setDouble(const std::string& key, double value)
{
    return set(key, std::to_string(value));
}

Session& Session::setJson(const std::string& key, const Json& value)
{
    return set(key, value.dump());
}

Session& Session::setMany(const std::map<std::string, std::string>& values)
{
    for (const auto& item : values) set(item.first, item.second);
    return *this;
}

Session& Session::remove(const std::string& key)
{
    data_.erase(key);
    flash_.erase(key);
    newFlash_.erase(key);
    dirty_ = true;
    return *this;
}

Session& Session::forget(const std::string& key)
{
    return remove(key);
}

Session& Session::clear()
{
    data_.clear();
    flash_.clear();
    newFlash_.clear();
    dirty_ = true;
    return *this;
}

Session& Session::flush()
{
    return clear();
}

std::string Session::pull(const std::string& key, const std::string& defaultValue)
{
    const std::string value = get(key, defaultValue);
    remove(key);
    return value;
}

const std::map<std::string, std::string>& Session::all() const
{
    return data_;
}

std::vector<std::string> Session::keys() const
{
    std::vector<std::string> out;
    out.reserve(data_.size());
    for (const auto& item : data_) out.push_back(item.first);
    return out;
}

std::vector<std::string> Session::values() const
{
    std::vector<std::string> out;
    out.reserve(data_.size());
    for (const auto& item : data_) out.push_back(item.second);
    return out;
}

std::size_t Session::count() const
{
    return data_.size();
}

bool Session::isEmpty() const
{
    return data_.empty();
}

Session& Session::push(const std::string& key, const std::string& value)
{
    std::vector<std::string> list = splitList(get(key));
    list.push_back(value);
    return set(key, joinList(list));
}

std::vector<std::string> Session::getList(const std::string& key) const
{
    return splitList(get(key));
}

int Session::increment(const std::string& key, int by)
{
    // int overflow UB tha; long long me jodkar clamp karo
    long long value = static_cast<long long>(getInt(key, 0)) + static_cast<long long>(by);
    if (value > 2147483647LL) value = 2147483647LL;
    if (value < -2147483647LL - 1) value = -2147483647LL - 1;
    setInt(key, static_cast<int>(value));
    return static_cast<int>(value);
}

int Session::decrement(const std::string& key, int by)
{
    // Seedha long long me ghatao. Pehle -static_cast<long long>(by) ko wapas int me
    // cast kiya jata tha — INT_MIN par wo phir INT_MIN hi ban jata tha aur decrement
    // ulat kar increment jaisa behave karta tha.
    long long value = static_cast<long long>(getInt(key, 0)) - static_cast<long long>(by);
    if (value > 2147483647LL) value = 2147483647LL;
    if (value < -2147483647LL - 1) value = -2147483647LL - 1;
    setInt(key, static_cast<int>(value));
    return static_cast<int>(value);
}

// ---- flash ----

Session& Session::flash(const std::string& key, const std::string& value)
{
    newFlash_[key] = value;
    dirty_ = true;
    return *this;
}

std::string Session::getFlash(const std::string& key, const std::string& defaultValue) const
{
    const auto it = flash_.find(key);
    if (it != flash_.end()) return it->second;
    const auto fresh = newFlash_.find(key);
    if (fresh != newFlash_.end()) return fresh->second;
    return defaultValue;
}

bool Session::hasFlash(const std::string& key) const
{
    return flash_.find(key) != flash_.end() || newFlash_.find(key) != newFlash_.end();
}

const std::map<std::string, std::string>& Session::flashes() const
{
    return flash_;
}

void Session::ageFlash()
{
    flash_ = newFlash_;
    newFlash_.clear();
    dirty_ = true;
}

// ---- time ----

std::int64_t Session::createdAt() const
{
    return createdAt_;
}

std::int64_t Session::lastActivity() const
{
    return lastActivity_;
}

std::int64_t Session::expiresAt() const
{
    return expiresAt_;
}

int Session::lifetime() const
{
    return lifetime_;
}

Session& Session::setLifetime(int seconds)
{
    lifetime_ = seconds;
    expiresAt_ = lastActivity_ + lifetime_;
    dirty_ = true;                   // naya expiry persist ho (isDirty() hook)
    return *this;
}

Session& Session::setExpiresAt(std::int64_t epochSeconds)
{
    expiresAt_ = epochSeconds;
    dirty_ = true;                   // explicit expiry bhi dirty hai
    return *this;
}

bool Session::isExpired(std::int64_t now) const
{
    const std::int64_t current = (now == 0) ? nowSeconds() : now;
    return expiresAt_ <= current;
}

Session& Session::touch()
{
    lastActivity_ = nowSeconds();
    expiresAt_ = lastActivity_ + lifetime_;
    dirty_ = true;   // slid expiry persist ho (pehle markClean() ke baad ud jati thi)
    return *this;
}

bool Session::isDirty() const
{
    return dirty_;
}

Session& Session::markClean()
{
    dirty_ = false;
    return *this;
}

// ---- serialisation ----

Json Session::toJson() const
{
    Json out = Json::object();
    out["id"] = id_;
    Json data = Json::object();
    for (const auto& item : data_) data[item.first] = item.second;
    out["data"] = data;
    Json flash = Json::object();
    for (const auto& item : flash_) flash[item.first] = item.second;
    out["flash"] = flash;
    Json newFlash = Json::object();
    for (const auto& item : newFlash_) newFlash[item.first] = item.second;
    out["newFlash"] = newFlash;
    out["createdAt"] = createdAt_;
    out["lastActivity"] = lastActivity_;
    out["expiresAt"] = expiresAt_;
    out["lifetime"] = lifetime_;
    return out;
}

std::string Session::serialize() const
{
    return toJson().dump();
}

Session Session::deserialize(const std::string& text)
{
    Session s;
    if (!tryDeserialize(text, s)) {
        throw std::runtime_error("nova::Session: bad session text");
    }
    return s;
}

bool Session::tryDeserialize(const std::string& text, Session& out)
{
    Json j;
    if (!Json::tryParse(text, j)) return false;
    if (!j.isObject()) return false;

    Session s;
    if (j.contains("id") && j["id"].isString()) s.id_ = j["id"].asString();
    if (j.contains("data") && j["data"].isObject()) {
        for (const auto& item : j["data"].items()) {
            s.data_[item.first] = item.second.isString() ? item.second.asString() : item.second.dump();
        }
    }
    if (j.contains("flash") && j["flash"].isObject()) {
        for (const auto& item : j["flash"].items()) {
            s.flash_[item.first] = item.second.isString() ? item.second.asString() : item.second.dump();
        }
    }
    if (j.contains("newFlash") && j["newFlash"].isObject()) {
        for (const auto& item : j["newFlash"].items()) {
            s.newFlash_[item.first] = item.second.isString() ? item.second.asString() : item.second.dump();
        }
    }
    if (j.contains("createdAt") && j["createdAt"].isNumber()) s.createdAt_ = j["createdAt"].toLong();
    if (j.contains("lastActivity") && j["lastActivity"].isNumber()) s.lastActivity_ = j["lastActivity"].toLong();
    if (j.contains("expiresAt") && j["expiresAt"].isNumber()) s.expiresAt_ = j["expiresAt"].toLong();
    if (j.contains("lifetime") && j["lifetime"].isNumber()) s.lifetime_ = j["lifetime"].toInt();
    s.dirty_ = false;
    out = s;
    return true;
}

std::string Session::toCookieHeader() const
{
    Cookie c("session", id_);
    c.setPath("/").setHttpOnly(true).setSameSite(SameSite::Lax);
    return c.toString();
}

bool Session::operator==(const Session& other) const
{
    return id_ == other.id_ && data_ == other.data_ && flash_ == other.flash_
        && newFlash_ == other.newFlash_ && createdAt_ == other.createdAt_
        && lastActivity_ == other.lastActivity_ && expiresAt_ == other.expiresAt_
        && lifetime_ == other.lifetime_;
}

bool Session::operator!=(const Session& other) const
{
    return !(*this == other);
}

// ============================================================
//  SessionStore
// ============================================================

SessionStore::SessionStore() = default;

Session& SessionStore::create()
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    Session s;
    s.setLifetime(lifetime_);
    const std::string id = s.id();
    s.owner_ = this;
    auto result = sessions_.emplace(id, std::move(s));
    return result.first->second;
}

Session& SessionStore::create(const std::string& id)
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    // Session fixation se bachao: invalid id ho to naya random id banao.
    // Aur jo id pehle se store me hai usko kabhi wapas na do — uspe purana
    // data (attacker ka set kiya hua) chipka hota hai; naya session banao.
    if (!Session::isValidId(id) || sessions_.count(id) != 0) return create();
    Session s(id);
    s.setLifetime(lifetime_);
    s.owner_ = this;
    auto result = sessions_.emplace(id, std::move(s));
    return result.first->second;
}

Session* SessionStore::find(const std::string& id)
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const auto it = sessions_.find(id);
    if (it == sessions_.end()) return nullptr;
    if (it->second.isExpired()) {
        sessions_.erase(it);
        return nullptr;
    }
    it->second.owner_ = this;              // regenerate() ke liye owner yaad rakho
    return &it->second;
}

const Session* SessionStore::find(const std::string& id) const
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    const auto it = sessions_.find(id);
    if (it == sessions_.end()) return nullptr;
    if (it->second.isExpired()) return nullptr;
    return &it->second;
}

bool SessionStore::exists(const std::string& id) const
{
    return find(id) != nullptr;
}

bool SessionStore::destroy(const std::string& id)
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return sessions_.erase(id) > 0;
}

bool SessionStore::save(const Session& session)
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!Session::isValidId(session.id())) return false;
    Session copy = session;
    copy.owner_ = this;
    sessions_[session.id()] = std::move(copy);
    return true;
}

bool SessionStore::rekey(const std::string& oldId, const Session& session)
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (!Session::isValidId(session.id())) return false;
    // pehle copy banao — oldId wali entry erase hone par `session` reference
    // (jo usi map node me rehta hai) invalid ho jata hai, isliye key bhi copy se lo.
    Session copy = session;
    copy.owner_ = this;
    const std::string newId = copy.id();
    if (!oldId.empty() && oldId != newId) {
        sessions_.erase(oldId);            // purana id poori tarah hatao
    }
    sessions_[newId] = std::move(copy);
    return true;
}

std::size_t SessionStore::count() const
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return sessions_.size();
}

std::size_t SessionStore::purgeExpired()
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::size_t removed = 0;
    for (auto it = sessions_.begin(); it != sessions_.end();) {
        if (it->second.isExpired()) {
            it = sessions_.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }
    return removed;
}

void SessionStore::clear()
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    sessions_.clear();
}

std::vector<std::string> SessionStore::ids() const
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::vector<std::string> out;
    out.reserve(sessions_.size());
    for (const auto& item : sessions_) out.push_back(item.first);
    return out;
}

int SessionStore::lifetime() const
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return lifetime_;
}

SessionStore& SessionStore::setLifetime(int seconds)
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    lifetime_ = seconds;
    return *this;
}

const std::string& SessionStore::cookieName() const
{
    return cookieName_;
}

SessionStore& SessionStore::setCookieName(const std::string& name)
{
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    cookieName_ = name;
    return *this;
}

Cookie SessionStore::cookieFor(const Session& session) const
{
    Cookie c(cookieName_, session.id());
    c.setPath("/").setHttpOnly(true).setSameSite(SameSite::Lax);
    return c;
}

} // namespace nova
