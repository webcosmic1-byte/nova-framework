#pragma once

namespace nova {

class Json;

// ============================================================
//  nova::JsonPatch — RFC 6902 JSON Patch + RFC 7396 merge patch
//
//      Json patch = JsonPatch::diff(oldDoc, newDoc);   // make a patch
//      Json fixed = JsonPatch::apply(oldDoc, patch);   // apply it (copy)
//      Json merged = JsonPatch::mergePatch(oldDoc, mergePatch);
//
//  The same work can also be done on the value itself:
//  Json::diff(), Json::patch(), Json::mergePatch().
// ============================================================
class JsonPatch {
public:
    // JSON Patch document (array of "op" objects) that turns source into target.
    static Json diff(const Json& source, const Json& target);

    // Applies a JSON Patch and returns a new document (document is not changed).
    static Json apply(const Json& document, const Json& patch);

    // RFC 7396 merge patch: null deletes a key, everything else replaces.
    static Json mergePatch(const Json& document, const Json& mergePatch);
};

} // namespace nova
