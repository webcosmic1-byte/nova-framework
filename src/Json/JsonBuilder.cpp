#include <nova/Json/JsonBuilder.hpp>

namespace nova {

JsonBuilder::JsonBuilder() : value_() {}

JsonBuilder JsonBuilder::object() { return JsonBuilder(Json::object()); }
JsonBuilder JsonBuilder::array() { return JsonBuilder(Json::array()); }

JsonBuilder& JsonBuilder::set(const std::string& key, const Json& v)
{
    value_[key] = v;
    return *this;
}

JsonBuilder& JsonBuilder::add(const Json& v)
{
    value_.pushBack(v);
    return *this;
}

JsonBuilder& JsonBuilder::remove(const std::string& key)
{
    value_.erase(key);
    return *this;
}

JsonBuilder& JsonBuilder::merge(const Json& other)
{
    value_.update(other);
    return *this;
}

Json& JsonBuilder::get() { return value_; }
const Json& JsonBuilder::get() const { return value_; }
Json JsonBuilder::build() const { return value_; }

} // namespace nova
