#include <nova/Json/JsonPatch.hpp>

#include <nova/Json/Json.hpp>

namespace nova {

Json JsonPatch::diff(const Json& source, const Json& target)
{
    return source.diff(target);
}

Json JsonPatch::apply(const Json& document, const Json& patch)
{
    Json out = document;
    out.patch(patch);
    return out;
}

Json JsonPatch::mergePatch(const Json& document, const Json& mergePatch)
{
    Json out = document;
    out.mergePatch(mergePatch);
    return out;
}

} // namespace nova
