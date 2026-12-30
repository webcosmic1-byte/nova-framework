// ============================================================
//  nova::Config — implementation
// ============================================================

#include <nova/Config.hpp>

#include <cstdlib>
#include <fstream>
#include <sstream>

#include <nova/File/FileSystem.hpp>

namespace nova {

namespace {

std::vector<std::string> splitKey(const std::string& key)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= key.size()) {
        const std::size_t dot = key.find('.', start);
        const std::string part = (dot == std::string::npos)
                                     ? key.substr(start)
                                     : key.substr(start, dot - start);
        if (!part.empty()) parts.push_back(part);
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return parts;
}

std::string trimCopy(const std::string& text)
{
    std::size_t b = 0;
    std::size_t e = text.size();
    while (b < e && std::isspace(static_cast<unsigned char>(text[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(text[e - 1]))) --e;
    return text.substr(b, e - b);
}

std::string lowerCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

} // namespace

// ============================================================
//  node helpers
// ============================================================

// "app.db.host" -> node. Json ke const operator[] copy deta hai,
// isliye poora rasta value se chalta hai.
bool Config::lookup(const Json& root, const std::string& key, Json& out)
{
    const std::vector<std::string> parts = splitKey(key);
    if (parts.empty()) return false;
    Json current = root;
    for (const std::string& part : parts) {
        if (!current.isObject() || !current.contains(part)) return false;
        current = current[part];
    }
    out = current;
    return true;
}

// {"a": {"b": {"c": value}}}
Json Config::nestValue(const std::vector<std::string>& parts, std::size_t index, const Json& value)
{
    if (index >= parts.size()) return value;
    Json obj = Json::object();
    obj[parts[index]] = nestValue(parts, index + 1, value);
    return obj;
}

// copy me se ek key hata do (nested bhi)
Json Config::removeFrom(const Json& node, const std::vector<std::string>& parts, std::size_t index)
{
    if (!node.isObject() || index >= parts.size()) return node;
    Json out = node;
    if (index + 1 == parts.size()) {
        out.erase(parts[index]);
        return out;
    }
    if (!out.contains(parts[index])) return out;
    out[parts[index]] = removeFrom(out[parts[index]], parts, index + 1);
    return out;
}

// ============================================================
//  construction
// ============================================================

Config::Config() : data_(Json::object()) {}

Config::Config(const Json& data) : data_(data.isObject() ? data : Json::object()) {}

// ============================================================
//  load / save
// ============================================================

bool Config::loadFile(const std::string& path, const std::string& section)
{
    if (!FileSystem::exists(path)) return false;
    const std::string text = FileSystem::readAll(path);
    return loadText(text, section);
}

bool Config::loadText(const std::string& jsonText, const std::string& section)
{
    Json parsed;
    if (!Json::tryParse(jsonText, parsed)) return false;
    if (!parsed.isObject()) return false;
    if (section.empty()) {
        for (const auto& item : parsed.items()) data_[item.first] = item.second;
    } else {
        data_[section] = parsed;
    }
    return true;
}

bool Config::loadDirectory(const std::string& directory)
{
    if (!FileSystem::exists(directory) || !FileSystem::isDirectory(directory)) return false;
    bool any = false;
    const auto entries = FileSystem::list(directory);
    for (const auto& entry : entries) {
        // entry ek path string hai: "config/app.json"
        const std::size_t slash = entry.find_last_of("/\\");
        const std::string name = (slash == std::string::npos) ? entry : entry.substr(slash + 1);
        if (name.size() < 5 || name.substr(name.size() - 5) != ".json") continue;
        const std::string section = name.substr(0, name.size() - 5);
        if (loadFile(entry, section)) any = true;
    }
    return any;
}

bool Config::save(const std::string& path) const
{
    try {
        FileSystem::writeAll(path, data_.dump(2));
        return true;
    } catch (...) {
        return false;
    }
}

Config Config::fromFile(const std::string& path)
{
    Config cfg;
    cfg.loadFile(path);
    return cfg;
}

Config Config::fromText(const std::string& jsonText)
{
    Config cfg;
    cfg.loadText(jsonText);
    return cfg;
}

void Config::clear()
{
    data_ = Json::object();
}

void Config::merge(const Config& other)
{
    if (other.data_.isObject()) data_.update(other.data_);
}

// ============================================================
//  dot notation
// ============================================================

bool Config::has(const std::string& key) const
{
    Json out;
    return lookup(data_, key, out);
}

Json Config::get(const std::string& key, const Json& defaultValue) const
{
    Json out;
    return lookup(data_, key, out) ? out : defaultValue;
}

std::string Config::getString(const std::string& key, const std::string& defaultValue) const
{
    Json node;
    if (!lookup(data_, key, node)) return defaultValue;
    if (node.isString()) return node.asString();
    if (node.isNull()) return defaultValue;
    return node.dump();
}

int Config::getInt(const std::string& key, int defaultValue) const
{
    Json node;
    if (!lookup(data_, key, node)) return defaultValue;
    if (node.isNumber()) {
        // out-of-range number par Json::toInt throw karta hai — getter ko default dena chahiye
        try { return node.toInt(); } catch (...) { return defaultValue; }
    }
    if (node.isString()) {
        // strict: "42abc" -> default (Str::toInt jaisa), std::stoi 42 de deta tha
        try {
            const std::string text = node.asString();
            std::size_t used = 0;
            const int v = std::stoi(text, &used);
            return used == text.size() ? v : defaultValue;
        } catch (...) {
            return defaultValue;
        }
    }
    return defaultValue;
}

double Config::getDouble(const std::string& key, double defaultValue) const
{
    Json node;
    if (!lookup(data_, key, node)) return defaultValue;
    if (node.isNumber()) return node.toDouble();
    if (node.isString()) {
        try {
            const std::string text = node.asString();
            std::size_t used = 0;
            const double v = std::stod(text, &used);
            return used == text.size() ? v : defaultValue;   // "1.5MB" -> default
        } catch (...) {
            return defaultValue;
        }
    }
    return defaultValue;
}

bool Config::getBool(const std::string& key, bool defaultValue) const
{
    Json node;
    if (!lookup(data_, key, node)) return defaultValue;
    if (node.isBoolean()) return node.toBool();
    if (node.isNumber()) return node.toDouble() != 0.0;
    if (node.isString()) {
        // case-insensitive: "TRUE"/"Yes"/"ON" bhi true (envBool/queryBool jaisa)
        const std::string text = lowerCopy(node.asString());
        if (text == "1" || text == "true" || text == "yes" || text == "on") return true;
        if (text == "0" || text == "false" || text == "no" || text == "off" || text.empty()) return false;
        return defaultValue;   // pehle "maybe" bhi false de deta tha, default ignore karke
    }
    return defaultValue;
}

std::vector<Json> Config::getArray(const std::string& key) const
{
    Json node;
    if (!lookup(data_, key, node) || !node.isArray()) return {};
    return node.getArray();
}

Json Config::section(const std::string& name) const
{
    return get(name, Json::object());
}

bool Config::set(const std::string& key, const Json& value)
{
    const std::vector<std::string> parts = splitKey(key);
    if (parts.empty()) return false;
    // update() objects ko recursively merge karta hai -> beech ke siblings bache rehte hain
    data_.update(nestValue(parts, 0, value));
    return true;
}

bool Config::remove(const std::string& key)
{
    const std::vector<std::string> parts = splitKey(key);
    if (parts.empty() || !has(key)) return false;
    data_ = removeFrom(data_, parts, 0);
    return true;
}

Json Config::all() const
{
    return data_;
}

std::vector<std::string> Config::keys() const
{
    return data_.isObject() ? data_.keys() : std::vector<std::string>{};
}

std::size_t Config::size() const
{
    return data_.isObject() ? data_.size() : 0;
}

bool Config::isEmpty() const
{
    return size() == 0;
}

// ============================================================
//  .env
// ============================================================

std::map<std::string, std::string> Config::parseEnv(const std::string& text)
{
    std::map<std::string, std::string> out;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string trimmed = trimCopy(line);
        if (trimmed.empty() || trimmed[0] == '#') continue;
        std::string work = trimmed;
        if (work.rfind("export ", 0) == 0) work = trimCopy(work.substr(7));
        const std::size_t eq = work.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trimCopy(work.substr(0, eq));
        std::string value = trimCopy(work.substr(eq + 1));
        if (key.empty()) continue;
        // quotes hatao; quoted value ke baad inline comment ho to bhi quote
        // strip ho jaye (pehle quote aur comment mutually exclusive the)
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'')) {
            const char quote = value.front();
            // escaped quote ko skip karte hue closing quote dhoondo (KEY="say \"hi\"")
            std::size_t close = std::string::npos;
            for (std::size_t i = 1; i < value.size(); ++i) {
                if (quote == '"' && value[i] == '\\' && i + 1 < value.size()) { ++i; continue; }
                if (value[i] == quote) { close = i; break; }
            }
            std::string inner = (close == std::string::npos) ? value.substr(1) : value.substr(1, close - 1);
            // escapes unescape: \" \' \\ \n \t
            std::string un;
            un.reserve(inner.size());
            for (std::size_t i = 0; i < inner.size(); ++i) {
                if (inner[i] == '\\' && i + 1 < inner.size()) {
                    const char nx = inner[++i];
                    if (nx == 'n') un += '\n';
                    else if (nx == 't') un += '\t';
                    else if (nx == 'r') un += '\r';
                    else un += nx;
                } else {
                    un += inner[i];
                }
            }
            value = un;
        } else {
            // inline comment: "value # comment"
            const std::size_t hash = value.find(" #");
            if (hash != std::string::npos) value = trimCopy(value.substr(0, hash));
        }
        out[key] = value;
    }
    return out;
}

bool Config::loadEnv(const std::string& path)
{
    if (!FileSystem::exists(path)) return false;
    const auto values = parseEnv(FileSystem::readAll(path));
    for (const auto& item : values) setEnv(item.first, item.second);
    return true;
}

std::string Config::env(const std::string& key, const std::string& defaultValue)
{
    const char* value = std::getenv(key.c_str());
    return value == nullptr ? defaultValue : std::string(value);
}

int Config::envInt(const std::string& key, int defaultValue)
{
    const char* value = std::getenv(key.c_str());
    if (value == nullptr || *value == '\0') return defaultValue;
    try {
        // strict: "42abc" -> default (getInt jaisa), std::stoi 42 de deta tha
        const std::string text(value);
        std::size_t used = 0;
        const int v = std::stoi(text, &used);
        return used == text.size() ? v : defaultValue;
    } catch (...) {
        return defaultValue;
    }
}

double Config::envDouble(const std::string& key, double defaultValue)
{
    const char* value = std::getenv(key.c_str());
    if (value == nullptr || *value == '\0') return defaultValue;
    try {
        // strict: "1.5MB" -> default (getDouble jaisa)
        const std::string text(value);
        std::size_t used = 0;
        const double v = std::stod(text, &used);
        return used == text.size() ? v : defaultValue;
    } catch (...) {
        return defaultValue;
    }
}

bool Config::envBool(const std::string& key, bool defaultValue)
{
    const char* value = std::getenv(key.c_str());
    if (value == nullptr) return defaultValue;
    // getBool()/Map::getBool() case-insensitive hain — envBool bhi wahi hona
    // chahiye ("True"/"YES"/"On" pehle chup-chaap default de deta tha).
    const std::string text = lowerCopy(value);
    if (text == "1" || text == "true" || text == "yes" || text == "on") return true;
    if (text == "0" || text == "false" || text == "no" || text == "off" || text.empty()) return false;
    return defaultValue;
}

bool Config::hasEnv(const std::string& key)
{
    return std::getenv(key.c_str()) != nullptr;
}

void Config::setEnv(const std::string& key, const std::string& value)
{
    // Khali value = "set nahi hai" — Windows par _putenv_s(key, "") variable ko
    // hata deta hai, POSIX par setenv khali value rakhta hai. Dono par ek jaisa
    // behaviour rakhne ke liye khali value ko unset maano.
    if (value.empty()) {
        unsetEnv(key);
        return;
    }
#if defined(_WIN32)
    _putenv_s(key.c_str(), value.c_str());
#else
    ::setenv(key.c_str(), value.c_str(), 1);
#endif
}

void Config::unsetEnv(const std::string& key)
{
#if defined(_WIN32)
    _putenv_s(key.c_str(), "");
#else
    ::unsetenv(key.c_str());
#endif
}

} // namespace nova
