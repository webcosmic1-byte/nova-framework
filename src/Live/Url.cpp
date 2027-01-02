// ============================================================
//  src/Live/Url.cpp — UrlBindings ka side table + query string helpers
// ============================================================

#include <nova/Live/Url.hpp>

#include <nova/Encoding/Url.hpp>

#include <algorithm>
#include <map>
#include <mutex>
#include <sstream>

namespace nova {
namespace Live {

namespace {

struct Binding {
    std::string property;      // component ki property (bindPage me khaali)
    std::string alias;         // query string me naam ("q")
    bool keepDefault = false;
    Json defaultValue;
    WithPagination* pagination = nullptr;   // bindPage wala binding
};

struct Entry {
    std::vector<Binding> bindings;   // insertion order hi query string ka order hai
    UrlBindings::HistoryMode mode = UrlBindings::HistoryMode::Replace;
};

std::mutex& tableLock()
{
    static std::mutex lock;
    return lock;
}

std::map<std::string, Entry>& table()
{
    static std::map<std::string, Entry> entries;
    return entries;
}

std::string keyOf(const Component& component)
{
    return component.id();
}

// "2" -> number, warna string. Property pehle se number ho to number hi rakho.
Json typedValue(const Json& current, const std::string& text)
{
    if (current.isNumber()) {
        bool numeric = !text.empty();
        for (char ch : text) {
            if (!((ch >= '0' && ch <= '9') || ch == '-' || ch == '.')) {
                numeric = false;
                break;
            }
        }
        if (numeric) {
            try {
                if (text.find('.') == std::string::npos) {
                    return Json(static_cast<long long>(std::stoll(text)));
                }
                return Json(std::stod(text));
            } catch (...) {
                return Json(text);
            }
        }
    }
    if (current.isBoolean()) {
        if (text == "1" || text == "true") return Json(true);
        if (text == "0" || text == "false") return Json(false);
    }
    return Json(text);
}

std::string stringOf(const Json& value)
{
    if (value.isNull()) return std::string();
    if (value.isString()) return value.asString();
    if (value.isBoolean()) return value.toBool() ? "1" : "0";
    if (value.isNumber()) {
        if (value.isNumberInteger()) return std::to_string(value.toLong());
        std::ostringstream out;
        out << value.toDouble();
        return out.str();
    }
    return value.dump();
}

} // namespace

// ============================================================
//  bind / bindPage
// ============================================================

void UrlBindings::bind(Component& component, const std::string& property, const std::string& alias,
                   bool keepDefault)
{
    if (property.empty()) return;

    Binding binding;
    binding.property = property;
    binding.alias = alias.empty() ? property : alias;
    binding.keepDefault = keepDefault;
    binding.defaultValue = component.get(property);

    std::lock_guard<std::mutex> guard(tableLock());
    Entry& entry = table()[keyOf(component)];

    // wahi property pehle se bound hai to update kar do (duplicate nahi)
    for (Binding& existing : entry.bindings) {
        if (existing.pagination == nullptr && existing.property == property) {
            existing = binding;
            return;
        }
    }
    entry.bindings.push_back(binding);
}

void UrlBindings::bindPage(Component& component, WithPagination& pagination, const std::string& alias)
{
    Binding binding;
    binding.alias = alias.empty() ? pagination.pageName() : alias;
    binding.pagination = &pagination;
    binding.defaultValue = Json(1);

    std::lock_guard<std::mutex> guard(tableLock());
    Entry& entry = table()[keyOf(component)];
    for (const Binding& existing : entry.bindings) {
        if (existing.pagination == &pagination) return;
    }
    entry.bindings.push_back(binding);
}

void UrlBindings::setHistoryMode(Component& component, HistoryMode mode)
{
    std::lock_guard<std::mutex> guard(tableLock());
    table()[keyOf(component)].mode = mode;
}

UrlBindings::HistoryMode UrlBindings::historyMode(const Component& component)
{
    std::lock_guard<std::mutex> guard(tableLock());
    const auto it = table().find(keyOf(component));
    if (it == table().end()) return HistoryMode::Replace;
    return it->second.mode;
}

const char* UrlBindings::historyModeName(HistoryMode mode)
{
    return mode == HistoryMode::Push ? "push" : "replace";
}

std::vector<std::string> UrlBindings::boundProperties(const Component& component)
{
    std::lock_guard<std::mutex> guard(tableLock());
    std::vector<std::string> out;
    const auto it = table().find(keyOf(component));
    if (it == table().end()) return out;
    for (const Binding& binding : it->second.bindings) {
        if (binding.pagination == nullptr) out.push_back(binding.property);
    }
    return out;
}

void UrlBindings::clear(const Component& component)
{
    std::lock_guard<std::mutex> guard(tableLock());
    table().erase(keyOf(component));
}

Json UrlBindings::meta(const Component& component)
{
    Json out = Json::object();
    out["mode"] = historyModeName(historyMode(component));
    out["query"] = queryString(component);
    Json props = Json::array();
    for (const std::string& name : boundProperties(component)) props.pushBack(name);
    out["properties"] = props;
    return out;
}

// ============================================================
//  applyQueryString
// ============================================================

void applyQueryString(Component& component, const nova::Http::Request& request)
{
    std::vector<Binding> bindings;
    {
        std::lock_guard<std::mutex> guard(tableLock());
        const auto it = table().find(keyOf(component));
        if (it == table().end()) return;
        bindings = it->second.bindings;
    }

    const std::map<std::string, std::string>& query = request.query();
    for (const Binding& binding : bindings) {
        const auto found = query.find(binding.alias);
        if (found == query.end()) continue;

        if (binding.pagination != nullptr) {
            int page = 1;
            try {
                page = std::stoi(found->second);
            } catch (...) {
                page = 1;
            }
            binding.pagination->setPage(page);
            continue;
        }
        if (!component.hasProperty(binding.property)) continue;
        component.set(binding.property, typedValue(component.get(binding.property), found->second));
    }
}

// ============================================================
//  queryString
// ============================================================

std::string queryString(const Component& component)
{
    std::vector<Binding> bindings;
    {
        std::lock_guard<std::mutex> guard(tableLock());
        const auto it = table().find(keyOf(component));
        if (it == table().end()) return std::string();
        bindings = it->second.bindings;
    }

    std::string out;
    for (const Binding& binding : bindings) {
        Json value;
        if (binding.pagination != nullptr) {
            value = Json(static_cast<long long>(binding.pagination->page()));
        } else if (component.hasProperty(binding.property)) {
            value = component.get(binding.property);
        } else {
            continue;
        }

        if (value.isNull()) continue;
        if (!binding.keepDefault && value == binding.defaultValue) continue;

        const std::string text = stringOf(value);
        if (text.empty() && !binding.keepDefault) continue;

        out += out.empty() ? "?" : "&";
        out += nova::Url::encodeComponent(binding.alias);
        out += "=";
        out += nova::Url::encodeComponent(text);
    }
    return out;
}

std::string historyMode(const Component& component)
{
    return UrlBindings::historyModeName(UrlBindings::historyMode(component));
}

} // namespace Live
} // namespace nova
