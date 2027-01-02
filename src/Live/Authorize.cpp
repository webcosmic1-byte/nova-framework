// ============================================================
//  src/Live/Authorize.cpp — gate registry + deny side table
// ============================================================

#include <nova/Live/Authorize.hpp>

#include <map>
#include <mutex>

namespace nova {
namespace Live {

namespace {

std::mutex& gateLock()
{
    static std::mutex lock;
    return lock;
}

std::map<std::string, Authorize::Gate>& gates()
{
    static std::map<std::string, Authorize::Gate> registry;
    return registry;
}

// component id -> denial message
std::map<std::string, std::string>& denials()
{
    static std::map<std::string, std::string> table;
    return table;
}

} // namespace

// ============================================================
//  registry
// ============================================================

void Authorize::add(const std::string& name, Gate gate)
{
    if (name.empty() || !gate) return;
    std::lock_guard<std::mutex> guard(gateLock());
    gates()[name] = std::move(gate);
}

bool Authorize::has(const std::string& name)
{
    std::lock_guard<std::mutex> guard(gateLock());
    return gates().find(name) != gates().end();
}

bool Authorize::allows(const std::string& name, const Json& context)
{
    Gate gate;
    {
        std::lock_guard<std::mutex> guard(gateLock());
        const auto it = gates().find(name);
        if (it == gates().end()) return false;   // default deny
        gate = it->second;
    }
    try {
        return gate(context);
    } catch (...) {
        // gate ne exception phenka -> ijaazat nahi
        return false;
    }
}

bool Authorize::denies(const std::string& name, const Json& context)
{
    return !allows(name, context);
}

std::vector<std::string> Authorize::names()
{
    std::lock_guard<std::mutex> guard(gateLock());
    std::vector<std::string> out;
    out.reserve(gates().size());
    for (const auto& kv : gates()) out.push_back(kv.first);
    return out;
}

void Authorize::remove(const std::string& name)
{
    std::lock_guard<std::mutex> guard(gateLock());
    gates().erase(name);
}

void Authorize::clear()
{
    std::lock_guard<std::mutex> guard(gateLock());
    gates().clear();
}

// ============================================================
//  403 payload
// ============================================================

Json Authorize::forbidden(const std::string& message)
{
    Json out = Json::object();
    out["ok"] = false;
    out["status"] = forbiddenStatus();
    out["error"] = "Forbidden";
    out["message"] = message;
    Json errors = Json::object();
    Json list = Json::array();
    list.pushBack(message);
    errors["authorization"] = list;
    out["errors"] = errors;
    return out;
}

void Authorize::applyForbidden(Json& effects, const std::string& message)
{
    if (!effects.isObject()) effects = Json::object();
    const std::string text = message.empty() ? std::string("Ye kaam aapke liye allowed nahi hai.")
                                             : message;
    effects["status"] = forbiddenStatus();
    effects["error"] = "Forbidden";
    effects["message"] = text;
    effects[forbiddenKey()] = true;
    Json errors = Json::object();
    Json list = Json::array();
    list.pushBack(text);
    errors["authorization"] = list;
    effects["errors"] = errors;
    effects["html"] = "";
    Json returns = Json::array();
    returns.pushBack(forbidden(text));
    effects["returns"] = returns;
}

bool Authorize::isForbidden(const Json& effects)
{
    if (!effects.isObject()) return false;
    if (effects.contains("forbidden") && effects["forbidden"].isBoolean() &&
        effects["forbidden"].toBool()) {
        return true;
    }
    if (effects.contains("status") && effects["status"].isNumber() &&
        effects["status"].toInt() == forbiddenStatus()) {
        return true;
    }
    // component ne action me forbidden() return kiya ho
    if (effects.contains("returns") && effects["returns"].isArray()) {
        for (const Json& value : effects["returns"].getArray()) {
            if (value.isObject() && value.contains("status") && value["status"].isNumber() &&
                value["status"].toInt() == forbiddenStatus()) {
                return true;
            }
        }
    }
    return false;
}

// ============================================================
//  component-side helpers
// ============================================================

bool authorize(Component& component, const std::string& gate, const Json& context)
{
    (void)component;
    return Authorize::allows(gate, context);
}

void deny(Component& component, const std::string& message)
{
    std::lock_guard<std::mutex> guard(gateLock());
    denials()[component.id()] = message.empty() ? std::string("Ye kaam allowed nahi hai.") : message;
}

bool denied(const Component& component)
{
    std::lock_guard<std::mutex> guard(gateLock());
    return denials().find(component.id()) != denials().end();
}

std::string denialMessage(const Component& component)
{
    std::lock_guard<std::mutex> guard(gateLock());
    const auto it = denials().find(component.id());
    return it == denials().end() ? std::string() : it->second;
}

void clearDenial(Component& component)
{
    std::lock_guard<std::mutex> guard(gateLock());
    denials().erase(component.id());
}

bool canSee(Component& component)
{
    const std::string specific = "see:" + component.name();
    if (Authorize::has(specific)) return Authorize::allows(specific, Json());
    if (Authorize::has("see")) return Authorize::allows("see", Json());
    return false;   // default deny
}

} // namespace Live
} // namespace nova
