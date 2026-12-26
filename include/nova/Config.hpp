#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Config — config file + .env (dot notation ke saath)
//
//  Usage:
//      nova::Config cfg;
//      cfg.loadDirectory("config");          // config/*.json -> "app", "db" sections
//      cfg.get("app.name");                  // "Nova"
//      cfg.getInt("app.port", 8080);
//      cfg.set("app.debug", true);
//
//      nova::Config::loadEnv(".env");        // KEY=VALUE lines -> process env
//      nova::Config::env("APP_NAME", "nova");// env se padho
//      cfg.get("app.name", ...)              // file me na mile to env
// ============================================================
class Config {
private:
    Json data_ = Json::object();

    static bool lookup(const Json& root, const std::string& key, Json& out);
    static Json nestValue(const std::vector<std::string>& parts, std::size_t index, const Json& value);
    static Json removeFrom(const Json& node, const std::vector<std::string>& parts, std::size_t index);

public:
    Config();
    explicit Config(const Json& data);

    // ---- load / save ----
    bool loadFile(const std::string& path, const std::string& section = "");
    bool loadDirectory(const std::string& directory);        // har .json file ek section
    bool loadText(const std::string& jsonText, const std::string& section = "");
    bool save(const std::string& path) const;
    static Config fromFile(const std::string& path);
    static Config fromText(const std::string& jsonText);
    void clear();
    void merge(const Config& other);

    // ---- dot notation ----
    bool has(const std::string& key) const;
    Json get(const std::string& key, const Json& defaultValue = Json()) const;
    std::string getString(const std::string& key, const std::string& defaultValue = "") const;
    int getInt(const std::string& key, int defaultValue = 0) const;
    double getDouble(const std::string& key, double defaultValue = 0.0) const;
    bool getBool(const std::string& key, bool defaultValue = false) const;
    std::vector<Json> getArray(const std::string& key) const;
    Json section(const std::string& name) const;             // nested object copy
    bool set(const std::string& key, const Json& value);
    bool remove(const std::string& key);
    Json all() const;
    std::vector<std::string> keys() const;                   // top-level keys
    std::size_t size() const;
    bool isEmpty() const;

    // ---- .env ----
    static std::map<std::string, std::string> parseEnv(const std::string& text);
    static bool loadEnv(const std::string& path);            // file -> process env
    static std::string env(const std::string& key, const std::string& defaultValue = "");
    static int envInt(const std::string& key, int defaultValue = 0);
    static double envDouble(const std::string& key, double defaultValue = 0.0);
    static bool envBool(const std::string& key, bool defaultValue = false);
    static bool hasEnv(const std::string& key);
    static void setEnv(const std::string& key, const std::string& value);
    static void unsetEnv(const std::string& key);
};

} // namespace nova
