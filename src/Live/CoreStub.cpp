// ============================================================
//  src/Live/CoreStub.cpp — fallback core ka implementation
//
//  Sirf tab compile hota hai jab asli core header maujood na ho
//  (CoreCompat.hpp NOVA_LIVE_EXTRAS_HAVE_CORE 0 deta hai). Core aa
//  jane par ye poori file khaali compile hoti hai -> duplicate
//  symbol ka sawaal hi nahi.
// ============================================================

#include <nova/Live/CoreCompat.hpp>

#if !NOVA_LIVE_EXTRAS_HAVE_CORE

#include <nova/Api/Api.hpp>
#include <nova/Random.hpp>

#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <typeinfo>

namespace nova {
namespace Live {

namespace {

// FNV-1a — stub ka checksum (asli core apna checksum khud banata hai)
std::string fnvHex(const std::string& text)
{
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char ch : text) {
        hash ^= static_cast<std::uint64_t>(ch);
        hash *= 1099511628211ULL;
    }
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%016llx", static_cast<unsigned long long>(hash));
    return std::string(buffer);
}

} // namespace

std::string generateComponentId()
{
    return "c-" + nova::Random::shared().hex(6);
}

Component::Component() = default;
Component::~Component() = default;

// ---- properties ----

void Component::declareProperty(const std::string& name, const Json& defaultValue)
{
    props_[name] = defaultValue;
}

bool Component::has(const std::string& name) const
{
    return props_.find(name) != props_.end();
}

Json Component::get(const std::string& name) const
{
    const auto it = props_.find(name);
    return it == props_.end() ? Json() : it->second;
}

void Component::set(const std::string& name, const Json& value)
{
    props_[name] = value;
}

std::vector<std::string> Component::propertyNames() const
{
    std::vector<std::string> names;
    names.reserve(props_.size());
    for (const auto& kv : props_) names.push_back(kv.first);
    return names;
}

// ---- actions / events ----

void Component::registerAction(const std::string& name, ActionFn fn)
{
    actions_[name] = std::move(fn);
}

void Component::computed(const std::string& name, ComputedFn fn)
{
    computed_[name] = std::move(fn);
}

Json Component::computedValue(const std::string& name) const
{
    const auto it = computed_.find(name);
    if (it == computed_.end()) return Json();
    return it->second();
}

void Component::dispatch(const std::string& event, const Json& payload)
{
    Json entry = Json::object();
    entry["event"] = event;
    entry["payload"] = payload;
    dispatches_.push_back(entry);
}

void Component::listen(const std::string& event, const std::string& action)
{
    listeners_[event] = action;
}

bool Component::hasAction(const std::string& name) const
{
    return actions_.find(name) != actions_.end();
}

Json Component::runAction(const std::string& name, const std::vector<Json>& params)
{
    const auto it = actions_.find(name);
    if (it == actions_.end()) throw std::runtime_error("nova::Live: action nahi mila: " + name);
    return it->second(params);
}

std::vector<Json> Component::takeDispatches()
{
    std::vector<Json> out = dispatches_;
    dispatches_.clear();
    return out;
}

// ---- validation ----

void Component::rules(const std::map<std::string, std::string>& rules)
{
    rules_ = rules;
}

bool Component::validate()
{
    Json data = Json::object();
    for (const auto& kv : props_) data[kv.first] = kv.second;

    nova::Api::Validator validator = nova::Api::Validator::make(data, rules_);
    errors_.clear();
    if (validator.passes()) return true;
    errors_ = validator.errors();
    return false;
}

bool Component::validateOnly(const std::vector<std::string>& fields)
{
    std::map<std::string, std::string> subset;
    for (const std::string& field : fields) {
        const auto it = rules_.find(field);
        if (it != rules_.end()) subset[field] = it->second;
    }
    Json data = Json::object();
    for (const auto& kv : props_) data[kv.first] = kv.second;

    nova::Api::Validator validator = nova::Api::Validator::make(data, subset);
    errors_.clear();
    if (validator.passes()) return true;
    errors_ = validator.errors();
    return false;
}

void Component::resetValidation()
{
    errors_.clear();
}

Json Component::errors() const
{
    Json out = Json::object();
    for (const auto& kv : errors_) {
        Json list = Json::array();
        for (const std::string& message : kv.second) list.pushBack(message);
        out[kv.first] = list;
    }
    return out;
}

void Component::setMessages(const std::string& field, const std::vector<std::string>& messages)
{
    errors_[field] = messages;
}

void Component::setMessages(const std::map<std::string, std::vector<std::string>>& messages)
{
    for (const auto& kv : messages) errors_[kv.first] = kv.second;
}

// ---- redirect ----

void Component::redirect(const std::string& url)
{
    redirectTo_ = url;
    redirected_ = true;
}

const std::string& Component::redirectTo() const
{
    return redirectTo_;
}

// ---- hooks ----

void Component::updating(const std::string&, const Json&) {}
void Component::updated(const std::string&, const Json&) {}

// ---- identity / snapshot ----

const std::string& Component::id() const
{
    if (id_.empty()) id_ = generateComponentId();
    return id_;
}

const std::string& Component::name() const
{
    if (name_.empty()) name_ = std::string(typeid(*this).name());
    return name_;
}

std::string Component::checksumOf(const Json& data) const
{
    return fnvHex(name() + "|" + data.dump() + "|" + id());
}

Json Component::snapshotJson() const
{
    Json data = Json::object();
    for (const auto& kv : props_) data[kv.first] = kv.second;

    Json memo = Json::object();
    memo["id"] = id();
    memo["name"] = name();
    memo["path"] = path_;
    memo["method"] = method_;
    memo["checksum"] = checksumOf(data);

    Json snapshot = Json::object();
    snapshot["data"] = data;
    snapshot["memo"] = memo;
    return snapshot;
}

void Component::loadData(const Json& snapshot)
{
    if (!snapshot.isObject()) return;

    if (snapshot.contains("memo") && snapshot["memo"].isObject()) {
        const Json memo = snapshot["memo"];
        if (memo.contains("id") && memo["id"].isString()) id_ = memo["id"].asString();
        if (memo.contains("path") && memo["path"].isString()) path_ = memo["path"].asString();
        if (memo.contains("method") && memo["method"].isString()) method_ = memo["method"].asString();
    }
    if (snapshot.contains("data") && snapshot["data"].isObject()) {
        for (const auto& kv : snapshot["data"].getObject()) props_[kv.first] = kv.second;
    }
}

void Component::addChild(const std::string& childId, const Json& snapshot)
{
    children_[childId] = snapshot;
}

// ============================================================
//  LiveRegistry
// ============================================================

LiveRegistry& LiveRegistry::instance()
{
    static LiveRegistry registry;
    return registry;
}

void LiveRegistry::add(const std::string& name, Factory factory)
{
    factories_[name] = std::move(factory);
}

std::unique_ptr<Component> LiveRegistry::create(const std::string& name)
{
    const auto it = factories_.find(name);
    if (it == factories_.end()) return nullptr;
    return it->second();
}

bool LiveRegistry::has(const std::string& name) const
{
    return factories_.find(name) != factories_.end();
}

std::vector<std::string> LiveRegistry::names() const
{
    std::vector<std::string> out;
    out.reserve(factories_.size());
    for (const auto& kv : factories_) out.push_back(kv.first);
    return out;
}

void LiveRegistry::clear()
{
    factories_.clear();
}

// ============================================================
//  renderComponentHtml
// ============================================================

std::string renderComponentHtml(Component& component)
{
    const std::string html = component.render();
    if (!html.empty()) return html;
    return "<div class=\"live-component\">" + component.name() + "</div>";
}

// ============================================================
//  handleUpdate — snapshot + updates + calls -> effects
// ============================================================

Json handleUpdate(const Json& snapshotJson, const Json& updates, const Json& calls,
                  Json& outSnapshot)
{
    std::string name;
    if (snapshotJson.isObject() && snapshotJson.contains("memo") &&
        snapshotJson["memo"].isObject() && snapshotJson["memo"].contains("name") &&
        snapshotJson["memo"]["name"].isString()) {
        name = snapshotJson["memo"]["name"].asString();
    }

    std::unique_ptr<Component> component = LiveRegistry::instance().create(name);
    if (!component) throw std::runtime_error("nova::Live: component registry me nahi mila: " + name);

    component->loadData(snapshotJson);
    component->hydrate();

    // ---- property updates ----
    if (updates.isObject()) {
        for (const auto& kv : updates.getObject()) {
            component->updating(kv.first, kv.second);
            component->set(kv.first, kv.second);
            component->updated(kv.first, kv.second);
        }
    }

    // ---- action calls ----
    Json returns = Json::array();
    if (calls.isArray()) {
        for (const Json& call : calls.getArray()) {
            std::string method;
            if (call.isObject() && call.contains("method") && call["method"].isString()) {
                method = call["method"].asString();
            }
            std::vector<Json> params;
            if (call.isObject() && call.contains("params") && call["params"].isArray()) {
                params = call["params"].getArray();
            }
            returns.pushBack(component->runAction(method, params));
        }
    }

    // ---- dispatches (+ ek baar listen wale actions) ----
    Json dispatches = Json::array();
    std::vector<Json> fired = component->takeDispatches();
    for (const Json& entry : fired) dispatches.pushBack(entry);

    for (const Json& entry : fired) {
        if (!entry.isObject() || !entry.contains("event")) continue;
        const std::string event = entry["event"].asString();
        const auto it = component->listeners().find(event);
        if (it == component->listeners().end()) continue;
        if (!component->hasAction(it->second)) continue;
        component->runAction(it->second, std::vector<Json>{entry.contains("payload")
                                                               ? entry["payload"]
                                                               : Json()});
    }
    for (const Json& entry : component->takeDispatches()) dispatches.pushBack(entry);

    component->dehydrate();

    Json effects = Json::object();
    effects["html"] = renderComponentHtml(*component);
    effects["dispatches"] = dispatches;
    effects["returns"] = returns;
    effects["errors"] = component->errors();
    effects["redirect"] = component->redirected() ? Json(component->redirectTo()) : Json();

    outSnapshot = component->snapshotJson();
    return effects;
}

} // namespace Live
} // namespace nova

#endif // !NOVA_LIVE_EXTRAS_HAVE_CORE
