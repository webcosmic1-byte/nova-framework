#pragma once

// ============================================================
//  nova::Live — _CoreFallback.hpp
//
//  YE FILE SIRF EK FALLBACK HAI.
//
//  LiveDirectives module (template directives) ko component core chahiye.
//  Core agent ki asli files:
//      include/nova/Live/Component.hpp
//      include/nova/Live.hpp
//  jab mojood hoti hain to Directives.cpp / test unhi ko include karte hain
//  (__has_include se) aur ye file bilkul use nahi hoti.
//
//  Ye file tab kaam aati hai jab sirf directives wala hissa akela build ho
//  raha ho (jaise is module ka apna test). Isliye yahan ka API bilkul
//  wahi naam rakhta hai jo core agent likh raha hai — koi naya naam nahi:
//      nova::Live::Component      id() name() setProperty() get()
//                                 mount() hydrate() dehydrate() render()
//                                 snapshotJson()
//      nova::Live::LiveRegistry   add() create() has() names()
//      nova::Live::renderComponentHtml(Component&)
//
//  Sab inline hai, isliye asli core aane par koi duplicate symbol nahi
//  banta — file include hi nahi hoti.
// ============================================================

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Live {

// ---------- chhota base64 (snapshot JSON ko attribute me daalne ke liye) ----------
inline std::string fallbackBase64(const std::string& in)
{
    static const char* const table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);
    std::size_t i = 0;
    while (i + 2 < in.size()) {
        const unsigned a = static_cast<unsigned char>(in[i]);
        const unsigned b = static_cast<unsigned char>(in[i + 1]);
        const unsigned c = static_cast<unsigned char>(in[i + 2]);
        out += table[(a >> 2) & 0x3F];
        out += table[((a << 4) | (b >> 4)) & 0x3F];
        out += table[((b << 2) | (c >> 6)) & 0x3F];
        out += table[c & 0x3F];
        i += 3;
    }
    const std::size_t rest = in.size() - i;
    if (rest == 1) {
        const unsigned a = static_cast<unsigned char>(in[i]);
        out += table[(a >> 2) & 0x3F];
        out += table[(a << 4) & 0x3F];
        out += "==";
    } else if (rest == 2) {
        const unsigned a = static_cast<unsigned char>(in[i]);
        const unsigned b = static_cast<unsigned char>(in[i + 1]);
        out += table[(a >> 2) & 0x3F];
        out += table[((a << 4) | (b >> 4)) & 0x3F];
        out += table[(b << 2) & 0x3F];
        out += "=";
    }
    return out;
}

// ---------- Component ----------
class Component {
public:
    virtual ~Component() = default;

    const std::string& id() const { return id_; }
    const std::string& name() const { return name_; }
    void setId(const std::string& id) { id_ = id; }
    void setName(const std::string& name) { name_ = name; }

    void setProperty(const std::string& key, const Json& value) { data_[key] = value; }
    Json get(const std::string& key) const { return data_.contains(key) ? data_[key] : Json(); }
    bool has(const std::string& key) const { return data_.contains(key); }
    const Json& data() const { return data_; }
    Json& data() { return data_; }

    virtual void mount() {}
    virtual void hydrate() {}
    virtual void dehydrate() {}
    virtual std::string render() = 0;

    Json snapshotJson() const
    {
        Json snapshot = Json::object();
        snapshot["data"] = data_;
        Json memo = Json::object();
        memo["id"] = id_;
        memo["name"] = name_;
        memo["path"] = "";
        memo["method"] = "GET";
        memo["checksum"] = "";
        snapshot["memo"] = memo;
        return snapshot;
    }

private:
    std::string id_;
    std::string name_;
    Json data_ = Json::object();
};

// ---------- renderComponentHtml ----------
// <div wire:id="..." wire:snapshot="<base64 snapshot json>" wire:name="...">...</div>
inline std::string renderComponentHtml(Component& component)
{
    const std::string snapshot = fallbackBase64(component.snapshotJson().dump());
    std::string out;
    out += "<div wire:id=\"";
    out += component.id();
    out += "\" wire:snapshot=\"";
    out += snapshot;
    out += "\" wire:name=\"";
    out += component.name();
    out += "\">";
    out += component.render();
    out += "</div>";
    return out;
}

// ---------- LiveRegistry ----------
class LiveRegistry {
public:
    using Factory = std::function<std::shared_ptr<Component>()>;

    void add(const std::string& name, Factory factory)
    {
        factories_[name] = std::move(factory);
        order_.push_back(name);
    }

    std::shared_ptr<Component> create(const std::string& name)
    {
        const auto it = factories_.find(name);
        if (it == factories_.end()) return nullptr;
        std::shared_ptr<Component> component = it->second ? it->second() : nullptr;
        if (component) {
            component->setName(name);
            // har instance ka apna id (asli core bhi yahi karta hai)
            if (component->id().empty()) {
                static unsigned long long counter = 0;
                component->setId("nova-" + name + "-" + std::to_string(++counter));
            }
        }
        return component;
    }

    bool has(const std::string& name) const { return factories_.find(name) != factories_.end(); }

    std::vector<std::string> names() const { return order_; }

    void remove(const std::string& name) { factories_.erase(name); }

private:
    std::map<std::string, Factory> factories_;
    std::vector<std::string> order_;
};

} // namespace Live
} // namespace nova
