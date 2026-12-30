// ============================================================
//  nova::I18n — translation catalogs (Section C)
// ============================================================

#include <nova/I18n/I18n.hpp>

#include <algorithm>
#include <cctype>
#include <mutex>
#include <string>
#include <vector>

#include <nova/File/Directory.hpp>
#include <nova/Json/JsonFile.hpp>

namespace nova {
namespace {

struct Store {
    std::mutex mutex;
    std::map<std::string, Json> catalogs;
    std::string locale = "en";
    std::string fallback = "en";
};

Store& store()
{
    static Store s;
    return s;
}

// "zh_CN" / "ZH-cn" -> "zh-cn"
std::string normLocale(const std::string& tag)
{
    std::string out;
    out.reserve(tag.size());
    for (char c : tag) {
        if (c == '_') out.push_back('-');
        else out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    // spaces trim
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.front()))) out.erase(out.begin());
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
    return out;
}

std::vector<std::string> splitKey(const std::string& key)
{
    std::vector<std::string> parts;
    std::string cur;
    for (char c : key) {
        if (c == '.') {
            parts.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    parts.push_back(cur);
    return parts;
}

bool isLeaf(const Json& v)
{
    return v.isString() || v.isObject();
}

// catalog me dotted key dhoondo: pehle seedha top-level key, phir nested walk.
bool findInCatalog(const Json& catalog, const std::string& key, Json& out)
{
    if (!catalog.isObject()) return false;
    if (auto flat = catalog.find(key); flat.has_value() && isLeaf(*flat)) {
        out = *flat;
        return true;
    }
    const std::vector<std::string> parts = splitKey(key);
    if (parts.size() < 2) return false;
    // nested walk (copy-based, safe — find() value return karta hai)
    Json cur = catalog;
    for (const std::string& part : parts) {
        auto next = cur.find(part);
        if (!next.has_value()) return false;
        cur = *next;
    }
    if (!isLeaf(cur)) return false;
    out = cur;
    return true;
}

std::string valueToText(const Json& v)
{
    if (v.isString()) return v.asString();
    if (v.isNull()) return std::string();
    if (v.isBoolean()) return v.toBool() ? "true" : "false";
    return v.dump();
}

std::string pickPlural(const Json& obj, bool hasCount, long long count)
{
    const std::string zeroKey = obj.contains("zero") ? "zero" : "";
    const std::string oneKey = obj.contains("one") ? "one" : (obj.contains("singular") ? "singular" : "");
    const std::string otherKey = obj.contains("other") ? "other" : (obj.contains("plural") ? "plural" : "");
    if (hasCount) {
        if (count == 0 && !zeroKey.empty()) return valueToText(obj[zeroKey]);
        if (count == 1 && !oneKey.empty()) return valueToText(obj[oneKey]);
        if (count == -1 && !oneKey.empty()) return valueToText(obj[oneKey]);
        if (!otherKey.empty()) return valueToText(obj[otherKey]);
        if (!oneKey.empty()) return valueToText(obj[oneKey]);
    }
    if (!otherKey.empty()) return valueToText(obj[otherKey]);
    if (!oneKey.empty()) return valueToText(obj[oneKey]);
    if (!zeroKey.empty()) return valueToText(obj[zeroKey]);
    // pehla string value
    for (const std::string& k : obj.keys()) {
        const Json v = obj[k];
        if (v.isString()) return v.asString();
    }
    return std::string();
}

// inline `{a|b}` / `{zero|one|many}` forms — count ke hisaab se ek chuno.
std::string resolveForms(const std::string& text, bool hasCount, long long count)
{
    if (text.find('|') == std::string::npos) return text;
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] != '{') {
            out.push_back(text[i]);
            ++i;
            continue;
        }
        const std::size_t close = text.find('}', i + 1);
        if (close == std::string::npos) {
            out.append(text, i, std::string::npos);
            break;
        }
        const std::string body = text.substr(i + 1, close - i - 1);
        if (body.find('|') == std::string::npos) {
            // placeholder hai, form nahi — waise hi chhodo
            out.push_back(text[i]);
            ++i;
            continue;
        }
        std::vector<std::string> forms;
        std::string cur;
        for (char c : body) {
            if (c == '|') {
                forms.push_back(cur);
                cur.clear();
            } else {
                cur.push_back(c);
            }
        }
        forms.push_back(cur);

        std::size_t pick = 0;
        if (forms.size() == 1) {
            pick = 0;
        } else if (forms.size() == 2) {
            pick = (hasCount && count == 1) ? 0 : 1;
            if (!hasCount) pick = 0;
        } else {
            if (!hasCount) pick = 0;
            else if (count == 0) pick = 0;
            else if (count == 1) pick = 1;
            else pick = forms.size() - 1;
        }
        out += forms[pick];
        i = close + 1;
    }
    return out;
}

bool isIdentChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// `:name` aur `{name}` placeholders bharna.
std::string applyReplacements(const std::string& text, const Json& replacements)
{
    if (!replacements.isObject() || replacements.empty()) return text;

    auto valueFor = [&replacements](const std::string& name, std::string& out) -> bool {
        auto v = replacements.find(name);
        if (!v.has_value()) return false;
        out = valueToText(*v);
        return true;
    };

    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == ':') {
            std::size_t j = i + 1;
            while (j < text.size() && isIdentChar(text[j])) ++j;
            if (j > i + 1) {
                std::string val;
                if (valueFor(text.substr(i + 1, j - i - 1), val)) {
                    out += val;
                    i = j;
                    continue;
                }
            }
            out.push_back(text[i]);
            ++i;
            continue;
        }
        if (text[i] == '{') {
            const std::size_t close = text.find('}', i + 1);
            if (close != std::string::npos) {
                const std::string body = text.substr(i + 1, close - i - 1);
                bool plain = !body.empty();
                for (char c : body) {
                    if (!isIdentChar(c)) {
                        plain = false;
                        break;
                    }
                }
                std::string val;
                if (plain && valueFor(body, val)) {
                    out += val;
                    i = close + 1;
                    continue;
                }
            }
            out.push_back(text[i]);
            ++i;
            continue;
        }
        out.push_back(text[i]);
        ++i;
    }
    return out;
}

// ek value ko final text bana do (plural + forms + placeholders).
std::string renderValue(const Json& value, const Json& replacements)
{
    bool hasCount = false;
    long long count = 0;
    if (replacements.isObject()) {
        if (auto c = replacements.find("count"); c.has_value() && c->isNumber()) {
            hasCount = true;
            count = c->toLong();
        }
    }

    std::string text;
    if (value.isObject()) {
        text = pickPlural(value, hasCount, count);
    } else {
        text = valueToText(value);
    }
    text = resolveForms(text, hasCount, count);
    return applyReplacements(text, replacements);
}

// ek locale ke catalog me key -> text (mila ya nahi).
bool resolveIn(const std::string& locale, const std::string& key, const Json& replacements,
               std::string& out)
{
    std::lock_guard<std::mutex> lock(store().mutex);
    auto it = store().catalogs.find(locale);
    if (it == store().catalogs.end()) return false;
    Json value;
    if (!findInCatalog(it->second, key, value)) return false;
    out = renderValue(value, replacements);
    return true;
}

} // namespace

// ---------------- catalog load ----------------

void I18n::load(const std::string& locale, const Json& catalog)
{
    std::lock_guard<std::mutex> lock(store().mutex);
    store().catalogs[normLocale(locale)] = catalog;
}

bool I18n::loadFile(const std::string& locale, const std::string& path)
{
    Json catalog;
    if (!JsonFile::tryRead(path, catalog)) return false;
    load(locale, catalog);
    return true;
}

std::size_t I18n::loadDirectory(const std::string& directory)
{
    Directory dir(directory);
    if (!dir.exists()) return 0;
    std::size_t loaded = 0;
    for (const std::string& file : dir.files()) {
        const std::size_t slash = file.find_last_of("/\\");
        const std::string name = (slash == std::string::npos) ? file : file.substr(slash + 1);
        const std::size_t dot = name.find_last_of('.');
        if (dot == std::string::npos) continue;
        std::string ext = name.substr(dot);
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext != ".json") continue;
        if (loadFile(name.substr(0, dot), file)) ++loaded;
    }
    return loaded;
}

bool I18n::hasLocale(const std::string& locale)
{
    std::lock_guard<std::mutex> lock(store().mutex);
    return store().catalogs.find(normLocale(locale)) != store().catalogs.end();
}

void I18n::removeLocale(const std::string& locale)
{
    std::lock_guard<std::mutex> lock(store().mutex);
    store().catalogs.erase(normLocale(locale));
}

void I18n::clear()
{
    std::lock_guard<std::mutex> lock(store().mutex);
    store().catalogs.clear();
    store().locale = "en";
    store().fallback = "en";
}

// ---------------- locale ----------------

void I18n::setLocale(const std::string& locale)
{
    std::lock_guard<std::mutex> lock(store().mutex);
    store().locale = normLocale(locale);
}

std::string I18n::locale()
{
    std::lock_guard<std::mutex> lock(store().mutex);
    return store().locale;
}

void I18n::setDefaultLocale(const std::string& locale)
{
    std::lock_guard<std::mutex> lock(store().mutex);
    store().fallback = normLocale(locale);
}

std::string I18n::defaultLocale()
{
    std::lock_guard<std::mutex> lock(store().mutex);
    return store().fallback;
}

std::vector<std::string> I18n::availableLocales()
{
    std::lock_guard<std::mutex> lock(store().mutex);
    std::vector<std::string> out;
    out.reserve(store().catalogs.size());
    for (const auto& kv : store().catalogs) out.push_back(kv.first);
    std::sort(out.begin(), out.end());
    return out;
}

// ---------------- translate ----------------

std::string I18n::translateIn(const std::string& locale, const std::string& key,
                              const Json& replacements)
{
    std::string out;
    if (resolveIn(normLocale(locale), key, replacements, out)) return out;
    return key;
}

std::string I18n::translate(const std::string& key, const Json& replacements)
{
    std::string current;
    std::string fallback;
    {
        std::lock_guard<std::mutex> lock(store().mutex);
        current = store().locale;
        fallback = store().fallback;
    }
    std::string out;
    if (resolveIn(current, key, replacements, out)) return out;
    if (fallback != current && resolveIn(fallback, key, replacements, out)) return out;
    // aakhri fallback: default locale "en" bhi try karo
    if (current != "en" && fallback != "en" && resolveIn("en", key, replacements, out)) return out;
    return key;
}

std::string I18n::translate(const std::string& key, int count, const Json& replacements)
{
    Json merged = replacements.isObject() ? replacements : Json::object();
    merged["count"] = Json(static_cast<long long>(count));
    return translate(key, merged);
}

std::string I18n::t(const std::string& key, const Json& replacements)
{
    return translate(key, replacements);
}

bool I18n::has(const std::string& key)
{
    std::lock_guard<std::mutex> lock(store().mutex);
    for (const auto& kv : store().catalogs) {
        Json value;
        if (findInCatalog(kv.second, key, value)) return true;
    }
    return false;
}

bool I18n::lookup(const std::string& key, std::string& out)
{
    std::string current;
    std::string fallback;
    {
        std::lock_guard<std::mutex> lock(store().mutex);
        current = store().locale;
        fallback = store().fallback;
    }
    if (resolveIn(current, key, Json::object(), out)) return true;
    if (fallback != current && resolveIn(fallback, key, Json::object(), out)) return true;
    return false;
}

// ---------------- Accept-Language ----------------

std::string I18n::detectLocale(const std::string& acceptLanguage, const std::string& fallback)
{
    struct Tag {
        std::string tag;
        double q;
        std::size_t order;
    };
    std::vector<Tag> tags;
    std::size_t order = 0;
    std::size_t i = 0;
    while (i < acceptLanguage.size()) {
        std::size_t comma = acceptLanguage.find(',', i);
        if (comma == std::string::npos) comma = acceptLanguage.size();
        const std::string part = acceptLanguage.substr(i, comma - i);
        i = comma + 1;

        std::string tag;
        double q = 1.0;
        std::size_t semi = part.find(';');
        const std::string namePart = (semi == std::string::npos) ? part : part.substr(0, semi);
        for (char c : namePart) {
            if (!std::isspace(static_cast<unsigned char>(c))) tag.push_back(c);
        }
        if (semi != std::string::npos) {
            std::string params = part.substr(semi + 1);
            std::size_t qpos = params.find('q');
            if (qpos != std::string::npos) {
                std::size_t eq = params.find('=', qpos);
                if (eq != std::string::npos) {
                    std::string num;
                    for (std::size_t k = eq + 1; k < params.size(); ++k) {
                        const char c = params[k];
                        if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') num.push_back(c);
                        else break;
                    }
                    if (!num.empty()) {
                        try {
                            q = std::stod(num);
                        } catch (...) {
                            q = 1.0;
                        }
                    }
                }
            }
        }
        if (tag.empty() || tag == "*" || q <= 0.0) continue;
        tags.push_back({normLocale(tag), q, order++});
    }

    std::stable_sort(tags.begin(), tags.end(), [](const Tag& a, const Tag& b) {
        if (a.q != b.q) return a.q > b.q;
        return a.order < b.order;
    });

    std::vector<std::string> available;
    {
        std::lock_guard<std::mutex> lock(store().mutex);
        for (const auto& kv : store().catalogs) available.push_back(kv.first);
    }

    for (const Tag& t : tags) {
        for (const std::string& loc : available) {
            if (loc == t.tag) return loc;
        }
        const std::size_t dash = t.tag.find('-');
        const std::string primary = (dash == std::string::npos) ? t.tag : t.tag.substr(0, dash);
        for (const std::string& loc : available) {
            const std::size_t ldash = loc.find('-');
            const std::string lprim = (ldash == std::string::npos) ? loc : loc.substr(0, ldash);
            if (lprim == primary) return loc;
        }
    }
    return fallback;
}

// ---------------- free helpers (__("key") style) ----------------

std::string translate(const std::string& key, const Json& replacements)
{
    return I18n::translate(key, replacements);
}

std::string translate(const std::string& key, int count, const Json& replacements)
{
    return I18n::translate(key, count, replacements);
}

} // namespace nova
