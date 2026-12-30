#include <nova/Grpc/Service.hpp>

#include <cctype>

namespace nova {
namespace Grpc {

namespace {

bool isAlphaNum(char c)
{
    const unsigned char u = static_cast<unsigned char>(c);
    return std::isalnum(u) != 0;
}

} // namespace

// ---- Service ----

Service::Service(std::string name) : name_(std::move(name)) {}

bool Service::isValidServiceName(const std::string& name)
{
    if (name.empty() || name.size() > 128) return false;
    if (name.front() == '.' || name.back() == '.') return false;
    bool lastDot = false;
    for (const char c : name) {
        if (c == '.') {
            if (lastDot) return false;      // "a..b" galat
            lastDot = true;
            continue;
        }
        lastDot = false;
        if (!isAlphaNum(c) && c != '_' && c != '-') return false;
    }
    return true;
}

bool Service::isValidMethodName(const std::string& name)
{
    if (name.empty() || name.size() > 128) return false;
    if (!(std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_')) return false;
    for (const char c : name) {
        if (!isAlphaNum(c) && c != '_') return false;
    }
    return true;
}

std::string Service::fullPath(const std::string& method) const
{
    return "/" + name_ + "/" + method;
}

bool Service::addMethod(const std::string& method, Handler handler)
{
    if (!isValidMethodName(method)) return false;
    if (!handler) return false;
    if (methods_.find(method) != methods_.end()) return false;   // pehle se hai
    methods_.emplace(method, std::move(handler));
    return true;
}

const Handler* Service::find(const std::string& method) const
{
    const auto it = methods_.find(method);
    if (it == methods_.end()) return nullptr;
    return &it->second;
}

std::vector<std::string> Service::methods() const
{
    std::vector<std::string> out;
    out.reserve(methods_.size());
    for (const auto& kv : methods_) out.push_back(kv.first);
    return out;
}

// ---- Registry ----

std::string Registry::makePath(const std::string& service, const std::string& method)
{
    return "/" + service + "/" + method;
}

bool Registry::splitPath(const std::string& path, std::string& service, std::string& method)
{
    if (path.size() < 3 || path[0] != '/') return false;
    const std::size_t slash = path.find('/', 1);
    if (slash == std::string::npos) return false;
    const std::string svc = path.substr(1, slash - 1);
    const std::string mth = path.substr(slash + 1);
    if (!Service::isValidServiceName(svc)) return false;
    if (!Service::isValidMethodName(mth)) return false;
    service = svc;
    method = mth;
    return true;
}

bool Registry::addMethod(const std::string& fullPath, Handler handler)
{
    if (!handler) return false;
    std::string service;
    std::string method;
    if (!splitPath(fullPath, service, method)) return false;
    if (handlers_.find(fullPath) != handlers_.end()) return false;   // duplicate

    handlers_.emplace(fullPath, std::move(handler));
    services_[service].push_back(method);
    return true;
}

bool Registry::registerService(Service service)
{
    if (!Service::isValidServiceName(service.name())) return false;
    if (services_.find(service.name()) != services_.end()) return false;   // service pehle se

    // pehle check: koi bhi method clash na kare
    const std::vector<std::string> names = service.methods();
    if (names.empty()) return false;
    for (const std::string& method : names) {
        const std::string path = service.fullPath(method);
        if (handlers_.find(path) != handlers_.end()) return false;
    }
    for (const std::string& method : names) {
        const Handler* handler = service.find(method);
        if (handler == nullptr) continue;
        handlers_.emplace(service.fullPath(method), *handler);
    }
    services_.emplace(service.name(), names);
    return true;
}

const Handler* Registry::find(const std::string& path) const
{
    const auto it = handlers_.find(path);
    if (it == handlers_.end()) return nullptr;
    return &it->second;
}

std::vector<std::string> Registry::paths() const
{
    std::vector<std::string> out;
    out.reserve(handlers_.size());
    for (const auto& kv : handlers_) out.push_back(kv.first);
    return out;
}

std::vector<std::string> Registry::serviceNames() const
{
    std::vector<std::string> out;
    out.reserve(services_.size());
    for (const auto& kv : services_) out.push_back(kv.first);
    return out;
}

std::size_t Registry::methodCount() const
{
    return handlers_.size();
}

void Registry::clear()
{
    handlers_.clear();
    services_.clear();
}

} // namespace Grpc
} // namespace nova
