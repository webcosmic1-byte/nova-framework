#pragma once

// ============================================================
//  nova::Live — snapshot / update envelope helpers (pure, no sockets)
//
//  Transport agent (HTTP / WebSocket) sirf ye 3 function bulata hai:
//
//    std::string html = nova::Live::renderComponentHtml(*component);
//    Json snapshot    = nova::Live::decodeSnapshot(base64FromClient);
//    Json result      = nova::Live::handleUpdate(snapshot, updates, calls, newSnapshot);
//
//  Wire shape (sab agents isi par agree karte hain):
//
//    Component root element (HTML):
//      <div wire:id="<id>" wire:snapshot="<base64>" wire:name="<name>">...render()...</div>
//
//    Snapshot JSON:
//      {"data": {..props..},
//       "memo": {"id": "...", "name": "...", "path": "/", "method": "GET",
//                "checksum": "<hex hmac>"[, "children": {"childId": {snapshot}}]}}
//
//    Update request body:
//      {"_token": "<csrf>",
//       "components": [{"snapshot": "<base64>",
//                       "updates": {"prop": value},
//                       "calls": [{"method": "increment", "params": []}]}]}
//
//    Update response body:
//      {"components": [{"snapshot": "<base64 new>",
//                       "effects": {"html": "<full new HTML>",
//                                   "dispatches": [{"name": "...", "params": {}}],
//                                   "returns": [...],
//                                   "redirect": null,
//                                   "errors": {"prop": ["msg"]}}}]}
//
//  base64: standard alphabet (RFC 4648 section 4), '+' '/' aur '=' padding
//  ke saath — yani nova::Base64::encode() ka seedha output.
// ============================================================

#include <string>
#include <vector>

#include <nova/Json/Json.hpp>
#include <nova/Live/Component.hpp>
#include <nova/Live/LiveRegistry.hpp>

namespace nova {
namespace Live {

// ------------------------------------------------------------
//  Snapshot <-> base64 (wire par snapshot text hi jaata hai)
// ------------------------------------------------------------

// Json snapshot -> base64 string (standard, padded).
std::string encodeSnapshot(const Json& snapshot);

// base64 -> Json snapshot. galat base64 / galat JSON par LiveError throw.
Json decodeSnapshot(const std::string& base64);

// ------------------------------------------------------------
//  renderComponentHtml()
//
//  component.rendering() -> component.render() -> component.rendered(),
//  phir snapshot (id khaali ho to pehle generate ho jaati hai) aur wrapper:
//
//      <div wire:id=".." wire:snapshot="<base64>" wire:name=".."> ... </div>
//
//  outSnapshot (optional) me wahi snapshot Json mil jaata hai jo HTML ke
//  wire:snapshot attribute me gaya — dono ek jaisa rehta hai.
// ------------------------------------------------------------
std::string renderComponentHtml(Component& component, Json* outSnapshot = nullptr);

// ------------------------------------------------------------
//  handleUpdate() — ek component ka ek update request
//
//  snapshotJson : decoded snapshot (Json, base64 nahi)
//  updates      : {"prop": value, ...}      (khaali object chalega)
//  calls        : [{"method": "x", "params": [...]}, ...]  (khaali array chalega)
//  outSnapshot  : (out) naya snapshot Json (base64 karna transport ka kaam)
//
//  Kya hota hai (isi order me):
//    1. fromSnapshot() — checksum verify + props load + hydrate()
//       (tampered snapshot -> ok:false, error, kuch apply nahi hota)
//    2. updates — har property: locked check -> validation -> updating() ->
//       assign -> computed cache saaf -> updated()
//       (locked ya invalid change apply NAHI hota, error bag me message)
//    3. calls — actions, array ke order me. return value -> returns[],
//       unknown action / exception -> error bag (crash nahi)
//    4. dehydrate()
//    5. renderComponentHtml() -> effects.html (naya snapshot HTML me bhi)
//
//  Return (EXACTLY ye shape):
//    {"ok": true,
//     "effects": {"html": "<string>",
//                 "dispatches": [{"name": "...", "params": {}}],
//                 "returns": [<action ka return value>, ...],
//                 "redirect": null | "<url>",
//                 "errors": {"prop": ["msg"], ...}}}
//
//  fail hone par (checksum galat / component unknown / shape galat):
//    {"ok": false, "error": "<wajah>",
//     "effects": {"html": "", "dispatches": [], "returns": [],
//                 "redirect": null, "errors": {"component": ["<wajah>"]}}}
//
//  NOTE: ok:true hone par bhi effects.errors khaali na ho sakta hai —
//  validation fail ek handled case hai (Livewire jaisa), request fail nahi.
// ------------------------------------------------------------
Json handleUpdate(Component& component, const Json& snapshotJson, const Json& updates,
                  const Json& calls, Json& outSnapshot);

// 4-arg version: memo.name se component banata hai — registry nullptr ho
// to LiveRegistry::instance(), warna di gayi registry (registry me naam
// nahi mila -> ok:false).
Json handleUpdate(const Json& snapshotJson, const Json& updates, const Json& calls,
                  Json& outSnapshot, const LiveRegistry* registry = nullptr);

// ------------------------------------------------------------
//  handleComponentRequest() — update request ke ek "components[i]" element
//  se seedha response element bana deta hai:
//
//      in : {"snapshot": "<base64>", "updates": {..}, "calls": [..]}
//      out: {"snapshot": "<base64 new>", "effects": {..}}   <- wire shape
//
//  registry nullptr ho to LiveRegistry::instance() use hoti hai.
//  Checksum galat / component unknown ho to bhi yehi shape milti hai:
//  snapshot = jo aaya wahi, effects.errors.component = ["<wajah>"].
// ------------------------------------------------------------
Json handleComponentRequest(const Json& componentEntry, const LiveRegistry* registry = nullptr);

} // namespace Live
} // namespace nova
