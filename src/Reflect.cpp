// ============================================================
//  src/Reflect.cpp — reflection ke non-template helpers
//
//  Templates header me hain (include/nova/Reflect.hpp); yahan wo
//  kaam hai jo har type ke liye ek hi baar chahiye: FieldInfo banana,
//  naam se field dhundhna, aur Json -> field likhna (error wrap karke).
// ============================================================

#include <nova/Reflect.hpp>

namespace nova {
namespace Reflect {

FieldInfo detail::makeField(std::string name, std::string typeName, std::size_t offset,
                            std::size_t size, Json (*getJson)(const void*),
                            void (*setJson)(void*, const Json&),
                            void (*toBinary)(const void*, std::string&),
                            bool (*fromBinary)(void*, const std::string&))
{
    FieldInfo info;
    info.name = std::move(name);
    info.typeName = std::move(typeName);
    info.offset = offset;
    info.size = size;
    info.getJson = getJson;
    info.setJson = setJson;
    info.toBinary = toBinary;
    info.fromBinary = fromBinary;
    return info;
}

const FieldInfo& findField(const std::vector<FieldInfo>& list, const std::string& name)
{
    for (const FieldInfo& f : list) {
        if (f.name == name) return f;
    }
    // Galti me available fields bata dete hain — debug me kaam aata hai.
    std::string known;
    for (const FieldInfo& f : list) {
        if (!known.empty()) known += ", ";
        known += f.name;
    }
    throw ReflectError("nova::Reflect: '" + name + "' naam ka field nahi hai (hai: [" + known + "])");
}

void applyJson(const FieldInfo& field, void* obj, const Json& value)
{
    if (field.setJson == nullptr) {
        throw ReflectError("nova::Reflect: field '" + field.name + "' me setter nahi hai");
    }
    try {
        field.setJson(obj, value);
    } catch (const ReflectError&) {
        throw;   // andar se aaya hua ReflectError waisa hi jaane do
    } catch (const std::exception& e) {
        throw ReflectError("nova::Reflect: field '" + field.name + "' (" + field.typeName +
                           ") me Json set nahi hua: " + e.what());
    }
}

} // namespace Reflect
} // namespace nova
