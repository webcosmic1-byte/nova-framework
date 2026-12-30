#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <nova/Grpc/Metadata.hpp>
#include <nova/Grpc/Status.hpp>

namespace nova {
namespace Grpc {

// ============================================================
//  nova::Grpc::Service + Registry — method kaun chalayega
//
//  gRPC me method ka address aisa hota hai:
//      /pkg.Service/Method
//  Service ka naam "pkg.Service" (dots allowed, lowercase), method ka naam
//  "Method" (PascalCase). Registry poore path ko handler se jodti hai.
//
//  Handler ka shape:
//      Status handler(const std::string& requestBytes,   // protobuf bytes
//                     std::string& responseBytes,        // protobuf bytes
//                     const Metadata& metadata)
//  requestBytes/responseBytes payload hain — framing nova khud karta hai.
//
//  Usage:
//      nova::Grpc::Registry registry;
//      nova::Grpc::Service svc("nova.echo.Echo");
//      svc.addMethod("Say", [](const std::string& in, std::string& out,
//                              const nova::Grpc::Metadata&) {
//          out = in;
//          return nova::Grpc::Status::success();
//      });
//      registry.registerService(std::move(svc));
//      const nova::Grpc::Handler* h = registry.find("/nova.echo.Echo/Say");
// ============================================================
using Handler = std::function<Status(const std::string& requestBytes, std::string& responseBytes,
                                     const Metadata& metadata)>;

class Service {
public:
    Service() = default;
    explicit Service(std::string name);

    const std::string& name() const { return name_; }

    // method add karo. naam galat ho ya pehle se ho to false.
    bool addMethod(const std::string& method, Handler handler);

    // method naam se dhoondo (full path nahi)
    const Handler* find(const std::string& method) const;

    bool hasMethod(const std::string& method) const { return find(method) != nullptr; }

    // "/pkg.Service/Method"
    std::string fullPath(const std::string& method) const;

    std::vector<std::string> methods() const;
    std::size_t methodCount() const { return methods_.size(); }

    // "pkg.Service" — letters, digits, '.', '_' aur '-'; khaali nahi
    static bool isValidServiceName(const std::string& name);
    // "Method" — pehla char letter ya '_' (dots allowed nahi)
    static bool isValidMethodName(const std::string& name);

private:
    std::string name_;
    std::map<std::string, Handler> methods_;
};

class Registry {
public:
    // poori service ek saath. naam galat/duplicate ya koi method clash -> false
    bool registerService(Service service);

    // seedha full path se: "/pkg.Service/Method"
    bool addMethod(const std::string& fullPath, Handler handler);

    // path se handler dhoondo (kuch na mile to nullptr)
    const Handler* find(const std::string& path) const;

    bool hasMethod(const std::string& path) const { return find(path) != nullptr; }

    std::vector<std::string> paths() const;
    std::vector<std::string> serviceNames() const;
    std::size_t serviceCount() const { return services_.size(); }
    std::size_t methodCount() const;

    void clear();

    static std::string makePath(const std::string& service, const std::string& method);
    // "/pkg.Service/Method" -> "pkg.Service" + "Method"; galat path par false
    static bool splitPath(const std::string& path, std::string& service, std::string& method);

private:
    std::map<std::string, Handler> handlers_;   // full path -> handler
    std::map<std::string, std::vector<std::string>> services_;
};

} // namespace Grpc
} // namespace nova
