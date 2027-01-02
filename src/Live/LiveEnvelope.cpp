// ============================================================
//  nova::Live — snapshot / update envelope (pure, no sockets)
//
//  handleUpdate() ek component ka ek update request chalata hai aur
//  wire shape ka effects object deta hai. Koi HTTP/WebSocket yahan
//  nahi — transport agent bas in functions ko bulata hai.
// ============================================================

#include <nova/Live/LiveEnvelope.hpp>

#include <cstddef>
#include <exception>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Encoding/Base64.hpp>
#include <nova/Encoding/Html.hpp>
#include <nova/Live/Component.hpp>

namespace nova {
namespace Live {

namespace {

Json emptyEffects()
{
    Json effects = Json::object();
    effects["html"] = Json("");
    effects["dispatches"] = Json::array();
    effects["returns"] = Json::array();
    effects["redirect"] = Json();
    effects["errors"] = Json::object();
    return effects;
}

// "prop" -> ["msg", ...] map ko JSON object me badlo
Json errorsToJson(const std::map<std::string, std::vector<std::string>>& errors)
{
    Json out = Json::object();
    for (std::map<std::string, std::vector<std::string>>::const_iterator it = errors.begin();
         it != errors.end(); ++it) {
        Json list = Json::array();
        for (std::size_t i = 0; i < it->second.size(); ++i) list.pushBack(Json(it->second[i]));
        out[it->first] = list;
    }
    return out;
}

// fail hone par wahi shape jo doc me hai (+ "error" key wajah batati hai)
Json failedUpdate(const std::string& message, Json& outSnapshot, const Json& snapshotForOut)
{
    outSnapshot = snapshotForOut;
    Json effects = emptyEffects();
    Json errs = Json::object();
    errs["component"] = Json::array({Json(message)});
    effects["errors"] = errs;

    Json result = Json::object();
    result["ok"] = Json(false);
    result["error"] = Json(message);
    result["effects"] = effects;
    return result;
}

std::string safeString(const Json& object, const std::string& key, const std::string& fallback)
{
    if (!object.isObject()) return fallback;
    if (!object.contains(key)) return fallback;
    const Json value = object[key];
    if (!value.isString()) return fallback;
    return value.asString();
}

} // namespace

// ============================================================
//  Snapshot <-> base64
// ============================================================

std::string encodeSnapshot(const Json& snapshot)
{
    return Base64::encode(snapshot.dump());
}

Json decodeSnapshot(const std::string& base64)
{
    std::string text;
    if (!Base64::tryDecode(base64, text)) {
        throw LiveError("nova::Live: snapshot base64 galat hai");
    }
    Json snapshot;
    if (!Json::tryParse(text, snapshot)) {
        throw LiveError("nova::Live: snapshot base64 ke andar valid JSON nahi hai");
    }
    return snapshot;
}

// ============================================================
//  renderComponentHtml
// ============================================================

std::string renderComponentHtml(Component& component, Json* outSnapshot)
{
    // id pehli render par banti hai
    if (component.id().empty()) component.setId(generateComponentId());

    component.rendering();
    const std::string inner = component.render();
    component.rendered();

    const Json snapshot = component.snapshotJson();
    if (outSnapshot != nullptr) *outSnapshot = snapshot;

    const std::string encoded = Base64::encode(snapshot.dump());

    // wire:id / wire:snapshot / wire:name — attribute values escape ho kar
    std::string html;
    html.reserve(inner.size() + 160);
    html += "<div wire:id=\"";
    html += Html::escapeAttribute(component.id());
    html += "\" wire:snapshot=\"";
    html += Html::escapeAttribute(encoded);
    html += "\" wire:name=\"";
    html += Html::escapeAttribute(component.name());
    html += "\">";
    html += inner;
    html += "</div>";
    return html;
}

// ============================================================
//  handleUpdate — component instance ke saath
// ============================================================

Json handleUpdate(Component& component, const Json& snapshotJson, const Json& updates,
                  const Json& calls, Json& outSnapshot)
{
    Json effects = emptyEffects();
    Json result = Json::object();
    result["ok"] = Json(true);
    result["effects"] = effects;

    // ---- 1. snapshot verify + state load + hydrate() ----
    try {
        component.fromSnapshot(snapshotJson);
    } catch (const std::exception& e) {
        // tampered / galat snapshot — kuch apply nahi hota
        return failedUpdate(e.what(), outSnapshot, snapshotJson);
    }

    // ---- 2. property updates ----
    // (JSON object ke keys sorted order me aate hain — deterministic)
    if (updates.isObject()) {
        const std::vector<std::string> keys = updates.keys();
        for (std::size_t i = 0; i < keys.size(); ++i) {
            const std::string key = keys[i];
            const Json value = updates[key];
            // locked -> reject, validation fail -> reject (value lagti nahi)
            component.setFromClient(key, value);
        }
    }

    // ---- 3. actions, array ke order me ----
    Json returns = Json::array();
    if (calls.isArray()) {
        const std::vector<Json> list = calls.getArray();
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json& call = list[i];
            const std::string method = safeString(call, "method", "");
            if (method.empty()) {
                component.addComponentError("Call without a method name.");
                continue;
            }
            std::vector<Json> params;
            if (call.isObject() && call.contains("params") && call["params"].isArray()) {
                params = call["params"].getArray();
            }
            const ActionResult actionResult = component.callAction(method, params);
            if (actionResult.ok) returns.pushBack(actionResult.value);
        }
    }

    // ---- 4. dehydrate() — snapshot likhne se pehle aakhri mauka ----
    try {
        component.dehydrate();
    } catch (const std::exception& e) {
        component.addComponentError(std::string("dehydrate() me exception: ") + e.what());
    } catch (...) {
        component.addComponentError("dehydrate() me exception: unknown");
    }

    // ---- 5. render + naya snapshot ----
    Json newSnapshot;
    std::string html;
    try {
        html = renderComponentHtml(component, &newSnapshot);
    } catch (const std::exception& e) {
        component.addComponentError(std::string("render() me exception: ") + e.what());
        newSnapshot = component.snapshotJson();
        html = "";
    } catch (...) {
        component.addComponentError("render() me exception: unknown");
        newSnapshot = component.snapshotJson();
        html = "";
    }
    outSnapshot = newSnapshot;

    effects["html"] = Json(html);
    effects["dispatches"] = Json(component.dispatchedEvents());
    effects["returns"] = returns;
    effects["redirect"] = component.redirectUrl().empty() ? Json() : Json(component.redirectUrl());
    effects["errors"] = errorsToJson(component.errors());

    result["ok"] = Json(true);
    result["effects"] = effects;
    return result;
}

// ============================================================
//  handleUpdate — registry se component banao
// ============================================================

Json handleUpdate(const Json& snapshotJson, const Json& updates, const Json& calls,
                  Json& outSnapshot, const LiveRegistry* registry)
{
    const LiveRegistry& reg = registry != nullptr ? *registry : LiveRegistry::instance();
    std::string name;
    if (snapshotJson.isObject() && snapshotJson.contains("memo") &&
        snapshotJson["memo"].isObject()) {
        name = safeString(snapshotJson["memo"], "name", "");
    }
    if (name.empty()) {
        return failedUpdate("nova::Live: snapshot ke memo.name se component nahi ban sakta",
                            outSnapshot, snapshotJson);
    }

    std::shared_ptr<Component> component = reg.create(name);
    if (!component) {
        return failedUpdate("nova::Live: component [" + name + "] registry me nahi hai",
                            outSnapshot, snapshotJson);
    }
    return handleUpdate(*component, snapshotJson, updates, calls, outSnapshot);
}

// ============================================================
//  handleComponentRequest — wire ka ek "components[i]" element
// ============================================================

Json handleComponentRequest(const Json& componentEntry, const LiveRegistry* registry)
{
    const LiveRegistry& reg = registry != nullptr ? *registry : LiveRegistry::instance();

    Json response = Json::object();
    const std::string incomingSnapshot =
        safeString(componentEntry, "snapshot", std::string());
    response["snapshot"] = Json(incomingSnapshot);
    response["effects"] = emptyEffects();

    if (incomingSnapshot.empty()) {
        Json effects = emptyEffects();
        Json errs = Json::object();
        errs["component"] = Json::array({Json(std::string("Request me snapshot nahi mila."))});
        effects["errors"] = errs;
        response["effects"] = effects;
        return response;
    }

    Json snapshotJson;
    try {
        snapshotJson = decodeSnapshot(incomingSnapshot);
    } catch (const std::exception& e) {
        Json effects = emptyEffects();
        Json errs = Json::object();
        errs["component"] = Json::array({Json(std::string(e.what()))});
        effects["errors"] = errs;
        response["effects"] = effects;
        return response;
    }

    const std::string name =
        snapshotJson.isObject() && snapshotJson.contains("memo") && snapshotJson["memo"].isObject()
            ? safeString(snapshotJson["memo"], "name", std::string())
            : std::string();

    std::shared_ptr<Component> component = name.empty() ? nullptr : reg.create(name);
    if (!component) {
        Json effects = emptyEffects();
        Json errs = Json::object();
        errs["component"] =
            Json::array({Json("Component [" + name + "] registry me nahi hai.")});
        effects["errors"] = errs;
        response["effects"] = effects;
        return response;
    }

    const Json updates = componentEntry.isObject() && componentEntry.contains("updates")
                             ? componentEntry["updates"]
                             : Json::object();
    const Json calls = componentEntry.isObject() && componentEntry.contains("calls")
                           ? componentEntry["calls"]
                           : Json::array();

    Json newSnapshot;
    const Json result = handleUpdate(*component, snapshotJson, updates, calls, newSnapshot);

    response["effects"] = result["effects"];
    if (result["ok"].isBoolean() && result["ok"].toBool()) {
        response["snapshot"] = Json(encodeSnapshot(newSnapshot));
    }
    return response;
}

} // namespace Live
} // namespace nova
