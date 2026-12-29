#pragma once

#include <cstddef>
#include <string>

#include <nova/Json/Json.hpp>
#include <nova/View/Template.hpp>

namespace nova {

// ============================================================
//  nova::CppTemplate — HTML ke beech me C++ (@cpp blocks)
//
//  Template (views/home.nova):
//      <h1>{{ $title }}</h1>
//      @cpp{
//          for (const auto& item : data["items"].getArray()) {
//              out += "<li>" + esc(str(item)) + "</li>";
//          }
//      }
//
//  Build ke waqt:
//      nova-tpl views/home.nova -o build/home_tpl.cpp
//      (ya C++ me: CppTemplate::compileFileToCpp("views/home.nova", options))
//
//  Generated file me ek function banta hai:
//      std::string render(const nova::Json& data)
//  Uske andar aapke paas hai:
//      out    -> std::string (jo HTML banega)
//      data   -> const nova::Json& (jo aap pass karte ho)
//      esc(s) -> HTML escape (std::string)
//      str(v) -> Json value -> display string
//
//  {{ $title }} / {!! $html !!} / {{-- comment --}} bhi chalte hain
//  (wahi Template expression engine use hota hai).
// ============================================================
struct CppTemplateOptions {
    std::string functionName = "render";
    std::string namespaceName = "";      // khali = koi namespace nahi
    std::string sourceName = "";         // comment + #line ke liye ("views/home.html")
    bool includePrologue = true;         // #include lines + lambdas
    // ---- #line directives ----
    // generated code me `#line <templateLine> "<sourceName>"` lagta hai, isliye
    // compiler ki error template file + line par dikhti hai (generated .cpp par nahi).
    bool lineDirectives = true;          // false = koi #line nahi (plain generated file)
    std::string generatedName = "nova_generated.cpp";  // tail wapas isi file par point karta hai
};

class CppTemplate {
public:
    // ---- compile ----
    static std::string compileToCpp(const std::string& source,
                                    const CppTemplateOptions& options = CppTemplateOptions());
    static std::string compileFileToCpp(const std::string& file,
                                        const CppTemplateOptions& options = CppTemplateOptions());

    // ---- checks ----
    static bool validate(const std::string& source, std::string* error = nullptr);
    static bool hasCppBlocks(const std::string& source);
    static std::size_t cppBlockCount(const std::string& source);

    // ---- helpers ----
    static std::string namespaceFromPath(const std::string& path);   // "views/home.html" -> "views_home"
    static std::string cppStringLiteral(const std::string& text);    // C++ string literal banao
};

} // namespace nova
