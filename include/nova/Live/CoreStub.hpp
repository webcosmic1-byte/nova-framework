#pragma once

// ============================================================
//  nova::Live::CoreStub — "core" ka chhota fallback
//
//  Ye file sirf tab include hoti hai jab asli core header
//  (<nova/Live/Component.hpp>) maujood NAHI hota. Extras (uploads,
//  pagination, url sync, lazy, authorize, testing) ka contract core
//  ke saath hai — core parallel me likha ja raha hai, isliye jab tak
//  wo repo me nahi aata, yahan wahi documented API ka minimum
//  implementation rakha hai taaki extras akele compile + test ho saken.
//
//  Core aa jane par CoreCompat.hpp ise include hi nahi karta, aur
//  src/Live/CoreStub.cpp ka poora body bhi #if se band ho jata hai —
//  to koi duplicate symbol nahi banta.
//
//  Yahan jo bhi cheez documented API se zyada hai (setName, rules(),
//  runAction(), takeDispatches(), redirectTo()) wo sirf stub ke andar
//  hai; extras un par depend nahi karte.
// ============================================================

#include <nova/Json/Json.hpp>

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nova {
namespace Live {

// ============================================================
//  Component — stub version (documented API ka minimum)
// ============================================================
class Component {
public:
    using ActionFn = std::function<Json(const std::vector<Json>&)>;
    using ComputedFn = std::function<Json()>;

    Component();
    virtual ~Component();

    // ---- properties ----
    void declareProperty(const std::string& name, const Json& defaultValue = Json());
    bool has(const std::string& name) const;
    Json get(const std::string& name) const;
    void set(const std::string& name, const Json& value);
    std::vector<std::string> propertyNames() const;

    // ---- actions / events ----
    void registerAction(const std::string& name, ActionFn fn);
    void computed(const std::string& name, ComputedFn fn);
    Json computedValue(const std::string& name) const;
    void dispatch(const std::string& event, const Json& payload = Json());
    void listen(const std::string& event, const std::string& action);
    bool hasAction(const std::string& name) const;
    Json runAction(const std::string& name, const std::vector<Json>& params);

    // ---- validation ----
    void rules(const std::map<std::string, std::string>& rules);
    bool validate();
    bool validateOnly(const std::vector<std::string>& fields);
    void resetValidation();
    Json errors() const;
    void setMessages(const std::string& field, const std::vector<std::string>& messages);
    void setMessages(const std::map<std::string, std::vector<std::string>>& messages);

    // ---- redirect ----
    void redirect(const std::string& url);
    const std::string& redirectTo() const;

    // ---- hooks ----
    virtual void mount() {}
    virtual void hydrate() {}
    virtual void dehydrate() {}
    virtual void updating(const std::string& name, const Json& value);
    virtual void updated(const std::string& name, const Json& value);
    virtual std::string render() { return std::string(); }

    // ---- identity / snapshot ----
    const std::string& id() const;
    const std::string& name() const;
    Json snapshotJson() const;
    void loadData(const Json& snapshot);
    void addChild(const std::string& childId, const Json& snapshot);

    // ---- stub ke andar ke helpers ----
    std::vector<Json> takeDispatches();
    const std::map<std::string, Json>& childSnapshots() const { return children_; }
    const std::map<std::string, std::string>& listeners() const { return listeners_; }
    bool redirected() const { return redirected_; }

private:
    std::string checksumOf(const Json& data) const;

    std::map<std::string, Json> props_;
    std::map<std::string, ActionFn> actions_;
    std::map<std::string, ComputedFn> computed_;
    std::map<std::string, std::string> listeners_;   // event -> action naam
    std::map<std::string, std::vector<std::string>> errors_;
    std::map<std::string, std::string> rules_;
    std::map<std::string, Json> children_;
    std::vector<Json> dispatches_;

    mutable std::string id_;
    mutable std::string name_;
    std::string path_ = "/";
    std::string method_ = "GET";
    std::string redirectTo_;
    bool redirected_ = false;
};

// ============================================================
//  LiveRegistry — component naam -> factory
// ============================================================
class LiveRegistry {
public:
    using Factory = std::function<std::unique_ptr<Component>()>;

    static LiveRegistry& instance();

    void add(const std::string& name, Factory factory);
    std::unique_ptr<Component> create(const std::string& name);
    bool has(const std::string& name) const;
    std::vector<std::string> names() const;
    void clear();

private:
    LiveRegistry() = default;
    std::map<std::string, Factory> factories_;
};

// ============================================================
//  handleUpdate / renderComponentHtml
// ============================================================
// snapshot + updates + calls -> effects (aur naya snapshot outSnapshot me).
// Wire response me yehi effects jaate hain: html/dispatches/returns/redirect/errors.
Json handleUpdate(const Json& snapshotJson, const Json& updates, const Json& calls,
                  Json& outSnapshot);

std::string renderComponentHtml(Component& component);

// naya random component id ("c-<hex>")
std::string generateComponentId();

} // namespace Live
} // namespace nova
