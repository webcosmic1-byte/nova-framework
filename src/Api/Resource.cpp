// ============================================================
//  nova::Api::Resource — resource / transformer (implementation)
// ============================================================

#include <nova/Api/Resource.hpp>

namespace nova {
namespace Api {

Json Resource::toArray(const Json& record) const
{
    return record;
}

Resource& Resource::only(const std::vector<std::string>& fields)
{
    for (const auto& field : fields) only_.push_back(field);
    return *this;
}

Resource& Resource::only(std::initializer_list<std::string> fields)
{
    for (const auto& field : fields) only_.push_back(field);
    return *this;
}

Resource& Resource::only(const std::string& field)
{
    only_.push_back(field);
    return *this;
}

Resource& Resource::except(const std::vector<std::string>& fields)
{
    for (const auto& field : fields) except_.push_back(field);
    return *this;
}

Resource& Resource::except(std::initializer_list<std::string> fields)
{
    for (const auto& field : fields) except_.push_back(field);
    return *this;
}

Resource& Resource::except(const std::string& field)
{
    except_.push_back(field);
    return *this;
}

Resource& Resource::rename(const std::string& from, const std::string& to)
{
    rename_.emplace_back(from, to);
    return *this;
}

Resource& Resource::with(const std::string& key, const Json& value)
{
    extras_[key] = value;
    return *this;
}

Resource& Resource::with(const std::map<std::string, Json>& extras)
{
    for (const auto& item : extras) extras_[item.first] = item.second;
    return *this;
}

Resource& Resource::whenLoaded(const std::string& key, const Json& value)
{
    whenLoaded_[key] = value;
    return *this;
}

Json Resource::transform(const Json& record) const
{
    Json out = toArray(record);
    if (!out.isObject()) return out;

    // only: sirf listed fields, listed order me
    if (!only_.empty()) {
        Json picked = Json::object();
        for (const auto& field : only_) {
            if (out.contains(field)) picked[field] = out[field];
        }
        out = picked;
    }

    // except: listed fields hata do
    for (const auto& field : except_) {
        if (out.contains(field)) out.erase(field);
    }

    // rename: from -> to
    for (const auto& item : rename_) {
        if (!out.contains(item.first)) continue;
        const Json value = out[item.first];
        out.erase(item.first);
        out[item.second] = value;
    }

    // extras
    for (const auto& item : extras_) out[item.first] = item.second;
    for (const auto& item : whenLoaded_) {
        if (item.second.isNull()) continue;         // relation load nahi hua
        out[item.first] = item.second;
    }
    return out;
}

Json Resource::item(const Json& record) const
{
    return wrap(transform(record));
}

Json Resource::collection(const std::vector<Json>& records) const
{
    Json list = Json::array();
    for (const auto& record : records) list.pushBack(transform(record));
    return wrap(list);
}

Json Resource::collection(const Json& records) const
{
    if (!records.isArray()) return wrap(transform(records));
    Json list = Json::array();
    for (const auto& record : records.getArray()) list.pushBack(transform(record));
    return wrap(list);
}

Json Resource::wrap(const Json& data)
{
    Json out = Json::object();
    out["data"] = data;
    return out;
}

} // namespace Api
} // namespace nova
