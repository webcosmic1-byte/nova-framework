#pragma once

#include <string>

#include <nova/Http/Response.hpp>
#include <nova/Json/Json.hpp>
#include <nova/View/Template.hpp>

namespace nova {

// ============================================================
//  nova::View — ek template + uska data
//
//  Usage:
//      nova::View::setPath("views");                 // folder jahan .nova templates hain
//      nova::View page("home");                      // views/home.nova (.tpl / .html bhi chalega)
//      page.with("title", "Nova").with("items", items);
//      std::string html = page.render();
//      nova::Http::Response res = page.toResponse(); // 200 + text/html
//
//  Shared data (har view me milta hai):
//      nova::View::share("appName", "My Site");
// ============================================================
class View {
private:
    std::string name_;
    Json data_;

    static Template& engine();
    static Json& sharedData();

public:
    View();
    explicit View(const std::string& name);
    View(const std::string& name, const Json& data);

    static View make(const std::string& name, const Json& data = Json::object());

    // ---- data ----
    View& with(const std::string& key, const Json& value);
    View& with(const Json& data);
    View& set(const std::string& key, const Json& value);     // with() ka doosra naam
    View& without(const std::string& key);
    View& clearData();
    bool has(const std::string& key) const;
    Json get(const std::string& key, const Json& defaultValue = Json()) const;
    const Json& data() const;
    std::size_t dataCount() const;
    const std::string& name() const;
    View& setName(const std::string& name);

    // ---- shared data ----
    static void share(const std::string& key, const Json& value);
    static void share(const Json& data);
    static void clearShared();
    static Json shared();

    // ---- config ----
    static void setPath(const std::string& directory);
    static std::string path();
    static void setExtension(const std::string& extension);
    static Template& templateEngine();
    static void reset();                                     // path + shared sab default

    // ---- render ----
    std::string render() const;
    std::string render(const Template& templateEngine) const;
    Http::Response toResponse(int status = 200) const;       // text/html
    bool exists() const;
};

// Route handler me seedha:  res = nova::view("home", {{"title", "Nova"}});
Http::Response view(const std::string& name, const Json& data = Json::object());

} // namespace nova
