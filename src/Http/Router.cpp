// ============================================================
//  nova::Router — implementation
// ============================================================

#include <nova/Http/Router.hpp>

#include <algorithm>
#include <cctype>
#include <regex>

#include <nova/String/Wildcard.hpp>
#include <nova/View/View.hpp>

namespace nova {

namespace {

std::string upperCopy(const std::string& text)
{
    std::string out = text;
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

// "/a/b/" -> {"a", "b"};  "/" -> {}
std::vector<std::string> splitPath(const std::string& path)
{
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < path.size()) {
        if (path[i] == '/') {
            ++i;
            continue;
        }
        std::size_t end = path.find('/', i);
        if (end == std::string::npos) end = path.size();
        out.push_back(path.substr(i, end - i));
        i = end;
    }
    return out;
}

std::string normalizePattern(const std::string& pattern)
{
    if (pattern.empty()) return "/";
    if (pattern.front() != '/') return "/" + pattern;
    return pattern;
}

bool isParamToken(const std::string& token)
{
    return token.size() >= 3 && token.front() == '{' && token.back() == '}';
}

// "{id?}" -> name="id", kind='?';  "{id:\d+}" -> name="id", regex="\d+"
void parseParamToken(const std::string& token, std::string& name, char& kind,
                     std::string* regexOut = nullptr)
{
    name = token.substr(1, token.size() - 2);
    kind = ' ';
    std::string regexExpr;
    const std::size_t colon = name.find(':');
    if (colon != std::string::npos) {
        regexExpr = name.substr(colon + 1);
        name = name.substr(0, colon);
    }
    if (!name.empty() && (name.back() == '?' || name.back() == '*')) {
        kind = name.back();
        name.pop_back();
    }
    if (regexOut != nullptr) *regexOut = regexExpr;
}

bool matchSegments(const std::vector<std::string>& pat, std::size_t pi,
                   const std::vector<std::string>& seg, std::size_t si,
                   std::map<std::string, std::string>& params)
{
    if (pi == pat.size()) return si == seg.size();
    const std::string& token = pat[pi];

    if (isParamToken(token)) {
        std::string name;
        char kind = ' ';
        std::string regexExpr;
        parseParamToken(token, name, kind, &regexExpr);

        if (!regexExpr.empty() && kind == ' ') {
            // regex constraint: poora segment match hona chahiye
            if (si >= seg.size()) return false;
            bool matched = false;
            try {
                matched = std::regex_match(seg[si], std::regex(regexExpr));
            } catch (const std::regex_error&) {
                return false;                    // galat regex = kabhi match nahi
            }
            if (!matched) return false;
            params[name] = seg[si];
            if (matchSegments(pat, pi + 1, seg, si + 1, params)) return true;
            params.erase(name);
            return false;
        }

        if (kind == '*') {
            // baaki ka poora path (khali bhi ho sakta hai) — ye catch-all sirf last token ho sakta hai
            if (pi + 1 != pat.size()) return false;
            std::string rest;
            for (std::size_t i = si; i < seg.size(); ++i) {
                if (!rest.empty()) rest += '/';
                rest += seg[i];
            }
            params[name] = rest;
            return true;
        }
        if (kind == '?') {
            if (si < seg.size()) {
                const auto saved = params;
                params[name] = seg[si];
                if (matchSegments(pat, pi + 1, seg, si + 1, params)) return true;
                params = saved;
            }
            return matchSegments(pat, pi + 1, seg, si, params);
        }
        if (si >= seg.size()) return false;
        params[name] = seg[si];
        if (matchSegments(pat, pi + 1, seg, si + 1, params)) return true;
        params.erase(name);
        return false;
    }

    if (token == "*") {
        // glob: baaki ka poora path match (khali bhi) — sirf last token
        return pi + 1 == pat.size();
    }

    if (si >= seg.size()) return false;
    bool ok;
    if (token.find('*') != std::string::npos || token.find('?') != std::string::npos) {
        ok = Wildcard::match(token, seg[si]);
    } else {
        ok = token == seg[si];
    }
    if (!ok) return false;
    return matchSegments(pat, pi + 1, seg, si + 1, params);
}

} // namespace

// ============================================================
//  construction
// ============================================================

Router::Router() = default;

// ============================================================
//  routes add karo
// ============================================================

Router& Router::get(const std::string& pattern, Handler handler)
{
    return add("GET", pattern, std::move(handler));
}

Router& Router::post(const std::string& pattern, Handler handler)
{
    return add("POST", pattern, std::move(handler));
}

Router& Router::put(const std::string& pattern, Handler handler)
{
    return add("PUT", pattern, std::move(handler));
}

Router& Router::patch(const std::string& pattern, Handler handler)
{
    return add("PATCH", pattern, std::move(handler));
}

Router& Router::del(const std::string& pattern, Handler handler)
{
    return add("DELETE", pattern, std::move(handler));
}

Router& Router::options(const std::string& pattern, Handler handler)
{
    return add("OPTIONS", pattern, std::move(handler));
}

Router& Router::head(const std::string& pattern, Handler handler)
{
    return add("HEAD", pattern, std::move(handler));
}

Router& Router::any(const std::string& pattern, Handler handler)
{
    return add("*", pattern, std::move(handler));
}

Router& Router::add(const std::string& method, const std::string& pattern, Handler handler)
{
    Route r;
    r.method = upperCopy(method);
    const std::string full = prefix_.empty() ? normalizePattern(pattern)
                                             : normalizePattern(prefix_) + normalizePattern(pattern);
    r.pattern = full;
    r.handler = std::move(handler);
    r.middleware = groupMiddleware_;
    routes_.push_back(std::move(r));
    return *this;
}

Router& Router::view(const std::string& pattern, const std::string& viewName, const Json& data)
{
    return get(pattern, [viewName, data](const Http::Request&, Http::Response& res) {
        res = ::nova::view(viewName, data);
    });
}

Router& Router::matchMethods(const std::vector<std::string>& methods, const std::string& pattern,
                             Handler handler)
{
    for (const auto& m : methods) add(m, pattern, handler);
    return *this;
}

// ============================================================
//  last added route ki settings
// ============================================================

Router& Router::name(const std::string& routeName)
{
    if (!routes_.empty()) routes_.back().name = routeName;
    return *this;
}

Router& Router::middleware(const std::string& middlewareName)
{
    if (!routes_.empty()) routes_.back().middleware.push_back(middlewareName);
    return *this;
}

Router& Router::middleware(const std::vector<std::string>& names)
{
    if (!routes_.empty()) {
        for (const auto& n : names) routes_.back().middleware.push_back(n);
    }
    return *this;
}

Router& Router::middlewareFn(Middleware fn)
{
    if (!routes_.empty()) routes_.back().middlewareFns.push_back(std::move(fn));
    return *this;
}

Router& Router::where(const std::string& param, const std::string& wildcardPattern)
{
    if (!routes_.empty()) routes_.back().where[param] = wildcardPattern;
    return *this;
}

// ============================================================
//  global middleware
// ============================================================

Router& Router::use(const std::string& middlewareName, Middleware fn)
{
    namedMiddleware_[middlewareName] = std::move(fn);
    return *this;
}

Router& Router::use(Middleware fn)
{
    globalMiddleware_.push_back(std::move(fn));
    return *this;
}

Router& Router::use(const Http::MiddlewareDef& def)
{
    globalStages_.add(def.name, def.before, def.after);
    return *this;
}

Router& Router::useAfter(std::function<void(const Http::Request&, Http::Response&)> fn)
{
    if (fn) globalAfter_.push_back(std::move(fn));
    return *this;
}

bool Router::hasMiddleware(const std::string& middlewareName) const
{
    return namedMiddleware_.find(middlewareName) != namedMiddleware_.end();
}

// ============================================================
//  groups
// ============================================================

Router& Router::group(const std::string& prefix, const std::function<void(Router&)>& callback)
{
    return group(prefix, {}, callback);
}

Router& Router::group(const std::string& prefix, const std::vector<std::string>& middlewareNames,
                      const std::function<void(Router&)>& callback)
{
    const std::string oldPrefix = prefix_;
    const std::vector<std::string> oldMiddleware = groupMiddleware_;

    std::string added = normalizePattern(prefix);
    if (!added.empty() && added.back() == '/' && added.size() > 1) added.pop_back();
    if (added == "/") added.clear();
    prefix_ += added;
    for (const auto& m : middlewareNames) groupMiddleware_.push_back(m);

    if (callback) callback(*this);

    prefix_ = oldPrefix;
    groupMiddleware_ = oldMiddleware;
    return *this;
}

// ============================================================
//  matching
// ============================================================

bool Router::isParamSegment(const std::string& segment)
{
    return isParamToken(segment);
}

bool Router::matchPattern(const std::string& pattern, const std::string& path,
                          std::map<std::string, std::string>& params)
{
    const std::vector<std::string> pat = splitPath(pattern);
    const std::vector<std::string> seg = splitPath(path);
    std::map<std::string, std::string> out;
    const bool ok = matchSegments(pat, 0, seg, 0, out);
    if (ok) params = out;
    return ok;
}

Router::Match Router::match(const std::string& method, const std::string& path) const
{
    Match result;
    const std::string wanted = upperCopy(method);
    const std::string target = path.empty() ? "/" : path;

    for (std::size_t i = 0; i < routes_.size(); ++i) {
        const Route& r = routes_[i];
        std::map<std::string, std::string> params;
        if (!matchPattern(r.pattern, target, params)) continue;

        // where constraints
        bool allowed = true;
        for (const auto& w : r.where) {
            const auto it = params.find(w.first);
            if (it == params.end()) continue;
            if (!Wildcard::match(w.second, it->second)) {
                allowed = false;
                break;
            }
        }
        if (!allowed) continue;

        const bool methodOk = (r.method == "*" || r.method == wanted);
        if (!methodOk) {
            if (r.method != "*" &&
                std::find(result.allowedMethods.begin(), result.allowedMethods.end(), r.method)
                    == result.allowedMethods.end()) {
                result.allowedMethods.push_back(r.method);
            }
            continue;
        }

        result.found = true;
        result.routeIndex = static_cast<int>(i);
        result.params = params;
        result.pattern = r.pattern;
        return result;
    }
    return result;
}

bool Router::has(const std::string& method, const std::string& path) const
{
    return match(method, path).found;
}

// ============================================================
//  dispatch
// ============================================================

bool Router::dispatch(Http::Request& request, Http::Response& response) const
{
    Match m = match(request.method(), request.path());
    if (!m.found && request.isHead()) {
        // HEAD request ke liye GET route chalega (body Server hata dega)
        m = match("GET", request.path());
    }
    if (!m.found) return false;

    const Route& r = routes_[static_cast<std::size_t>(m.routeIndex)];
    request.setParams(m.params);

    Http::MiddlewareRun runState;
    if (!globalStages_.empty() && !globalStages_.run(request, response, runState)) return true;
    for (const auto& fn : globalMiddleware_) {
        if (fn && !fn(request, response)) return true;
    }
    for (const auto& middlewareName : r.middleware) {
        const auto it = namedMiddleware_.find(middlewareName);
        if (it == namedMiddleware_.end() || !it->second) continue;
        if (!it->second(request, response)) return true;
    }
    for (const auto& fn : r.middlewareFns) {
        if (fn && !fn(request, response)) return true;
    }

    // Middleware ne response par jo headers lagaye (jaise CORS), wo handler ke baad
    // bhi bane rahein — handler ne `res = Api::ok(...)` se response replace kiya ho
    // to bhi (Laravel jaisa behaviour).
    const std::map<std::string, std::string> middlewareHeaders = response.headers();

    if (r.handler) r.handler(request, response);

    for (const auto& h : middlewareHeaders) {
        if (!response.hasHeader(h.first)) response.setHeader(h.first, h.second);
    }
    // after hooks: handler ke baad (ETag, gzip, logging...) — registration order me
    if (!runState.entered.empty()) globalStages_.runAfter(request, response, runState);
    for (const auto& hook : globalAfter_) {
        if (hook) hook(request, response);
    }
    return true;
}

void Router::handle(Http::Request& request, Http::Response& response) const
{
    if (dispatch(request, response)) return;

    const Match m = match(request.method(), request.path());
    if (!m.allowedMethods.empty()) {
        response = Http::Response::methodNotAllowed();
        response.setAllow(m.allowedMethods);
        if (methodNotAllowedHandler_) methodNotAllowedHandler_(request, response);
        return;
    }

    response = Http::Response::notFound();
    if (notFoundHandler_) notFoundHandler_(request, response);
}

// ============================================================
//  names / url
// ============================================================

const Route* Router::route(const std::string& routeName) const
{
    for (const auto& r : routes_) {
        if (!r.name.empty() && r.name == routeName) return &r;
    }
    return nullptr;
}

bool Router::hasRoute(const std::string& routeName) const
{
    return route(routeName) != nullptr;
}

std::string Router::url(const std::string& routeName,
                        const std::map<std::string, std::string>& params) const
{
    const Route* r = route(routeName);
    if (r == nullptr) return "";

    std::string out;
    for (const std::string& token : splitPath(r->pattern)) {
        if (isParamToken(token)) {
            std::string paramName;
            char kind = ' ';
            parseParamToken(token, paramName, kind);
            const auto it = params.find(paramName);
            const bool missing = (it == params.end());
            if (missing) {
                if (kind == '?') continue;        // optional: segment chhod do
                if (kind == '*') continue;        // wildcard: khali
                return "";                        // required param nahi mila
            }
            if (it->second.empty() && (kind == '?' || kind == '*')) continue;
            if (kind == '*') {
                // slash wala path: har segment ko alag encode karo.
                // value ke shuru ka '/' hata do — warna pehla segment khali
                // banta tha aur url() "//a/b" deta tha.
                std::string value = it->second;
                std::size_t lead = 0;
                while (lead < value.size() && value[lead] == '/') ++lead;
                value.erase(0, lead);
                if (value.empty()) continue;
                out += "/";
                std::size_t start = 0;
                while (start <= value.size()) {
                    const std::size_t slash = value.find('/', start);
                    const std::string part = (slash == std::string::npos)
                                                 ? value.substr(start)
                                                 : value.substr(start, slash - start);
                    if (start > 0) out += "/";
                    out += Http::Request::urlEncode(part);
                    if (slash == std::string::npos) break;
                    start = slash + 1;
                }
            } else {
                out += "/";
                out += Http::Request::urlEncode(it->second);
            }
        } else {
            out += "/" + token;
        }
    }
    return out.empty() ? "/" : out;
}

std::string Router::route(const std::string& routeName,
                          const std::map<std::string, std::string>& params) const
{
    return url(routeName, params);
}

// ============================================================
//  route cache — dump / load
// ============================================================

std::string Router::dumpRoutes() const
{
    Json out = Json::array();
    for (const auto& r : routes_) {
        Json item = Json::object();
        item["method"] = r.method;
        item["pattern"] = r.pattern;
        item["name"] = r.name;
        Json middleware = Json::array();
        for (const auto& m : r.middleware) middleware.pushBack(Json(m));
        item["middleware"] = middleware;
        Json where = Json::object();
        for (const auto& w : r.where) where[w.first] = w.second;
        item["where"] = where;
        out.pushBack(item);
    }
    return out.dump();
}

bool Router::loadRoutes(const std::string& json, std::string* error)
{
    Json parsed;
    if (!Json::tryParse(json, parsed)) {
        if (error != nullptr) *error = "route cache ka json galat hai";
        return false;
    }
    if (!parsed.isArray()) {
        if (error != nullptr) *error = "route cache ek array hona chahiye";
        return false;
    }
    const Json list = parsed;             // const view: operator[] copy deta hai
    for (std::size_t i = 0; i < list.size(); ++i) {
        const Json item = list[i];
        if (!item.isObject()) continue;
        Route r;
        r.method = item.value("method", Json("*")).asString();
        r.pattern = item.value("pattern", Json("/")).asString();
        r.name = item.value("name", Json("")).asString();
        if (item.contains("middleware") && item["middleware"].isArray()) {
            for (const auto& m : item["middleware"]) {
                if (m.isString()) r.middleware.push_back(m.asString());
            }
        }
        if (item.contains("where") && item["where"].isObject()) {
            for (const auto& kv : item["where"].items()) {
                if (kv.second.isString()) r.where[kv.first] = kv.second.asString();
            }
        }
        routes_.push_back(std::move(r));      // handler khali: sirf matching ke liye
    }
    return true;
}

// ============================================================
//  fallbacks
// ============================================================

Router& Router::setNotFound(Handler handler)
{
    notFoundHandler_ = std::move(handler);
    return *this;
}

Router& Router::setMethodNotAllowed(Handler handler)
{
    methodNotAllowedHandler_ = std::move(handler);
    return *this;
}

// ============================================================
//  inspection
// ============================================================

const std::vector<Route>& Router::routes() const
{
    return routes_;
}

std::size_t Router::routeCount() const
{
    return routes_.size();
}

std::vector<std::string> Router::methods() const
{
    std::vector<std::string> out;
    for (const auto& r : routes_) {
        if (std::find(out.begin(), out.end(), r.method) == out.end()) out.push_back(r.method);
    }
    return out;
}

std::vector<std::string> Router::routeNames() const
{
    std::vector<std::string> out;
    for (const auto& r : routes_) {
        if (!r.name.empty()) out.push_back(r.name);
    }
    return out;
}

void Router::clear()
{
    routes_.clear();
    globalMiddleware_.clear();
    globalAfter_.clear();
    globalStages_.clear();
    namedMiddleware_.clear();
    prefix_.clear();
    groupMiddleware_.clear();
    notFoundHandler_ = nullptr;
    methodNotAllowedHandler_ = nullptr;
}

} // namespace nova
