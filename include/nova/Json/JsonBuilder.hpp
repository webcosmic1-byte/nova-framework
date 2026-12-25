#pragma once

#include <string>
#include <utility>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::JsonBuilder — build a Json step by step
//
//      Json j = JsonBuilder::object()
//                    .set("name", "nova")
//                    .set("version", 1)
//                    .build();
//
//      Json a = JsonBuilder::array().add(1).add("two").build();
// ============================================================
class JsonBuilder {
private:
    Json value_;

    explicit JsonBuilder(Json v) : value_(std::move(v)) {}

public:
    JsonBuilder();                        // starts as null

    static JsonBuilder object();          // starts as {}
    static JsonBuilder array();           // starts as []

    JsonBuilder& set(const std::string& key, const Json& v);   // object: key -> v
    JsonBuilder& add(const Json& v);                           // array: append
    JsonBuilder& remove(const std::string& key);               // object: drop a key
    JsonBuilder& merge(const Json& other);                     // merge an object in

    Json& get();                          // the value being built
    const Json& get() const;
    Json build() const;                   // copy out
};

} // namespace nova
