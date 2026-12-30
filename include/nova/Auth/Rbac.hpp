#pragma once

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>

namespace nova {

// ============================================================
//  nova::Rbac — roles, permissions, policies/gates (Laravel Gate jaisa)
//
//  Default = DENY. Kuch bhi allow nahi hota jab tak role/permission ya
//  gate explicitly allow na kare.
//
//  Usage:
//      nova::Rbac rbac;
//      rbac.addRole("admin").addRole("editor").addRole("user")
//          .addPermission("post.edit").addPermission("post.delete")
//          .grant("editor", "post.edit")
//          .grant("user", "post.view")
//          .inherit("editor", "user")            // editor ko user ke saare rights
//          .gate("post.edit", [](const RbacUser& u, const std::string&,
//                                const std::map<std::string, std::string>& args) {
//              return u.id == args.at("owner_id");   // apni post hi edit karo
//          });
//
//      nova::RbacUser u{"42", {"editor"}, {}};
//      rbac.can(u, "post.edit");        // true
//      rbac.can(u, "post.delete");      // false (deny by default)
//
//  can() ka order:
//      1. deny gate bhi true -> DENY (sabse pehle, sabse upar)
//      2. role (inheritance ke saath) me permission hai -> ALLOW
//      3. allow gate true -> ALLOW
//      4. warna -> DENY
// ============================================================

struct RbacUser {
    std::string id;
    std::vector<std::string> roles;
    std::map<std::string, std::string> attributes;

    RbacUser() = default;
    RbacUser(const std::string& userId, const std::vector<std::string>& roleList = {},
             const std::map<std::string, std::string>& attrs = {})
        : id(userId), roles(roleList), attributes(attrs)
    {
    }
};

// ability = "post.edit", args = request se aaye extra values (owner_id etc.)
using GateCallback =
        std::function<bool(const RbacUser& user, const std::string& ability,
                           const std::map<std::string, std::string>& args)>;

class Rbac {
public:
    Rbac() = default;

    // ---- definition ----
    Rbac& addRole(const std::string& role);
    Rbac& addPermission(const std::string& permission);
    Rbac& grant(const std::string& role, const std::string& permission);   // role ko permission
    Rbac& revoke(const std::string& role, const std::string& permission);
    Rbac& inherit(const std::string& role, const std::string& parent);     // role -> parent
    Rbac& assignRole(const std::string& userId, const std::string& role);

    // ---- gates (policies) ----
    Rbac& gate(const std::string& ability, GateCallback callback);        // allow callback
    Rbac& denyGate(const std::string& ability, GateCallback callback);    // deny callback (sabse upar)
    Rbac& gateAny(const GateCallback& callback);                          // har ability ke liye
    Rbac& denyAny(const GateCallback& callback);
    Rbac& before(const GateCallback& callback);                           // superadmin: true = allow

    // ---- checking ----
    bool can(const RbacUser& user, const std::string& ability,
             const std::map<std::string, std::string>& args = {}) const;
    bool cannot(const RbacUser& user, const std::string& ability,
                const std::map<std::string, std::string>& args = {}) const;
    bool canAny(const RbacUser& user, const std::vector<std::string>& abilities) const;
    bool canAll(const RbacUser& user, const std::vector<std::string>& abilities) const;

    bool hasRole(const RbacUser& user, const std::string& role) const;
    bool hasPermission(const RbacUser& user, const std::string& permission) const;
    std::set<std::string> rolesOf(const RbacUser& user) const;            // inheritance ke saath
    std::set<std::string> permissionsOf(const RbacUser& user) const;      // roles -> permissions

    bool hasRole(const std::string& role) const;
    bool hasPermission(const std::string& permission) const;
    std::vector<std::string> roles() const;
    std::vector<std::string> permissions() const;
    std::vector<std::string> userRoles(const std::string& userId) const;

    // ---- middleware ----
    // logged-in user (nova::SessionAuth se) ko ability chahiye, warna 403 JSON
    RouteMiddleware authorize(const std::string& ability) const;
    // request ke attribute "auth.user_id" se user banao
    RbacUser userFromRequest(const Http::Request& req) const;

private:
    std::vector<std::string> expandRoles(const std::vector<std::string>& roles) const;
    void expandRole(const std::string& role, std::set<std::string>& seen) const;

    std::vector<std::string> roleNames_;
    std::vector<std::string> permissionNames_;
    std::map<std::string, std::set<std::string>> rolePermissions_;
    std::map<std::string, std::set<std::string>> roleParents_;
    std::map<std::string, std::vector<std::string>> userRoles_;

    std::map<std::string, std::vector<GateCallback>> gates_;
    std::map<std::string, std::vector<GateCallback>> denyGates_;
    std::vector<GateCallback> gatesAny_;
    std::vector<GateCallback> denyAny_;
    std::vector<GateCallback> before_;
};

} // namespace nova
