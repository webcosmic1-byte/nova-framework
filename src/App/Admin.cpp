// ============================================================
//  nova::Admin — CRUD panel generator (HTML + JSON API)
// ============================================================

#include <nova/Admin.hpp>

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include <nova/Database/QueryBuilder.hpp>

namespace nova {

namespace {

// ---- string helpers ----

std::string lowerOf(std::string text)
{
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return text;
}

bool isTrueText(const std::string& text)
{
    const std::string lower = lowerOf(text);
    return lower == "1" || lower == "true" || lower == "on" || lower == "yes";
}

std::string htmlAttr(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (char c : text) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default: out.push_back(c); break;
        }
    }
    return out;
}

// query string me safe text
std::string querySafe(const std::string& text)
{
    return Http::Request::urlEncode(text);
}

// ek column ki string value ko DB value me badlo
Value valueOf(const AdminColumn& column, const std::string& text)
{
    if (column.type == AdminFieldType::Number) {
        const char* begin = text.c_str();
        char* end = nullptr;
        const long long parsed = std::strtoll(begin, &end, 10);
        if (end == begin) {
            return Value(static_cast<long long>(0));
        }
        return Value(parsed);
    }
    if (column.isBool()) {
        return Value(static_cast<long long>(isTrueText(text) ? 1 : 0));
    }
    return Value(text);
}

// search ke LIKE clauses builder par lagao
void applySearch(QueryBuilder& query, const AdminResource& resource, const std::string& search)
{
    if (search.empty() || resource.searchFields.empty()) {
        return;
    }
    bool first = true;
    for (const std::string& field : resource.searchFields) {
        const std::string pattern = "%" + search + "%";
        if (first) {
            query.where(field, "LIKE", Value(pattern));
            first = false;
        } else {
            query.orWhere(field, "LIKE", Value(pattern));
        }
    }
}

} // namespace

// ============================================================
//  AdminColumn
// ============================================================

AdminColumn::AdminColumn(std::string columnName, std::string columnLabel, AdminFieldType columnType)
    : name(std::move(columnName)), label(std::move(columnLabel)), type(columnType)
{
}

AdminColumn& AdminColumn::setRequired(bool on)
{
    required = on;
    return *this;
}

AdminColumn& AdminColumn::setOptions(std::vector<std::pair<std::string, std::string>> list)
{
    options = std::move(list);
    return *this;
}

AdminColumn& AdminColumn::setInList(bool on)
{
    inList = on;
    return *this;
}

AdminColumn& AdminColumn::setInForm(bool on)
{
    inForm = on;
    return *this;
}

AdminColumn& AdminColumn::setEditable(bool on)
{
    editable = on;
    return *this;
}

AdminColumn& AdminColumn::setPlaceholder(const std::string& text)
{
    placeholder = text;
    return *this;
}

// ============================================================
//  AdminResource
// ============================================================

AdminResource::AdminResource(std::string resourceName, std::string tableName, std::string resourceTitle)
    : name(std::move(resourceName)), title(std::move(resourceTitle)), table(std::move(tableName))
{
    if (title.empty()) {
        title = name;
    }
    if (table.empty()) {
        table = name;
    }
}

AdminColumn& AdminResource::column(const AdminColumn& col)
{
    columns.push_back(col);
    return columns.back();
}

AdminColumn& AdminResource::column(std::string columnName, std::string columnLabel,
                                   AdminFieldType columnType)
{
    columns.emplace_back(std::move(columnName), std::move(columnLabel), columnType);
    return columns.back();
}

AdminResource& AdminResource::searchable(const std::vector<std::string>& fields)
{
    searchFields = fields;
    return *this;
}

AdminResource& AdminResource::sortable(const std::vector<std::string>& fields)
{
    sortFields = fields;
    return *this;
}

AdminResource& AdminResource::setPerPage(int rows)
{
    perPage = rows;
    return *this;
}

AdminResource& AdminResource::setPrimaryKey(const std::string& key)
{
    primaryKey = key;
    return *this;
}

AdminResource& AdminResource::setDefaultSort(const std::string& column, bool descending)
{
    defaultSort = column;
    defaultSortDesc = descending;
    return *this;
}

AdminResource& AdminResource::setMiddleware(const std::vector<std::string>& names)
{
    middleware = names;
    return *this;
}

const AdminColumn* AdminResource::findColumn(const std::string& columnName) const
{
    for (const AdminColumn& col : columns) {
        if (col.name == columnName) {
            return &col;
        }
    }
    return nullptr;
}

std::string AdminResource::sortColumn(const std::string& requested) const
{
    if (!requested.empty()) {
        if (requested == primaryKey) {
            return requested;
        }
        for (const std::string& allowed : sortFields) {
            if (allowed == requested) {
                return requested;
            }
        }
        // sortable khaali ho to sab columns allowed maan lo
        if (sortFields.empty() && findColumn(requested) != nullptr) {
            return requested;
        }
    }
    if (!defaultSort.empty()) {
        return defaultSort;
    }
    return primaryKey;
}

// ============================================================
//  Admin
// ============================================================

Admin::Admin(Connection& db, Router& router) : db_(db), router_(router) {}

Admin& Admin::setPrefix(const std::string& prefix)
{
    std::string clean = prefix;
    while (clean.size() > 1 && clean.back() == '/') {
        clean.pop_back();
    }
    if (clean.empty() || clean.front() != '/') {
        clean.insert(clean.begin(), '/');
    }
    prefix_ = clean;
    return *this;
}

Admin& Admin::setTitle(const std::string& title)
{
    if (!title.empty()) {
        title_ = title;
    }
    return *this;
}

Admin& Admin::setCsrf(Csrf& csrf)
{
    csrf_ = &csrf;
    return *this;
}

Admin& Admin::setApiMode(bool on)
{
    apiMode_ = on;
    return *this;
}

Admin& Admin::setRouteMiddleware(const std::vector<std::string>& names)
{
    middleware_ = names;
    return *this;
}

std::string Admin::basePath(const AdminResource& resource) const
{
    return prefix_ + "/" + resource.name;
}

std::string Admin::apiPath(const AdminResource& resource) const
{
    return prefix_ + "/api/" + resource.name;
}

const AdminResource* Admin::findResource(const std::string& name) const
{
    for (const AdminResource& resource : resources_) {
        if (resource.name == name) {
            return &resource;
        }
    }
    return nullptr;
}

std::vector<std::string> Admin::routePatterns() const
{
    std::vector<std::string> out;
    for (const Route& route : router_.routes()) {
        out.push_back(route.method + " " + route.pattern);
    }
    return out;
}

Admin& Admin::add(const AdminResource& resource)
{
    AdminResource r = resource;
    if (r.table.empty()) {
        r.table = r.name;
    }
    if (r.title.empty()) {
        r.title = r.name;
    }
    if (r.primaryKey.empty()) {
        r.primaryKey = "id";
    }
    if (r.perPage <= 0) {
        r.perPage = 20;
    }

    const std::string base = basePath(r);
    const std::string idRoute = base + "/{id}";
    const std::vector<std::string> mw = r.middleware.empty() ? middleware_ : r.middleware;

    // nova::Router me name()/middleware() "last added route" par lagta hai, isliye
    // har route ke turant baad hi uska naam aur middleware set karte hain.
    auto finish = [this, &mw](const std::string& routeName) {
        router_.name(routeName);
        if (!mw.empty()) {
            router_.middleware(mw);
        }
    };

    // ---- HTML ----
    router_.get(base, [this, r](const Http::Request& request, Http::Response& response) {
        response = index(r, request);
    });
    finish("admin." + r.name + ".index");

    router_.get(base + "/create", [this, r](const Http::Request& request, Http::Response& response) {
        response = createForm(r, request);
    });
    finish("admin." + r.name + ".create");

    router_.post(base, [this, r](const Http::Request& request, Http::Response& response) {
        response = store(r, request);
    });
    finish("admin." + r.name + ".store");

    router_.get(idRoute + "/edit", [this, r](const Http::Request& request, Http::Response& response) {
        response = editForm(r, request);
    });
    finish("admin." + r.name + ".edit");

    router_.post(idRoute, [this, r](const Http::Request& request, Http::Response& response) {
        response = update(r, request);
    });
    finish("admin." + r.name + ".update");

    router_.post(idRoute + "/delete", [this, r](const Http::Request& request, Http::Response& response) {
        response = destroy(r, request);
    });
    finish("admin." + r.name + ".destroy");

    // ---- JSON API ----
    if (apiMode_) {
        const std::string api = apiPath(r);
        const std::string apiId = api + "/{id}";

        router_.get(api, [this, r](const Http::Request& request, Http::Response& response) {
            response = apiIndex(r, request);
        });
        finish("admin.api." + r.name + ".index");

        router_.post(api, [this, r](const Http::Request& request, Http::Response& response) {
            response = apiStore(r, request);
        });
        finish("admin.api." + r.name + ".store");

        router_.get(apiId, [this, r](const Http::Request& request, Http::Response& response) {
            response = apiShow(r, request);
        });
        finish("admin.api." + r.name + ".show");

        router_.put(apiId, [this, r](const Http::Request& request, Http::Response& response) {
            response = apiUpdate(r, request);
        });
        finish("admin.api." + r.name + ".update");

        router_.del(apiId, [this, r](const Http::Request& request, Http::Response& response) {
            response = apiDestroy(r, request);
        });
        finish("admin.api." + r.name + ".destroy");
    }


    resources_.push_back(r);
    return *this;
}

// ---- HTML handlers ----

Http::Response Admin::index(const AdminResource& resource, const Http::Request& request)
{
    int page = request.queryInt("page", 1);
    if (page < 1) {
        page = 1;
    }
    const std::string search = request.queryParam("q");
    const std::string sort = resource.sortColumn(request.queryParam("sort"));
    bool descending = resource.defaultSortDesc;
    const std::string dir = request.queryParam("dir");
    if (dir == "asc") {
        descending = false;
    } else if (dir == "desc") {
        descending = true;
    }

    const int perPage = resource.perPage > 0 ? resource.perPage : 20;
    const long long total = countRows(resource, search);
    const long long maxPage = total <= 0 ? 1 : (total + perPage - 1) / perPage;
    if (page > static_cast<int>(maxPage)) {
        page = static_cast<int>(maxPage);
    }
    const int offset = (page - 1) * perPage;

    const ResultSet rows = listRows(resource, search, sort, descending, perPage, offset);
    const std::string html = renderIndex(resource, rows, total, page, search, sort, descending, request);
    return Http::Response::html(html);
}

Http::Response Admin::createForm(const AdminResource& resource, const Http::Request& request)
{
    std::vector<std::string> noErrors;
    const std::string html = renderForm(resource, Json::object(), basePath(resource),
                                         "Create", noErrors, request);
    return Http::Response::html(html);
}

Http::Response Admin::store(const AdminResource& resource, const Http::Request& request)
{
    if (!csrfOk(request)) {
        return Http::Response::jsonError(419, "CSRF token mismatch");
    }
    std::vector<std::string> errors;
    const QueryRow values = collectValues(resource, request, true, errors);
    if (!errors.empty()) {
        return formError(resource, request, errors, 422);
    }
    try {
        db_.table(resource.table).insert(values);
    } catch (const std::exception& error) {
        errors.push_back(std::string("Database error: ") + error.what());
        return formError(resource, request, errors, 500);
    }
    return Http::Response::redirect(basePath(resource), 302);
}

Http::Response Admin::editForm(const AdminResource& resource, const Http::Request& request)
{
    const std::string id = request.param("id");
    ResultSet found;
    try {
        found = db_.table(resource.table).where(resource.primaryKey, Value(id)).limit(1).get();
    } catch (const std::exception& error) {
        return Http::Response::serverError(std::string("Database error: ") + error.what());
    }
    if (found.empty()) {
        return Http::Response::notFound(resource.title + " not found");
    }
    const Json record = rowToJson(resource, found.row(0));
    std::vector<std::string> noErrors;
    const std::string html = renderForm(resource, record,
                                         basePath(resource) + "/" + id, "Save", noErrors, request);
    return Http::Response::html(html);
}

Http::Response Admin::update(const AdminResource& resource, const Http::Request& request)
{
    if (!csrfOk(request)) {
        return Http::Response::jsonError(419, "CSRF token mismatch");
    }
    const std::string id = request.param("id");
    std::vector<std::string> errors;
    const QueryRow values = collectValues(resource, request, false, errors);
    if (!errors.empty()) {
        return formError(resource, request, errors, 422);
    }
    try {
        db_.table(resource.table).where(resource.primaryKey, Value(id)).update(values);
    } catch (const std::exception& error) {
        errors.push_back(std::string("Database error: ") + error.what());
        return formError(resource, request, errors, 500);
    }
    return Http::Response::redirect(basePath(resource), 302);
}

Http::Response Admin::destroy(const AdminResource& resource, const Http::Request& request)
{
    if (!csrfOk(request)) {
        return Http::Response::jsonError(419, "CSRF token mismatch");
    }
    const std::string id = request.param("id");
    try {
        db_.table(resource.table).where(resource.primaryKey, Value(id)).remove();
    } catch (const std::exception& error) {
        return Http::Response::serverError(std::string("Database error: ") + error.what());
    }
    return Http::Response::redirect(basePath(resource), 302);
}

// ---- JSON handlers ----

Http::Response Admin::apiIndex(const AdminResource& resource, const Http::Request& request)
{
    int page = request.queryInt("page", 1);
    if (page < 1) {
        page = 1;
    }
    const std::string search = request.queryParam("q");
    const std::string sort = resource.sortColumn(request.queryParam("sort"));
    bool descending = resource.defaultSortDesc;
    const std::string dir = request.queryParam("dir");
    if (dir == "asc") {
        descending = false;
    } else if (dir == "desc") {
        descending = true;
    }
    const int perPage = request.queryInt("per_page", resource.perPage > 0 ? resource.perPage : 20);
    const long long total = countRows(resource, search);
    const int offset = (page - 1) * (perPage > 0 ? perPage : 20);

    const ResultSet rows = listRows(resource, search, sort, descending, perPage > 0 ? perPage : 20, offset);

    Json items = Json::array();
    for (std::size_t i = 0; i < rows.rowCount(); ++i) {
        items.pushBack(rowToJson(resource, rows.row(i)));
    }

    Json body = Json::object();
    body["success"] = true;
    body["resource"] = resource.name;
    body["total"] = total;
    body["page"] = static_cast<long long>(page);
    body["per_page"] = static_cast<long long>(perPage > 0 ? perPage : 20);
    body["data"] = items;
    return Http::Response::json(body);
}

Http::Response Admin::apiShow(const AdminResource& resource, const Http::Request& request)
{
    const std::string id = request.param("id");
    ResultSet found;
    try {
        found = db_.table(resource.table).where(resource.primaryKey, Value(id)).limit(1).get();
    } catch (const std::exception& error) {
        return Http::Response::jsonError(500, std::string("Database error: ") + error.what());
    }
    if (found.empty()) {
        return Http::Response::jsonError(404, resource.title + " not found");
    }
    Json body = Json::object();
    body["success"] = true;
    body["data"] = rowToJson(resource, found.row(0));
    return Http::Response::json(body);
}

Http::Response Admin::apiStore(const AdminResource& resource, const Http::Request& request)
{
    if (!csrfOk(request)) {
        return Http::Response::jsonError(419, "CSRF token mismatch");
    }
    std::vector<std::string> errors;
    const QueryRow values = collectValues(resource, request, true, errors);
    if (!errors.empty()) {
        Json body = Json::object();
        body["success"] = false;
        body["message"] = "Validation failed";
        Json list = Json::array();
        for (const std::string& error : errors) {
            list.pushBack(error);
        }
        body["errors"] = list;
        return Http::Response::json(body, 422);
    }
    long long id = 0;
    try {
        id = db_.table(resource.table).insert(values);
    } catch (const std::exception& error) {
        return Http::Response::jsonError(500, std::string("Database error: ") + error.what());
    }
    Json body = Json::object();
    body["success"] = true;
    body["id"] = id;
    return Http::Response::json(body, 201);
}

Http::Response Admin::apiUpdate(const AdminResource& resource, const Http::Request& request)
{
    if (!csrfOk(request)) {
        return Http::Response::jsonError(419, "CSRF token mismatch");
    }
    const std::string id = request.param("id");
    std::vector<std::string> errors;
    const QueryRow values = collectValues(resource, request, false, errors);
    if (!errors.empty()) {
        return Http::Response::jsonError(422, errors.front());
    }
    long long affected = 0;
    try {
        affected = db_.table(resource.table).where(resource.primaryKey, Value(id)).update(values);
    } catch (const std::exception& error) {
        return Http::Response::jsonError(500, std::string("Database error: ") + error.what());
    }
    if (affected == 0) {
        return Http::Response::jsonError(404, resource.title + " not found");
    }
    Json body = Json::object();
    body["success"] = true;
    body["updated"] = affected;
    return Http::Response::json(body);
}

Http::Response Admin::apiDestroy(const AdminResource& resource, const Http::Request& request)
{
    if (!csrfOk(request)) {
        return Http::Response::jsonError(419, "CSRF token mismatch");
    }
    const std::string id = request.param("id");
    long long removed = 0;
    try {
        removed = db_.table(resource.table).where(resource.primaryKey, Value(id)).remove();
    } catch (const std::exception& error) {
        return Http::Response::jsonError(500, std::string("Database error: ") + error.what());
    }
    if (removed == 0) {
        return Http::Response::jsonError(404, resource.title + " not found");
    }
    Json body = Json::object();
    body["success"] = true;
    body["deleted"] = removed;
    return Http::Response::json(body);
}

// ---- helpers ----

std::string Admin::escapeHtml(const std::string& text)
{
    return htmlAttr(text);
}

bool Admin::csrfOk(const Http::Request& request) const
{
    if (csrf_ == nullptr) {
        return true;                  // CSRF configure nahi kiya — check nahi
    }
    if (Csrf::isSafeMethod(request.method())) {
        return true;
    }
    return csrf_->verifyRequest(request);
}

long long Admin::countRows(const AdminResource& resource, const std::string& search) const
{
    QueryBuilder query = db_.table(resource.table);
    applySearch(query, resource, search);
    return query.count();
}

ResultSet Admin::listRows(const AdminResource& resource, const std::string& search,
                          const std::string& sortColumn, bool descending, int limit, int offset) const
{
    QueryBuilder query = db_.table(resource.table);
    applySearch(query, resource, search);
    query.orderBy(sortColumn, descending ? QueryBuilder::Order::Desc : QueryBuilder::Order::Asc);
    if (limit > 0) {
        query.limit(static_cast<std::size_t>(limit));
    }
    if (offset > 0) {
        query.offset(static_cast<std::size_t>(offset));
    }
    return query.get();
}

Json Admin::rowToJson(const AdminResource& resource, const ResultSet::Row& row) const
{
    Json out = Json::object();
    // primary key
    try {
        const Value& key = row.get(resource.primaryKey);
        if (key.isNull()) {
            out[resource.primaryKey] = Json();
        } else if (key.isInt()) {
            out[resource.primaryKey] = Json(static_cast<long long>(key.toInt()));
        } else {
            out[resource.primaryKey] = Json(key.toText());
        }
    } catch (const std::exception&) {
        // column result me nahi hai — chhod do
    }
    for (const AdminColumn& column : resource.columns) {
        try {
            const Value& value = row.get(column.name);
            if (value.isNull()) {
                out[column.name] = Json();
            } else if (column.isNumeric()) {
                out[column.name] = Json(static_cast<long long>(value.toInt()));
            } else if (column.isBool()) {
                out[column.name] = Json(static_cast<long long>(value.toInt()) != 0);
            } else {
                out[column.name] = Json(value.toText());
            }
        } catch (const std::exception&) {
            out[column.name] = Json();
        }
    }
    return out;
}

std::map<std::string, std::string> Admin::inputOf(const Http::Request& request) const
{
    std::map<std::string, std::string> out;
    if (request.isJson()) {
        Json body;
        if (request.tryJson(body) && body.isObject()) {
            for (const std::string& key : body.keys()) {
                const Json& value = body[key];
                if (value.isString()) {
                    out[key] = value.asString();
                } else if (value.isBoolean()) {
                    out[key] = value.toBool() ? "1" : "0";
                } else if (value.isNull()) {
                    out[key] = "";
                } else if (value.isPrimitive()) {
                    out[key] = value.dump();
                }
            }
        }
        return out;
    }
    return request.form();
}

QueryRow Admin::collectValues(const AdminResource& resource, const Http::Request& request,
                              bool creating, std::vector<std::string>& errors) const
{
    const std::map<std::string, std::string> input = inputOf(request);
    QueryRow values;
    for (const AdminColumn& column : resource.columns) {
        if (!column.inForm || !column.editable) {
            continue;                       // form me nahi, isliye DB ko bhi nahi chhute
        }
        std::string text;
        auto it = input.find(column.name);
        if (it != input.end()) {
            text = it->second;
        }
        if (column.required && !column.isBool() && text.empty()) {
            errors.push_back(column.label + " zaroori hai");
            continue;
        }
        if (column.type == AdminFieldType::Number && column.required && text.empty()) {
            errors.push_back(column.label + " zaroori hai");
            continue;
        }
        if (column.type == AdminFieldType::Email && !text.empty() && text.find('@') == std::string::npos) {
            errors.push_back(column.label + " ek valid email nahi hai");
            continue;
        }
        if (column.type == AdminFieldType::Select && !text.empty() && !column.options.empty()) {
            bool known = false;
            for (const auto& option : column.options) {
                if (option.first == text) {
                    known = true;
                    break;
                }
            }
            if (!known) {
                errors.push_back(column.label + " ki value list me nahi hai");
                continue;
            }
        }
        (void)creating;
        values.emplace_back(column.name, valueOf(column, text));
    }
    return values;
}

Http::Response Admin::formError(const AdminResource& resource, const Http::Request& request,
                                const std::vector<std::string>& errors, int status)
{
    if (request.isJson()) {
        Json body = Json::object();
        body["success"] = false;
        body["message"] = errors.empty() ? "Validation failed" : errors.front();
        Json list = Json::array();
        for (const std::string& error : errors) {
            list.pushBack(error);
        }
        body["errors"] = list;
        return Http::Response::json(body, status);
    }
    const Json record = Json::object();
    const std::string html = renderForm(resource, record, basePath(resource), "Save", errors, request);
    return Http::Response::html(html, status);
}

// ---- HTML ----

std::string Admin::fieldHtml(const AdminColumn& column, const std::string& value) const
{
    const std::string id = "f-" + column.name;
    std::ostringstream out;

    if (column.type == AdminFieldType::TextArea) {
        out << "<textarea id=\"" << htmlAttr(id) << "\" name=\"" << htmlAttr(column.name)
            << "\" rows=\"4\"" << (column.required ? " required" : "") << ">"
            << htmlAttr(value) << "</textarea>";
        return out.str();
    }

    if (column.type == AdminFieldType::Select) {
        out << "<select id=\"" << htmlAttr(id) << "\" name=\"" << htmlAttr(column.name) << "\""
            << (column.required ? " required" : "") << ">";
        if (!column.required) {
            out << "<option value=\"\">--</option>";
        }
        for (const auto& option : column.options) {
            out << "<option value=\"" << htmlAttr(option.first) << "\""
                << (option.first == value ? " selected" : "") << ">" << htmlAttr(option.second)
                << "</option>";
        }
        out << "</select>";
        return out.str();
    }

    if (column.isBool()) {
        out << "<input id=\"" << htmlAttr(id) << "\" type=\"checkbox\" name=\"" << htmlAttr(column.name)
            << "\" value=\"1\"" << (isTrueText(value) || value == "1" ? " checked" : "") << ">";
        return out.str();
    }

    std::string type = "text";
    switch (column.type) {
    case AdminFieldType::Number: type = "number"; break;
    case AdminFieldType::Email: type = "email"; break;
    case AdminFieldType::Date: type = "date"; break;
    case AdminFieldType::Password: type = "password"; break;
    default: type = "text"; break;
    }

    out << "<input id=\"" << htmlAttr(id) << "\" type=\"" << type << "\" name=\"" << htmlAttr(column.name)
        << "\" value=\"" << htmlAttr(column.type == AdminFieldType::Password ? std::string() : value) << "\"";
    if (!column.placeholder.empty()) {
        out << " placeholder=\"" << htmlAttr(column.placeholder) << "\"";
    }
    if (column.required) {
        out << " required";
    }
    out << ">";
    return out.str();
}

std::string Admin::renderForm(const AdminResource& resource, const Json& record,
                              const std::string& action, const std::string& submitLabel,
                              const std::vector<std::string>& errors, const Http::Request& request)
{
    std::ostringstream out;
    out << "<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">";
    out << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
    out << "<title>" << htmlAttr(submitLabel + " " + resource.title) << " — " << htmlAttr(title_)
        << "</title>";
    out << "<style>body{font-family:system-ui,sans-serif;margin:2rem;max-width:48rem}"
           "label{display:block;margin:.75rem 0 .25rem;font-weight:600}"
           "input,select,textarea{width:100%;padding:.4rem;box-sizing:border-box}"
           ".err{background:#fee;border:1px solid #c00;padding:.5rem;margin-bottom:1rem}"
           "button{margin-top:1rem;padding:.5rem 1rem}</style>";
    out << "</head><body>";
    out << "<p><a href=\"" << htmlAttr(basePath(resource)) << "\">&larr; " << htmlAttr(resource.title)
        << "</a></p>";
    out << "<h1>" << htmlAttr(submitLabel + " " + resource.title) << "</h1>";

    if (!errors.empty()) {
        out << "<div class=\"err\"><ul>";
        for (const std::string& error : errors) {
            out << "<li>" << htmlAttr(error) << "</li>";
        }
        out << "</ul></div>";
    }

    out << "<form method=\"post\" action=\"" << htmlAttr(action) << "\">";
    if (csrf_ != nullptr) {
        out << csrf_->csrfFieldFor(request);
    }
    for (const AdminColumn& column : resource.columns) {
        if (!column.inForm || !column.editable) {
            continue;
        }
        std::string value;
        if (record.isObject() && record.contains(column.name)) {
            const Json& cell = record[column.name];
            if (cell.isString()) {
                value = cell.asString();
            } else if (cell.isBoolean()) {
                value = cell.toBool() ? "1" : "0";
            } else if (cell.isPrimitive()) {
                value = cell.dump();
            }
        }
        out << "<div class=\"field\"><label for=\"f-" << htmlAttr(column.name) << "\">"
            << htmlAttr(column.label) << (column.required ? " *" : "") << "</label>";
        out << fieldHtml(column, value);
        out << "</div>";
    }
    out << "<button type=\"submit\">" << htmlAttr(submitLabel) << "</button>";
    out << "</form>";
    out << "</body></html>";
    return out.str();
}

std::string Admin::renderIndex(const AdminResource& resource, const ResultSet& rows, long long total,
                               int page, const std::string& search, const std::string& sortColumn,
                               bool descending, const Http::Request& request)
{
    const std::string base = basePath(resource);
    const int perPage = resource.perPage > 0 ? resource.perPage : 20;
    const long long pages = total <= 0 ? 1 : (total + perPage - 1) / perPage;

    // table me dikhne wale columns: pehle primary key, phir baaki
    std::vector<std::string> listColumns;
    listColumns.push_back(resource.primaryKey);
    for (const AdminColumn& column : resource.columns) {
        if (column.inList && column.name != resource.primaryKey) {
            listColumns.push_back(column.name);
        }
    }

    std::string csrfField;
    if (csrf_ != nullptr) {
        csrfField = csrf_->csrfFieldFor(request);
    }

    std::ostringstream out;
    out << "<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">";
    out << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
    out << "<title>" << htmlAttr(resource.title) << " — " << htmlAttr(title_) << "</title>";
    out << "<style>body{font-family:system-ui,sans-serif;margin:2rem}"
           "table{border-collapse:collapse;width:100%}th,td{border:1px solid #ddd;padding:.4rem;text-align:left}"
           "th{background:#f4f4f4}form.inline{display:inline}</style>";
    out << "</head><body>";
    out << "<h1>" << htmlAttr(resource.title) << "</h1>";
    out << "<p><a href=\"" << htmlAttr(base + "/create") << "\">+ New</a></p>";

    // search
    out << "<form method=\"get\" action=\"" << htmlAttr(base) << "\">";
    out << "<input type=\"search\" name=\"q\" value=\"" << htmlAttr(search) << "\" placeholder=\"Search\">";
    out << "<button type=\"submit\">Search</button></form>";

    // table
    out << "<table><thead><tr>";
    for (const std::string& name : listColumns) {
        const AdminColumn* column = resource.findColumn(name);
        const std::string label = column == nullptr ? name : column->label;
        bool canSort = name == resource.primaryKey ||
                       std::find(resource.sortFields.begin(), resource.sortFields.end(), name) !=
                           resource.sortFields.end();
        out << "<th>";
        if (canSort) {
            const bool nextDesc = (sortColumn == name) ? !descending : true;
            out << "<a href=\"" << htmlAttr(base + "?sort=" + querySafe(name) + "&dir=" +
                                             (nextDesc ? "desc" : "asc"))
                << "\">" << htmlAttr(label) << "</a>";
        } else {
            out << htmlAttr(label);
        }
        out << "</th>";
    }
    out << "<th>Actions</th></tr></thead><tbody>";

    for (std::size_t i = 0; i < rows.rowCount(); ++i) {
        const ResultSet::Row row = rows.row(i);
        const std::string id = row.getString(resource.primaryKey);
        out << "<tr>";
        for (const std::string& name : listColumns) {
            std::string cell;
            try {
                cell = row.getString(name);
            } catch (const std::exception&) {
                cell = "";
            }
            out << "<td>" << htmlAttr(cell) << "</td>";
        }
        out << "<td>";
        out << "<a href=\"" << htmlAttr(base + "/" + querySafe(id) + "/edit") << "\">Edit</a> ";
        out << "<form class=\"inline\" method=\"post\" action=\"" << htmlAttr(base + "/" + querySafe(id) + "/delete")
            << "\">" << csrfField << "<button type=\"submit\">Delete</button></form>";
        out << "</td></tr>";
    }
    if (rows.rowCount() == 0) {
        out << "<tr><td colspan=\"" << (listColumns.size() + 1) << "\">Koi record nahi.</td></tr>";
    }
    out << "</tbody></table>";

    // pagination
    out << "<p>" << total << " record — page " << page << " / " << pages;
    const std::string extra = (search.empty() ? std::string() : "&q=" + querySafe(search)) +
                              "&sort=" + querySafe(sortColumn) + "&dir=" + (descending ? "desc" : "asc");
    if (page > 1) {
        out << " <a href=\"" << htmlAttr(base + "?page=" + std::to_string(page - 1) + extra) << "\">Prev</a>";
    }
    if (page < pages) {
        out << " <a href=\"" << htmlAttr(base + "?page=" + std::to_string(page + 1) + extra) << "\">Next</a>";
    }
    out << "</p>";
    out << "</body></html>";
    return out.str();
}

} // namespace nova
