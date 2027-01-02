#pragma once

// ============================================================
//  nova::Live::Authorize — gates (named bool checks) + 403 effect
//
//  App boot me gates register karo:
//      nova::Live::Authorize::add("can-edit", [](const nova::Json& ctx) {
//          return currentUser().id == ctx["owner_id"].toLong();
//      });
//
//  Component me:
//      addAction("delete", [this](const std::vector<nova::Json>&) {
//          if (!nova::Live::authorize(*this, "can-delete", get("post"))) {
//              return nova::Live::Authorize::forbidden("Ye post aap delete nahi kar sakte.");
//          }
//          ...
//      });
//
//      // "ye component dikhega ya nahi"
//      void mount() override {
//          if (!nova::Live::canSee(*this)) nova::Live::deny(*this, "Dikhane ki ijaazat nahi");
//      }
//
//  forbidden() ka JSON effects ke "returns" me chala jaata hai aur
//  LiveTest::assertForbidden() usko pakad leta hai.
//  (Core ka handleUpdate authorize ke baare me kuch nahi jaanta — isliye
//   check component ke andar hota hai, aur effect bhi wahi se banta hai.)
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Live/CoreCompat.hpp>

#include <functional>
#include <string>
#include <vector>

namespace nova {
namespace Live {

class Authorize {
public:
    using Gate = std::function<bool(const Json& context)>;

    // ---- registry ----
    static void add(const std::string& name, Gate gate);
    static bool has(const std::string& name);
    static bool allows(const std::string& name, const Json& context = Json());
    static bool denies(const std::string& name, const Json& context = Json());
    static std::vector<std::string> names();
    static void remove(const std::string& name);
    static void clear();

    // ---- 403 payload ----
    // {"ok":false,"status":403,"error":"Forbidden","message":"..."}
    static Json forbidden(const std::string& message = "Ye kaam aapke liye allowed nahi hai.");
    static const char* forbiddenKey() { return "forbidden"; }
    static int forbiddenStatus() { return 403; }

    // effects me seedha 403 lagao (transport response banate waqt)
    static void applyForbidden(Json& effects, const std::string& message = "");
    static bool isForbidden(const Json& effects);
};

// ============================================================
//  component-side helpers
// ============================================================

// gate nahi mila -> false (default deny)
bool authorize(Component& component, const std::string& gate, const Json& context = Json());

// component ko "dikhaya nahi jayega" mark karo
void deny(Component& component, const std::string& message = "");
bool denied(const Component& component);
std::string denialMessage(const Component& component);
void clearDenial(Component& component);

// "see:<component name>" gate, warna "see" gate. Dono na hon -> false.
bool canSee(Component& component);

} // namespace Live
} // namespace nova
