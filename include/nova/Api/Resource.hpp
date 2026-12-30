#pragma once

#include <initializer_list>
#include <map>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Api {

// ============================================================
//  nova::Api::Resource — API resource / transformer
//
//  Ek record (Json) ko public shape me badalta hai. Laravel ke
//  JsonResource jaisa: subclass banao aur toArray() override karo.
//
//  Usage:
//      class UserResource : public nova::Api::Resource {
//      public:
//          nova::Json toArray(const nova::Json& record) const override {
//              return nova::Json::object({{"id", record["id"]}, {"name", record["name"]}});
//          }
//      };
//
//      UserResource r;
//      r.only({"id", "name"}).rename("name", "full_name").whenLoaded("posts", posts);
//      r.item(user);                 // {"data": {...}}
//      r.collection(users);          // {"data": [...]}
// ============================================================
class Resource {
public:
    virtual ~Resource() = default;

    // default: record jaisa hai waisa hi (subclass override karta hai)
    virtual Json toArray(const Json& record) const;

    // ---- field picking / renaming ----
    Resource& only(const std::vector<std::string>& fields);
    Resource& only(std::initializer_list<std::string> fields);   // only({"id", "name"})
    Resource& only(const std::string& field);
    Resource& except(const std::vector<std::string>& fields);
    Resource& except(std::initializer_list<std::string> fields);
    Resource& except(const std::string& field);
    Resource& rename(const std::string& from, const std::string& to);

    // ---- extras (merge) ----
    Resource& with(const std::string& key, const Json& value);
    Resource& with(const std::map<std::string, Json>& extras);
    // null / missing value ho to key lagti hi nahi ("whenLoaded")
    Resource& whenLoaded(const std::string& key, const Json& value);

    // ---- transform ----
    Json transform(const Json& record) const;          // toArray + only/except/rename + extras
    Json item(const Json& record) const;               // {"data": transform(record)}
    Json collection(const std::vector<Json>& records) const;   // {"data": [...]}
    Json collection(const Json& records) const;                 // array Json -> {"data": [...]}

    // {"data": ...} wrapper (bare value ke liye)
    static Json wrap(const Json& data);

private:
    std::vector<std::string> only_;
    std::vector<std::string> except_;
    std::vector<std::pair<std::string, std::string>> rename_;
    std::map<std::string, Json> extras_;
    std::map<std::string, Json> whenLoaded_;
};

} // namespace Api
} // namespace nova
