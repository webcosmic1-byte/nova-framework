// ============================================================
//  nova::Live::Component — implementation (wave 1 core)
//
//  Sab kuch in-process hai: koi socket, koi file, koi global state
//  (sirf checksum secret process-wide hota hai).
// ============================================================

#include <nova/Live/Component.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <regex>
#include <string>
#include <utility>
#include <vector>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Encoding/Hex.hpp>
#include <nova/Random.hpp>

namespace nova {
namespace Live {

namespace {

// ------------------------------------------------------------
//  chhote helpers
// ------------------------------------------------------------

// "required" ke liye: khaali kya maana jaaye (Laravel jaisa).
bool isEmptyValue(const Json& value)
{
    if (value.isNull()) return true;
    if (value.isString()) return value.asString().empty();
    if (value.isArray()) return value.size() == 0;
    if (value.isObject()) return value.size() == 0;
    return false;
}

// string ki value (sirf tab jab wo sach me string ho).
bool asText(const Json& value, std::string& out)
{
    if (!value.isString()) return false;
    out = value.asString();
    return true;
}

// number chahiye (int ya float) — bool nahi.
bool asNumber(const Json& value, double& out)
{
    if (!value.isNumber()) return false;
    out = value.toDouble();
    return true;
}

// string ko number maan sakte hain? ("12", "-3.5") — validation me kaam aata hai.
bool textToNumber(const std::string& text, double& out)
{
    if (text.empty()) return false;
    try {
        std::size_t used = 0;
        const double v = std::stod(text, &used);
        if (used != text.size()) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

// numeric value: number, ya numeric string.
bool numericValue(const Json& value, double& out)
{
    if (asNumber(value, out)) return true;
    std::string text;
    if (asText(value, text)) return textToNumber(text, out);
    return false;
}

// UTF-8 code points ki ginti (bytes nahi — "नमस्ते" 6 nahi 6 hi hai par
// ye sahi tarika hai).
std::size_t textLength(const std::string& text)
{
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if ((c & 0xC0) != 0x80) ++count;   // continuation byte nahi = naya char
    }
    return count;
}

bool isIntegerValue(const Json& value)
{
    if (value.isNumberInteger()) return true;
    std::string text;
    if (!asText(value, text)) return false;
    if (text.empty()) return false;
    std::size_t i = 0;
    if (text[0] == '-' || text[0] == '+') i = 1;
    if (i >= text.size()) return false;
    for (; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
    }
    return true;
}

bool isBooleanValue(const Json& value)
{
    if (value.isBoolean()) return true;
    if (value.isNumber()) {
        const double d = value.toDouble();
        return d == 0.0 || d == 1.0;
    }
    std::string text;
    if (asText(value, text)) {
        return text == "0" || text == "1" || text == "true" || text == "false";
    }
    return false;
}

bool looksLikeEmail(const std::string& text)
{
    static const std::regex pattern("^[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\\.[A-Za-z0-9-]+)*\\.[A-Za-z]{2,}$");
    try {
        return std::regex_match(text, pattern);
    } catch (...) {
        return false;
    }
}

bool looksLikeUrl(const std::string& text)
{
    const std::size_t schemeEnd = text.find("://");
    if (schemeEnd == std::string::npos) return false;
    const std::string scheme = text.substr(0, schemeEnd);
    if (scheme != "http" && scheme != "https") return false;
    const std::string rest = text.substr(schemeEnd + 3);
    if (rest.empty()) return false;
    // host = pehla '/' ya '?' se pehle
    std::size_t hostEnd = rest.find_first_of("/?#");
    const std::string host = hostEnd == std::string::npos ? rest : rest.substr(0, hostEnd);
    if (host.empty()) return false;
    if (host.find(' ') != std::string::npos) return false;
    if (host == "localhost") return true;
    return host.find('.') != std::string::npos && host.front() != '.' && host.back() != '.';
}

// YYYY-MM-DD / YYYY/MM/DD / YYYY-MM-DDTHH:MM[:SS] — itna hi (koi timezone
// library nahi ghusai).
bool looksLikeDate(const std::string& text)
{
    if (text.size() < 8) return false;
    auto digits = [&text](std::size_t from, std::size_t count) {
        if (from + count > text.size()) return false;
        for (std::size_t i = from; i < from + count; ++i) {
            if (text[i] < '0' || text[i] > '9') return false;
        }
        return true;
    };
    if (!digits(0, 4)) return false;
    const char sep = text[4];
    if (sep != '-' && sep != '/') return false;
    if (!digits(5, 2)) return false;
    if (text[7] != sep) return false;
    if (!digits(8, 2)) return false;

    const int year = std::stoi(text.substr(0, 4));
    const int month = std::stoi(text.substr(5, 2));
    const int day = std::stoi(text.substr(8, 2));
    if (year < 1000 || month < 1 || month > 12 || day < 1 || day > 31) return false;

    if (text.size() == 10) return true;

    // aage "T" ya " " + HH:MM[:SS] (aakhir me 'Z' ya +HH:MM chalega)
    const char t = text[10];
    if (t != 'T' && t != 't' && t != ' ') return false;
    if (text.size() < 16) return false;
    if (!digits(11, 2)) return false;
    if (text[13] != ':') return false;
    if (!digits(14, 2)) return false;
    const int hour = std::stoi(text.substr(11, 2));
    const int minute = std::stoi(text.substr(14, 2));
    if (hour > 23 || minute > 59) return false;
    if (text.size() >= 19 && text[16] == ':') {
        if (!digits(17, 2)) return false;
        if (std::stoi(text.substr(17, 2)) > 59) return false;
    }
    return true;
}

// "min:3", "between:1,5" -> naam + params
void splitRule(const std::string& ruleText, std::string& name, std::vector<std::string>& params)
{
    name.clear();
    params.clear();
    const std::size_t colon = ruleText.find(':');
    if (colon == std::string::npos) {
        name = ruleText;
    } else {
        name = ruleText.substr(0, colon);
        const std::string rest = ruleText.substr(colon + 1);
        std::size_t start = 0;
        while (start <= rest.size()) {
            const std::size_t comma = rest.find(',', start);
            if (comma == std::string::npos) {
                params.push_back(rest.substr(start));
                break;
            }
            params.push_back(rest.substr(start, comma - start));
            start = comma + 1;
        }
    }
    // aas-paas ki spaces hata do
    while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) name.erase(name.begin());
    while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
    for (std::size_t i = 0; i < params.size(); ++i) {
        std::string& p = params[i];
        while (!p.empty() && (p.front() == ' ' || p.front() == '\t')) p.erase(p.begin());
        while (!p.empty() && (p.back() == ' ' || p.back() == '\t')) p.pop_back();
    }
}

std::string defaultRuleMessage(const std::string& rule, const std::string& attribute,
                               const std::vector<std::string>& params)
{
    const std::string first = params.empty() ? std::string() : params[0];
    const std::string second = params.size() > 1 ? params[1] : std::string();
    if (rule == "required") return "The " + attribute + " field is required.";
    if (rule == "string") return "The " + attribute + " field must be a string.";
    if (rule == "integer") return "The " + attribute + " field must be an integer.";
    if (rule == "numeric") return "The " + attribute + " field must be a number.";
    if (rule == "boolean") return "The " + attribute + " field must be true or false.";
    if (rule == "array") return "The " + attribute + " field must be an array.";
    if (rule == "email") return "The " + attribute + " field must be a valid email address.";
    if (rule == "url") return "The " + attribute + " field must be a valid URL.";
    if (rule == "date") return "The " + attribute + " field must be a valid date.";
    if (rule == "min") return "The " + attribute + " field must be at least " + first + ".";
    if (rule == "max") return "The " + attribute + " field must not be greater than " + first + ".";
    if (rule == "size") return "The " + attribute + " field must be " + first + ".";
    if (rule == "between") return "The " + attribute + " field must be between " + first +
                                   " and " + second + ".";
    if (rule == "in") return "The selected " + attribute + " is invalid.";
    if (rule == "regex") return "The " + attribute + " field format is invalid.";
    if (rule == "confirmed") return "The " + attribute + " field confirmation does not match.";
    if (rule == "same") return "The " + attribute + " field must match " + first + ".";
    return "The " + attribute + " field is invalid.";
}

// "min" jaise size-wale rules ke liye value ka "size" nikaalo:
// string -> chars, array -> count, number -> wahi number.
bool valueSize(const Json& value, double& out, bool& outIsNumeric)
{
    outIsNumeric = false;
    std::string text;
    if (value.isString()) {
        out = static_cast<double>(textLength(value.asString()));
        return true;
    }
    if (value.isArray()) {
        out = static_cast<double>(value.size());
        return true;
    }
    double number = 0.0;
    if (numericValue(value, number)) {
        out = number;
        outIsNumeric = true;
        return true;
    }
    (void)text;
    return false;
}

std::string replaceAll(std::string text, const std::string& from, const std::string& to)
{
    if (from.empty()) return text;
    std::size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

} // namespace

// ============================================================
//  generateComponentId
// ============================================================

std::string generateComponentId()
{
    // 16 random bytes -> 32 hex chars (OS CSPRNG se)
    const std::vector<std::uint8_t> bytes = Random::secureBytes(16);
    return Hex::encode(bytes.data(), bytes.size());
}

// ============================================================
//  Component — ctor/dtor
// ============================================================

Component::Component() = default;
Component::~Component() = default;

// ============================================================
//  Properties
// ============================================================

void Component::addProperty(const std::string& name, const Json& defaultValue)
{
    if (name.empty()) throw LiveError("nova::Live::Component::addProperty: khaali naam");
    if (props_.find(name) == props_.end()) propOrder_.push_back(name);
    props_[name] = defaultValue;
}

bool Component::hasProperty(const std::string& name) const
{
    return props_.find(name) != props_.end();
}

std::vector<std::string> Component::propertyNames() const
{
    return propOrder_;
}

Json Component::get(const std::string& name) const
{
    std::map<std::string, Json>::const_iterator it = props_.find(name);
    if (it != props_.end()) return it->second;
    // property nahi hai — computed property try karo (template/client
    // dono ke liye ek hi getter).
    if (hasComputed(name)) return computedValue(name);
    return Json();
}

bool Component::set(const std::string& name, const Json& value)
{
    if (!hasProperty(name)) return false;

    // 1. updating() — veto ho sakta hai (false ya exception)
    bool allowed = true;
    try {
        allowed = updating(name, value);
    } catch (const std::exception& e) {
        addComponentError(std::string("updating(") + name + ") ne roka: " + e.what());
        allowed = false;
    } catch (...) {
        addComponentError(std::string("updating(") + name + ") ne roka: unknown exception");
        allowed = false;
    }
    if (!allowed) return false;

    // 2. value lagao + computed cache saaf
    props_[name] = value;
    unsetComputed();

    // 3. updated()
    try {
        updated(name);
    } catch (const std::exception& e) {
        addComponentError(std::string("updated(") + name + ") me exception: " + e.what());
    } catch (...) {
        addComponentError(std::string("updated(") + name + ") me exception: unknown");
    }
    return true;
}

bool Component::setFromClient(const std::string& name, const Json& value)
{
    if (!hasProperty(name)) {
        addError(name, "Unknown property [" + name + "].");
        return false;
    }
    if (isLocked(name)) {
        addError(name, "Property [" + name + "] is locked.");
        return false;
    }

    // validation: invalid change apply NAHI hota (Livewire jaisa)
    std::vector<std::string> messages;
    if (!validateValue(name, value, messages)) {
        for (std::size_t i = 0; i < messages.size(); ++i) addError(name, messages[i]);
        return false;
    }

    return set(name, value);
}

Json Component::data() const
{
    Json out = Json::object();
    for (std::size_t i = 0; i < propOrder_.size(); ++i) {
        const std::string& name = propOrder_[i];
        std::map<std::string, Json>::const_iterator it = props_.find(name);
        if (it != props_.end()) out[name] = it->second;
    }
    return out;
}

void Component::loadData(const Json& data)
{
    if (!data.isObject()) return;
    const std::vector<std::string> keys = data.keys();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const std::string& key = keys[i];
        if (!hasProperty(key)) {
            // snapshot me aayi nayi property — declare kar do
            addProperty(key, Json());
        }
        props_[key] = data[key];
    }
    unsetComputed();
}

void Component::lockProperty(const std::string& name, bool locked)
{
    if (locked) locked_.insert(name);
    else locked_.erase(name);
}

bool Component::isLocked(const std::string& name) const
{
    return locked_.find(name) != locked_.end();
}

std::vector<std::string> Component::lockedProperties() const
{
    return std::vector<std::string>(locked_.begin(), locked_.end());
}

void Component::urlSync(const std::string& name, const std::string& alias, bool replaceHistory)
{
    UrlSync entry;
    entry.name = name;
    entry.alias = alias.empty() ? name : alias;
    entry.defaultValue = get(name);
    entry.replaceHistory = replaceHistory;
    urlSync_[name] = entry;
}

bool Component::isUrlSynced(const std::string& name) const
{
    return urlSync_.find(name) != urlSync_.end();
}

std::vector<UrlSync> Component::urlSynced() const
{
    std::vector<UrlSync> out;
    for (std::map<std::string, UrlSync>::const_iterator it = urlSync_.begin();
         it != urlSync_.end(); ++it) {
        out.push_back(it->second);
    }
    return out;
}

// ============================================================
//  Actions
// ============================================================

void Component::addAction(const std::string& name, Action action)
{
    if (name.empty()) throw LiveError("nova::Live::Component::addAction: khaali naam");
    actions_[name] = std::move(action);
}

bool Component::hasAction(const std::string& name) const
{
    return actions_.find(name) != actions_.end();
}

std::vector<std::string> Component::actionNames() const
{
    std::vector<std::string> out;
    for (std::map<std::string, Action>::const_iterator it = actions_.begin();
         it != actions_.end(); ++it) {
        out.push_back(it->first);
    }
    return out;
}

ActionResult Component::callAction(const std::string& name, const std::vector<Json>& args)
{
    ActionResult result;
    std::map<std::string, Action>::const_iterator it = actions_.find(name);
    if (it == actions_.end()) {
        result.ok = false;
        result.error = "Unknown action [" + name + "].";
        addComponentError(result.error);
        return result;
    }
    if (!it->second) {
        result.ok = false;
        result.error = "Action [" + name + "] is empty.";
        addComponentError(result.error);
        return result;
    }
    try {
        result.value = it->second(args);
        result.ok = true;
    } catch (const std::exception& e) {
        result.ok = false;
        result.value = Json();
        result.error = e.what();
        addComponentError("Action [" + name + "] failed: " + result.error);
    } catch (...) {
        result.ok = false;
        result.value = Json();
        result.error = "unknown exception";
        addComponentError("Action [" + name + "] failed: unknown exception");
    }
    return result;
}

// ============================================================
//  Computed properties
// ============================================================

void Component::addComputed(const std::string& name, Computed fn)
{
    if (name.empty()) throw LiveError("nova::Live::Component::addComputed: khaali naam");
    computed_[name] = std::move(fn);
    computedCache_.erase(name);
}

bool Component::hasComputed(const std::string& name) const
{
    return computed_.find(name) != computed_.end();
}

Json Component::computedValue(const std::string& name) const
{
    std::map<std::string, Json>::const_iterator cached = computedCache_.find(name);
    if (cached != computedCache_.end()) return cached->second;

    std::map<std::string, Computed>::const_iterator it = computed_.find(name);
    if (it == computed_.end()) {
        throw LiveError("nova::Live::Component::computedValue: computed [" + name +
                        "] declare nahi hui hai");
    }
    if (!it->second) {
        throw LiveError("nova::Live::Component::computedValue: computed [" + name + "] khaali hai");
    }
    Json value = it->second();
    computedCache_[name] = value;
    return value;
}

bool Component::isComputedCached(const std::string& name) const
{
    return computedCache_.find(name) != computedCache_.end();
}

void Component::unsetComputed(const std::string& name)
{
    computedCache_.erase(name);
}

void Component::unsetComputed()
{
    computedCache_.clear();
}

// ============================================================
//  Validation
// ============================================================

void Component::addRule(const std::string& property, const std::string& ruleText)
{
    if (property.empty()) throw LiveError("nova::Live::Component::addRule: khaali property");
    rules_[property] = ruleText;
}

void Component::setRules(const std::map<std::string, std::string>& rules)
{
    rules_ = rules;
}

std::map<std::string, std::string> Component::rules() const
{
    return rules_;
}

bool Component::validateValue(const std::string& property, const Json& value,
                              std::vector<std::string>& outMessages) const
{
    std::map<std::string, std::string>::const_iterator it = rules_.find(property);
    if (it == rules_.end()) return true;

    bool ok = true;
    const Json dataObject = data();

    std::size_t start = 0;
    const std::string& text = it->second;
    std::vector<std::string> rawRules;
    while (start <= text.size()) {
        const std::size_t bar = text.find('|', start);
        if (bar == std::string::npos) {
            rawRules.push_back(text.substr(start));
            break;
        }
        rawRules.push_back(text.substr(start, bar - start));
        start = bar + 1;
    }

    for (std::size_t r = 0; r < rawRules.size(); ++r) {
        std::string rule;
        std::vector<std::string> params;
        splitRule(rawRules[r], rule, params);
        if (rule.empty() || rule == "nullable") continue;

        const bool empty = isEmptyValue(value);
        // Laravel jaisa: khaali value par sirf "required" lagta hai, baaki
        // rules (email, min, ...) skip ho jaate hain. "nullable" isliye
        // alag se kuch nahi karta — wo sirf padhne me clear karta hai.
        if (rule != "required" && empty) continue;

        bool failed = false;

        if (rule == "required") {
            failed = empty;
        } else if (rule == "string") {
            failed = !value.isString();
        } else if (rule == "integer") {
            failed = !isIntegerValue(value);
        } else if (rule == "numeric") {
            double number = 0.0;
            failed = !numericValue(value, number);
        } else if (rule == "boolean") {
            failed = !isBooleanValue(value);
        } else if (rule == "array") {
            failed = !value.isArray();
        } else if (rule == "email") {
            std::string text2;
            failed = !(asText(value, text2) && looksLikeEmail(text2));
        } else if (rule == "url") {
            std::string text2;
            failed = !(asText(value, text2) && looksLikeUrl(text2));
        } else if (rule == "date") {
            std::string text2;
            failed = !(asText(value, text2) && looksLikeDate(text2));
        } else if (rule == "min" || rule == "max" || rule == "size") {
            double limit = 0.0;
            if (!params.empty()) {
                double parsed = 0.0;
                if (textToNumber(params[0], parsed)) limit = parsed;
            }
            double actual = 0.0;
            bool actualIsNumeric = false;
            if (valueSize(value, actual, actualIsNumeric)) {
                if (rule == "min") failed = actual < limit;
                else if (rule == "max") failed = actual > limit;
                else failed = actual != limit;
            } else if (!empty) {
                failed = true;   // size nikal hi nahi sakte
            }
        } else if (rule == "between") {
            double low = 0.0;
            double high = 0.0;
            if (params.size() > 1) {
                double parsed = 0.0;
                if (textToNumber(params[0], parsed)) low = parsed;
                if (textToNumber(params[1], parsed)) high = parsed;
            }
            double actual = 0.0;
            bool actualIsNumeric = false;
            if (valueSize(value, actual, actualIsNumeric)) {
                failed = actual < low || actual > high;
            } else if (!empty) {
                failed = true;
            }
        } else if (rule == "in") {
            std::string text2;
            bool matched = false;
            if (asText(value, text2)) {
                for (std::size_t i = 0; i < params.size(); ++i) {
                    if (params[i] == text2) {
                        matched = true;
                        break;
                    }
                }
            } else if (value.isNumber()) {
                const std::string asText2 = value.dump();
                for (std::size_t i = 0; i < params.size(); ++i) {
                    if (params[i] == asText2) {
                        matched = true;
                        break;
                    }
                }
            }
            failed = !matched;
        } else if (rule == "regex") {
            std::string text2;
            if (!asText(value, text2) || params.empty()) {
                failed = true;
            } else {
                try {
                    const std::regex pattern(params[0]);
                    failed = !std::regex_search(text2, pattern);
                } catch (...) {
                    failed = true;   // galat pattern = fail
                }
            }
        } else if (rule == "confirmed") {
            const Json other = dataObject.value(property + "_confirmation", Json());
            failed = !(other == value);
        } else if (rule == "same") {
            const Json other = params.empty() ? Json() : dataObject.value(params[0], Json());
            failed = !(other == value);
        } else {
            // anjaan rule — chup-chaap ignore (aage naye rules add ho sakte hain)
            continue;
        }

        if (!failed) continue;
        ok = false;

        // custom message: pehle "field.rule", phir "rule"
        std::string message;
        std::map<std::string, std::string>::const_iterator custom =
            messages_.find(property + "." + rule);
        if (custom == messages_.end()) custom = messages_.find(rule);
        if (custom != messages_.end()) {
            message = custom->second;
        } else {
            message = defaultRuleMessage(rule, property, params);
        }
        message = replaceAll(message, ":attribute", property);
        message = replaceAll(message, ":value", value.isString() ? value.asString() : value.dump());
        if (!params.empty()) message = replaceAll(message, ":param", params[0]);
        if (params.size() > 1) message = replaceAll(message, ":param2", params[1]);
        outMessages.push_back(message);
    }

    return ok;
}

bool Component::validate()
{
    std::vector<std::string> props;
    for (std::map<std::string, std::string>::const_iterator it = rules_.begin();
         it != rules_.end(); ++it) {
        props.push_back(it->first);
    }
    return validateOnly(props);
}

bool Component::validateOnly(const std::vector<std::string>& properties)
{
    resetValidation();
    bool allOk = true;
    for (std::size_t i = 0; i < properties.size(); ++i) {
        const std::string& name = properties[i];
        std::vector<std::string> messages;
        if (!validateValue(name, get(name), messages)) {
            allOk = false;
            for (std::size_t m = 0; m < messages.size(); ++m) addError(name, messages[m]);
        }
    }
    return allOk;
}

void Component::resetValidation()
{
    errors_.clear();
}

const std::map<std::string, std::vector<std::string>>& Component::errors() const
{
    return errors_;
}

bool Component::hasErrors() const
{
    return !errors_.empty();
}

void Component::setMessages(const std::map<std::string, std::string>& messages)
{
    messages_ = messages;
}

void Component::addError(const std::string& property, const std::string& message)
{
    errors_[property].push_back(message);
}

void Component::addComponentError(const std::string& message)
{
    errors_["component"].push_back(message);
}

// ============================================================
//  Events
// ============================================================

void Component::dispatch(const std::string& eventName, const Json& payload)
{
    Json entry = Json::object();
    entry["name"] = Json(eventName);
    if (payload.isNull()) {
        entry["params"] = Json::object();
    } else if (payload.isObject()) {
        entry["params"] = payload;
    } else {
        Json wrapped = Json::object();
        wrapped["value"] = payload;
        entry["params"] = wrapped;
    }
    dispatched_.push_back(entry);
}

void Component::dispatchLocal(const std::string& eventName, const Json& payload)
{
    dispatch(eventName, payload);
    fireListeners(eventName, payload);
}

void Component::listen(const std::string& eventName, const std::string& actionName)
{
    if (eventName.empty()) throw LiveError("nova::Live::Component::listen: khaali event naam");
    if (actionName.empty()) throw LiveError("nova::Live::Component::listen: khaali action naam");
    listeners_[eventName].push_back(actionName);
}

std::map<std::string, std::vector<std::string>> Component::listeners() const
{
    return listeners_;
}

std::size_t Component::fireListeners(const std::string& eventName, const Json& payload)
{
    std::map<std::string, std::vector<std::string>>::const_iterator it =
        listeners_.find(eventName);
    if (it == listeners_.end()) return 0;

    // copy: listener ke andar naya listener add ho to bhi safe rahe
    const std::vector<std::string> actions = it->second;
    const std::vector<Json> args(1, payload);
    std::size_t ran = 0;
    for (std::size_t i = 0; i < actions.size(); ++i) {
        ActionResult result = callAction(actions[i], args);
        if (result.ok) ++ran;
    }
    return ran;
}

std::vector<Json> Component::dispatchedEvents() const
{
    return dispatched_;
}

void Component::clearDispatchedEvents()
{
    dispatched_.clear();
}

// ============================================================
//  Identity
// ============================================================

std::string Component::id() const
{
    return id_;
}

void Component::setId(const std::string& id)
{
    id_ = id;
}

std::string Component::name() const
{
    return name_;
}

void Component::setName(const std::string& name)
{
    name_ = name;
}

std::string Component::path() const
{
    return path_;
}

void Component::setPath(const std::string& path)
{
    path_ = path;
}

std::string Component::method() const
{
    return method_;
}

void Component::setMethod(const std::string& method)
{
    method_ = method;
}

// ============================================================
//  Checksum + snapshot
// ============================================================

namespace {

// process-wide secret (function-local static = thread-safe init)
std::string& globalSecret()
{
    static std::string secret = "nova-live-default-checksum-secret";
    return secret;
}

} // namespace

void Component::setChecksumSecret(const std::string& secret)
{
    globalSecret() = secret;
}

const std::string& Component::checksumSecret()
{
    return globalSecret();
}

std::string Component::checksumOf(const Json& data, const Json& memo, const std::string& secret)
{
    // canonical text: {"data":...,"memo":...} — compact dump, keys sorted
    // (nova::Json object std::map hai, isliye dump() hamesha same text deta hai)
    Json canonical = Json::object();
    canonical["data"] = data;
    canonical["memo"] = memo;
    const std::string text = canonical.dump();

    const std::string& key = secret.empty() ? globalSecret() : secret;
    return Hmac::sha256Hex(key, text);
}

Json Component::memoJson() const
{
    Json memo = Json::object();
    memo["id"] = Json(id_);
    memo["name"] = Json(name_);
    memo["path"] = Json(path_);
    memo["method"] = Json(method_);
    if (!children_.empty()) {
        Json kids = Json::object();
        for (std::map<std::string, Json>::const_iterator it = children_.begin();
             it != children_.end(); ++it) {
            kids[it->first] = it->second;
        }
        memo["children"] = kids;
    }
    return memo;
}

Json Component::snapshotJson() const
{
    const Json data = this->data();
    const Json memo = memoJson();
    Json out = Json::object();
    out["data"] = data;
    Json memoWithChecksum = memo;
    memoWithChecksum["checksum"] = Json(checksumOf(data, memo));
    out["memo"] = memoWithChecksum;
    return out;
}

bool Component::fromSnapshot(const Json& snapshot)
{
    if (!snapshot.isObject()) {
        throw LiveError("nova::Live: snapshot ek object hona chahiye");
    }
    if (!snapshot.contains("data") || !snapshot["data"].isObject()) {
        throw LiveError("nova::Live: snapshot me \"data\" object nahi mila");
    }
    if (!snapshot.contains("memo") || !snapshot["memo"].isObject()) {
        throw LiveError("nova::Live: snapshot me \"memo\" object nahi mila");
    }

    const Json data = snapshot["data"];
    const Json memo = snapshot["memo"];
    if (!memo.contains("checksum") || !memo["checksum"].isString()) {
        throw LiveError("nova::Live: snapshot me \"memo.checksum\" nahi mila");
    }

    // checksum verify — memo me se checksum hata kar wahi canonical text
    // banate hain jo snapshotJson() banata hai.
    Json memoWithout = Json::object();
    const std::vector<std::string> memoKeys = memo.keys();
    for (std::size_t i = 0; i < memoKeys.size(); ++i) {
        if (memoKeys[i] == "checksum") continue;
        memoWithout[memoKeys[i]] = memo[memoKeys[i]];
    }
    const std::string expected = checksumOf(data, memoWithout);
    const std::string given = memo["checksum"].asString();
    if (!Hmac::equals(expected, given)) {
        throw LiveError("nova::Live: snapshot checksum mismatch — snapshot tamper hua hai "
                        "ya secret badal gaya hai");
    }

    // ab state load karo (verify ke baad hi, warna aadha-adhura state)
    resetValidation();
    clearDispatchedEvents();
    clearRedirect();

    id_ = memo.contains("id") && memo["id"].isString() ? memo["id"].asString() : id_;
    name_ = memo.contains("name") && memo["name"].isString() ? memo["name"].asString() : name_;
    path_ = memo.contains("path") && memo["path"].isString() ? memo["path"].asString() : path_;
    method_ = memo.contains("method") && memo["method"].isString() ? memo["method"].asString()
                                                                   : method_;

    children_.clear();
    if (memo.contains("children") && memo["children"].isObject()) {
        const Json kids = memo["children"];
        const std::vector<std::string> childKeys = kids.keys();
        for (std::size_t i = 0; i < childKeys.size(); ++i) {
            children_[childKeys[i]] = kids[childKeys[i]];
        }
    }

    loadData(data);      // props + computed cache saaf
    hydrate();
    return true;
}

// ============================================================
//  Children
// ============================================================

void Component::addChild(const std::string& childId, const Json& snapshotJson)
{
    if (childId.empty()) throw LiveError("nova::Live::Component::addChild: khaali child id");
    children_[childId] = snapshotJson;
}

bool Component::hasChild(const std::string& childId) const
{
    return children_.find(childId) != children_.end();
}

std::map<std::string, Json> Component::children() const
{
    return children_;
}

std::vector<Json> Component::childSnapshots() const
{
    std::vector<Json> out;
    for (std::map<std::string, Json>::const_iterator it = children_.begin();
         it != children_.end(); ++it) {
        out.push_back(it->second);
    }
    return out;
}

void Component::clearChildren()
{
    children_.clear();
}

// ============================================================
//  Redirect
// ============================================================

void Component::redirectTo(const std::string& url, bool replace)
{
    redirectUrl_ = url;
    redirectReplace_ = replace;
}

std::string Component::redirectUrl() const
{
    return redirectUrl_;
}

bool Component::redirectReplace() const
{
    return redirectReplace_;
}

void Component::clearRedirect()
{
    redirectUrl_.clear();
    redirectReplace_ = false;
}

} // namespace Live
} // namespace nova
