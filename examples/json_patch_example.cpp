// ============================================================
//  examples/json_patch_example.cpp — nova::JsonPatch (RFC 6902 + RFC 7396)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_json_patch_example
//      ./build/example_json_patch_example
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonPatch.hpp>

#include <iostream>

int main()
{
    const nova::Json oldDoc = nova::Json::parse(R"({"name":"nova","version":"0.1.0","tags":["cpp"]})");
    const nova::Json newDoc = nova::Json::parse(R"({"name":"nova","version":"0.2.0","tags":["cpp","web"]})");

    // ---- diff: oldDoc -> newDoc patch ----
    const nova::Json patch = nova::JsonPatch::diff(oldDoc, newDoc);
    std::cout << "patch:\n" << patch.dump(2) << "\n";

    // ---- apply: patch lagao (naya document milta hai) ----
    const nova::Json applied = nova::JsonPatch::apply(oldDoc, patch);
    std::cout << "applied = " << applied.dump() << "\n";
    std::cout << "oldDoc  = " << oldDoc.dump() << "\n";          // badla nahi
    std::cout << "same?   = " << (applied == newDoc ? "yes" : "no") << "\n";

    // ---- haath se patch likhna (RFC 6902) ----
    const nova::Json manual = nova::Json::parse(R"([
        {"op": "replace", "path": "/version", "value": "0.3.0"},
        {"op": "add", "path": "/tags/-", "value": "json"}
    ])");
    std::cout << "manual  = " << nova::JsonPatch::apply(oldDoc, manual).dump() << "\n";

    // ---- merge patch (RFC 7396): null key delete karta hai ----
    const nova::Json mergePatch = nova::Json::parse(R"({"version":"0.2.0","deprecated":null})");
    std::cout << "merged  = " << nova::JsonPatch::mergePatch(oldDoc, mergePatch).dump() << "\n";

    // wahi kaam value par seedha:
    nova::Json doc = oldDoc;
    doc.patch(patch);
    std::cout << "doc.patch  = " << doc.dump() << "\n";
    std::cout << "doc.diff   = " << doc.diff(newDoc).dump() << "\n";

    return 0;
}
