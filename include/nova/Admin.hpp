#pragma once

// ============================================================
//  <nova/Admin.hpp> — model description se CRUD admin panel
//
//      #include <nova/Admin.hpp>
//
//      nova::Connection db;
//      db.open("app.db");
//
//      nova::Router router;
//      nova::SessionStore sessions;
//      nova::Csrf csrf(sessions);
//
//      nova::Admin admin(db, router);
//      admin.setPrefix("/admin")
//           .setCsrf(csrf)                        // forms CSRF-protected ho jate hain
//           .setApiMode(true);                    // /admin/api/posts JSON endpoints bhi
//
//      nova::AdminResource posts("posts", "posts", "Posts");
//      posts.column("title", "Title", nova::AdminFieldType::Text).setRequired();
//      posts.column("body", "Body", nova::AdminFieldType::TextArea);
//      posts.column("status", "Status", nova::AdminFieldType::Select)
//           .setOptions({{"draft", "Draft"}, {"live", "Live"}});
//      posts.searchable({"title", "body"});
//      posts.sortable({"title", "id"});
//      posts.setPerPage(20);
//      admin.add(posts);
//
//  Jo routes ban jate hain (prefix = /admin, resource = posts):
//      GET  /admin/posts                index (paginated table + search + sort)
//      GET  /admin/posts/create         naya form
//      POST /admin/posts                store
//      GET  /admin/posts/{id}/edit      edit form
//      POST /admin/posts/{id}           update
//      POST /admin/posts/{id}/delete    destroy
//
//  API mode on ho to (JSON):
//      GET    /admin/api/posts          list  (?page=&q=&sort=&dir=)
//      POST   /admin/api/posts          create
//      GET    /admin/api/posts/{id}     show
//      PUT    /admin/api/posts/{id}     update
//      DELETE /admin/api/posts/{id}     destroy
//
//  DB ke liye nova::Connection + QueryBuilder use hote hain — sab values
//  ? binding se jaati hain, SQL me kabhi string nahi jodi jaati.
// ============================================================

#include <map>
#include <string>
#include <utility>
#include <vector>

#include <nova/Auth/Csrf.hpp>
#include <nova/Database/Connection.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Http/Response.hpp>
#include <nova/Http/Router.hpp>
#include <nova/Json/Json.hpp>

namespace nova {

// Form field ka type — HTML input aur value conversion isi se tay hota hai.
enum class AdminFieldType {
    Text,
    TextArea,
    Number,
    Email,
    Bool,
    Select,
    Date,
    Password
};

// ============================================================
//  nova::AdminColumn — ek column / form field
// ============================================================
struct AdminColumn {
    std::string name;            // database column ka naam
    std::string label;           // jo user ko dikhega
    AdminFieldType type = AdminFieldType::Text;
    bool required = false;
    bool inList = true;          // index table me dikhe?
    bool inForm = true;          // create/edit form me dikhe?
    bool editable = true;        // false = form me nahi, update me chhua nahi jayega
    std::string placeholder;
    std::vector<std::pair<std::string, std::string>> options;   // Select: (value, label)

    AdminColumn() = default;
    AdminColumn(std::string columnName, std::string columnLabel,
                AdminFieldType columnType = AdminFieldType::Text);

    AdminColumn& setRequired(bool on = true);
    AdminColumn& setOptions(std::vector<std::pair<std::string, std::string>> list);
    AdminColumn& setInList(bool on);
    AdminColumn& setInForm(bool on);
    AdminColumn& setEditable(bool on);
    AdminColumn& setPlaceholder(const std::string& text);

    bool isBool() const { return type == AdminFieldType::Bool; }
    bool isNumeric() const { return type == AdminFieldType::Number; }
};

// ============================================================
//  nova::AdminResource — ek resource (table) ka description
// ============================================================
struct AdminResource {
    std::string name;              // URL segment: "posts"
    std::string title;             // "Posts"
    std::string table;             // database table
    std::string primaryKey = "id";
    std::vector<AdminColumn> columns;
    std::vector<std::string> searchFields;     // q= kis columns me dhoondhe
    std::vector<std::string> sortFields;       // sort= kaunse columns allowed
    std::string defaultSort;                   // khaali = primaryKey
    bool defaultSortDesc = true;
    int perPage = 20;
    std::vector<std::string> middleware;       // in routes par lagne wale named middleware

    AdminResource() = default;
    AdminResource(std::string resourceName, std::string tableName, std::string resourceTitle = "");

    // column add karo aur usi column ka reference lo, taaki turant set kar sako:
    //   posts.column("title", "Title").setRequired();
    AdminColumn& column(const AdminColumn& col);
    AdminColumn& column(std::string columnName, std::string columnLabel,
                        AdminFieldType columnType = AdminFieldType::Text);
    AdminResource& searchable(const std::vector<std::string>& fields);
    AdminResource& sortable(const std::vector<std::string>& fields);
    AdminResource& setPerPage(int rows);
    AdminResource& setPrimaryKey(const std::string& key);
    AdminResource& setDefaultSort(const std::string& column, bool descending = true);
    AdminResource& setMiddleware(const std::vector<std::string>& names);

    const AdminColumn* findColumn(const std::string& columnName) const;
    // sort param validate karke column ka naam deta hai
    std::string sortColumn(const std::string& requested) const;
};

// ============================================================
//  nova::Admin — panel generator
// ============================================================
class Admin {
public:
    Admin(Connection& db, Router& router);

    // ---- config (chainable) ----
    Admin& setPrefix(const std::string& prefix);              // default "/admin"
    Admin& setTitle(const std::string& title);                // default "Nova Admin"
    Admin& setCsrf(Csrf& csrf);                               // forms CSRF-protected
    Admin& setApiMode(bool on);                               // JSON endpoints bhi banao
    Admin& setRouteMiddleware(const std::vector<std::string>& names);

    const std::string& prefix() const { return prefix_; }
    const std::string& title() const { return title_; }
    bool apiMode() const { return apiMode_; }

    // ---- resource add karo (routes turant ban jate hain) ----
    Admin& add(const AdminResource& resource);

    const std::vector<AdminResource>& resources() const { return resources_; }
    const AdminResource* findResource(const std::string& name) const;
    // router me jo routes lage: "GET /admin/posts" ki tarah
    std::vector<std::string> routePatterns() const;

    // ---- HTML handlers (seedha bhi bula sakte ho — tests ke liye) ----
    Http::Response index(const AdminResource& resource, const Http::Request& request);
    Http::Response createForm(const AdminResource& resource, const Http::Request& request);
    Http::Response store(const AdminResource& resource, const Http::Request& request);
    Http::Response editForm(const AdminResource& resource, const Http::Request& request);
    Http::Response update(const AdminResource& resource, const Http::Request& request);
    Http::Response destroy(const AdminResource& resource, const Http::Request& request);

    // ---- JSON handlers ----
    Http::Response apiIndex(const AdminResource& resource, const Http::Request& request);
    Http::Response apiShow(const AdminResource& resource, const Http::Request& request);
    Http::Response apiStore(const AdminResource& resource, const Http::Request& request);
    Http::Response apiUpdate(const AdminResource& resource, const Http::Request& request);
    Http::Response apiDestroy(const AdminResource& resource, const Http::Request& request);

    // ---- helpers (public, tests/docs me kaam aate hain) ----
    static std::string escapeHtml(const std::string& text);
    // resource ka base path: prefix + "/" + name
    std::string basePath(const AdminResource& resource) const;
    std::string apiPath(const AdminResource& resource) const;

private:
    // ek row ko JSON me
    Json rowToJson(const AdminResource& resource, const ResultSet::Row& row) const;
    std::string renderIndex(const AdminResource& resource, const ResultSet& rows, long long total,
                            int page, const std::string& search, const std::string& sortColumn,
                            bool descending, const Http::Request& request);
    std::string renderForm(const AdminResource& resource, const Json& record,
                           const std::string& action, const std::string& submitLabel,
                           const std::vector<std::string>& errors, const Http::Request& request);
    std::string fieldHtml(const AdminColumn& column, const std::string& value) const;
    // request se (form ya JSON) column ki values nikalo; galtiyan errors me
    QueryRow collectValues(const AdminResource& resource, const Http::Request& request,
                           bool creating, std::vector<std::string>& errors) const;
    std::map<std::string, std::string> inputOf(const Http::Request& request) const;
    bool csrfOk(const Http::Request& request) const;
    long long countRows(const AdminResource& resource, const std::string& search) const;
    ResultSet listRows(const AdminResource& resource, const std::string& search,
                       const std::string& sortColumn, bool descending, int limit, int offset) const;
    Http::Response formError(const AdminResource& resource, const Http::Request& request,
                             const std::vector<std::string>& errors, int status);

    Connection& db_;
    Router& router_;
    std::string prefix_ = "/admin";
    std::string title_ = "Nova Admin";
    Csrf* csrf_ = nullptr;
    bool apiMode_ = false;
    std::vector<std::string> middleware_;
    std::vector<AdminResource> resources_;
};

} // namespace nova
