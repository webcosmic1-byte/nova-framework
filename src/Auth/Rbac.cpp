#include <nova/Auth/Rbac.hpp>

#include <nova/Json/Json.hpp>

namespace nova {

Rbac& Rbac::addRole(const std::string& role)
{
    if (!role.empty() && !hasRole(role)) {
        roleNames_.push_back(role);
    }
    return *this;
}

Rbac& Rbac::addPermission(const std::string& permission)
{
    if (!permission.empty() && !hasPermission(permission)) {
        permissionNames_.push_back(permission);
    }
    return *this;
}

Rbac& Rbac::grant(const std::string& role, const std::string& permission)
{
    addRole(role);
    addPermission(permission);
    rolePermissions_[role].insert(permission);
    return *this;
}

Rbac& Rbac::revoke(const std::string& role, const std::string& permission)
{
    auto it = rolePermissions_.find(role);
    if (it != rolePermissions_.end()) {
        it->second.erase(permission);
    }
    return *this;
}

Rbac& Rbac::inherit(const std::string& role, const std::string& parent)
{
    addRole(role);
    addRole(parent);
    if (role != parent) {
        roleParents_[role].insert(parent);
    }
    return *this;
}

Rbac& Rbac::assignRole(const std::string& userId, const std::string& role)
{
    addRole(role);
    userRoles_[userId].push_back(role);
    return *this;
}

Rbac& Rbac::gate(const std::string& ability, GateCallback callback)
{
    if (callback) {
        gates_[ability].push_back(std::move(callback));
    }
    return *this;
}

Rbac& Rbac::denyGate(const std::string& ability, GateCallback callback)
{
    if (callback) {
        denyGates_[ability].push_back(std::move(callback));
    }
    return *this;
}

Rbac& Rbac::gateAny(const GateCallback& callback)
{
    if (callback) {
        gatesAny_.push_back(callback);
    }
    return *this;
}

Rbac& Rbac::denyAny(const GateCallback& callback)
{
    if (callback) {
        denyAny_.push_back(callback);
    }
    return *this;
}

Rbac& Rbac::before(const GateCallback& callback)
{
    if (callback) {
        before_.push_back(callback);
    }
    return *this;
}

void Rbac::expandRole(const std::string& role, std::set<std::string>& seen) const
{
    if (role.empty() || seen.count(role) > 0) {
        return;
    }
    seen.insert(role);
    auto it = roleParents_.find(role);
    if (it == roleParents_.end()) {
        return;
    }
    for (const std::string& parent : it->second) {
        expandRole(parent, seen);
    }
}

std::vector<std::string> Rbac::expandRoles(const std::vector<std::string>& roles) const
{
    std::set<std::string> seen;
    for (const std::string& role : roles) {
        expandRole(role, seen);
    }
    return std::vector<std::string>(seen.begin(), seen.end());
}

std::set<std::string> Rbac::rolesOf(const RbacUser& user) const
{
    std::vector<std::string> all = user.roles;
    auto it = userRoles_.find(user.id);
    if (it != userRoles_.end()) {
        all.insert(all.end(), it->second.begin(), it->second.end());
    }
    std::vector<std::string> expanded = expandRoles(all);
    return std::set<std::string>(expanded.begin(), expanded.end());
}

std::set<std::string> Rbac::permissionsOf(const RbacUser& user) const
{
    std::set<std::string> out;
    for (const std::string& role : rolesOf(user)) {
        auto it = rolePermissions_.find(role);
        if (it != rolePermissions_.end()) {
            out.insert(it->second.begin(), it->second.end());
        }
    }
    return out;
}

bool Rbac::hasRole(const RbacUser& user, const std::string& role) const
{
    return rolesOf(user).count(role) > 0;
}

bool Rbac::hasPermission(const RbacUser& user, const std::string& permission) const
{
    return permissionsOf(user).count(permission) > 0;
}

bool Rbac::can(const RbacUser& user, const std::string& ability,
               const std::map<std::string, std::string>& args) const
{
    if (ability.empty()) {
        return false;
    }

    // 1. deny callbacks sabse upar
    for (const GateCallback& cb : denyAny_) {
        if (cb(user, ability, args)) {
            return false;
        }
    }
    auto denyIt = denyGates_.find(ability);
    if (denyIt != denyGates_.end()) {
        for (const GateCallback& cb : denyIt->second) {
            if (cb(user, ability, args)) {
                return false;
            }
        }
    }

    // 2. superadmin / before callback: true = allow
    for (const GateCallback& cb : before_) {
        if (cb(user, ability, args)) {
            return true;
        }
    }

    // 3. role -> permission (inheritance ke saath)
    if (hasPermission(user, ability)) {
        return true;
    }

    // 4. allow gates
    auto gateIt = gates_.find(ability);
    if (gateIt != gates_.end()) {
        for (const GateCallback& cb : gateIt->second) {
            if (cb(user, ability, args)) {
                return true;
            }
        }
    }
    for (const GateCallback& cb : gatesAny_) {
        if (cb(user, ability, args)) {
            return true;
        }
    }

    // 5. deny by default
    return false;
}

bool Rbac::cannot(const RbacUser& user, const std::string& ability,
                  const std::map<std::string, std::string>& args) const
{
    return !can(user, ability, args);
}

bool Rbac::canAny(const RbacUser& user, const std::vector<std::string>& abilities) const
{
    for (const std::string& ability : abilities) {
        if (can(user, ability)) {
            return true;
        }
    }
    return false;
}

bool Rbac::canAll(const RbacUser& user, const std::vector<std::string>& abilities) const
{
    for (const std::string& ability : abilities) {
        if (!can(user, ability)) {
            return false;
        }
    }
    return !abilities.empty();
}

bool Rbac::hasRole(const std::string& role) const
{
    for (const std::string& name : roleNames_) {
        if (name == role) {
            return true;
        }
    }
    return false;
}

bool Rbac::hasPermission(const std::string& permission) const
{
    for (const std::string& name : permissionNames_) {
        if (name == permission) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> Rbac::roles() const { return roleNames_; }
std::vector<std::string> Rbac::permissions() const { return permissionNames_; }

std::vector<std::string> Rbac::userRoles(const std::string& userId) const
{
    auto it = userRoles_.find(userId);
    return it == userRoles_.end() ? std::vector<std::string>() : it->second;
}

RbacUser Rbac::userFromRequest(const Http::Request& req) const
{
    RbacUser user;
    user.id = req.attribute("auth.user_id");
    if (user.id.empty()) {
        user.id = req.attribute("user_id");
    }
    const std::string roles = req.attribute("auth.roles");
    std::string current;
    for (char c : roles) {
        if (c == ',' || c == ' ') {
            if (!current.empty()) {
                user.roles.push_back(current);
                current.clear();
            }
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        user.roles.push_back(current);
    }
    auto it = userRoles_.find(user.id);
    if (it != userRoles_.end()) {
        user.roles.insert(user.roles.end(), it->second.begin(), it->second.end());
    }
    return user;
}

RouteMiddleware Rbac::authorize(const std::string& ability) const
{
    Rbac self = *this;
    return [self, ability](const Http::Request& req, Http::Response& res) {
        RbacUser user = self.userFromRequest(req);
        if (self.can(user, ability)) {
            return true;
        }
        res.setStatus(403);
        Json body = Json::object();
        body["success"] = false;
        body["message"] = "Forbidden: missing permission '" + ability + "'";
        res.setJson(body);
        return false;
    };
}

} // namespace nova
