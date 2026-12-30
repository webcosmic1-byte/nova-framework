#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Template — Blade-style template engine
//
//  Usage:
//      nova::Template tpl("views");
//      tpl.render("<h1>{{ $title }}</h1>", nova::Json::object({{"title", "Hi"}}));
//      tpl.renderNamed("home", data);          // views/home.nova (.tpl / .html bhi chalega)
//
//  Syntax:
//      {{ $name }}                 value, HTML-escaped
//      {!! $html !!}               value, raw (no escaping)
//      {{-- comment --}}           hata diya jata hai
//      @if($n > 3) ... @elseif(...) ... @else ... @endif
//      @foreach($items as $item) ... @endforeach
//      @foreach($items as $key => $value) ... @endforeach
//      @for($i = 0; $i < 5; $i++) ... @endfor
//      @while($n > 0) ... @endwhile
//      @set($x = 10)
//      @include('partial')         views/partial.nova ko isi data ke saath
//      @json($obj)                 Json dump (escaped)
//
//  Expressions (data nova::Json object se aata hai):
//      $name  $user.name  $items[0]  $loop.index  $loop.first  $loop.last
//      ==  !=  <  <=  >  >=  &&  ||  !  +  -  *  /  %  ( )
//      count($x)  length($x)  upper($x)  lower($x)  trim($x)  json($x)  empty($x)
// ============================================================

// Template ka syntax galat hai (band nahi hua @if, bad expression, ...).
class TemplateError : public std::runtime_error {
public:
    explicit TemplateError(const std::string& what) : std::runtime_error(what) {}
};

class Template {
public:
    // C++ helper: template se {{ price($amount) }} bulao
    using Helper = std::function<Json(const std::vector<Json>&)>;

private:
    std::string path_;
    // View ka apna extension: ".nova" (default), phir ".tpl", phir ".html".
    // Name me extension na ho to isi order me file dhundhi jati hai.
    std::vector<std::string> extensions_ = {".nova", ".tpl", ".html"};
    bool escape_ = true;

public:
    Template();
    explicit Template(const std::string& directory);

    // ---- config ----
    Template& setPath(const std::string& directory);
    const std::string& path() const;
    Template& setExtension(const std::string& extension);          // ek hi extension (baaki hata do)
    Template& setExtensions(const std::vector<std::string>& list);  // search order: {".nova", ".tpl", ".html"}
    const std::vector<std::string>& extensions() const;
    const std::string& extension() const;                           // pehla (main) extension
    static std::vector<std::string> defaultExtensions();            // {".nova", ".tpl", ".html"}
    Template& setEscape(bool on);                           // default true
    bool escapeEnabled() const;

    // ---- render ----
    std::string render(const std::string& source, const Json& data = Json::object()) const;
    std::string renderFile(const std::string& file, const Json& data = Json::object()) const;
    std::string renderNamed(const std::string& name, const Json& data = Json::object()) const;
    std::string filePath(const std::string& name) const;
    bool exists(const std::string& name) const;

    // ---- @csrf token ----
    // Token per-render hota hai: render data ka "_token", warna setCsrfToken()
    // se diya gaya explicit token, warna us render ke liye naya random token.
    // (Pehle ek process-wide shared token tha jo kabhi rotate nahi hota tha.)
    static void setCsrfToken(const std::string& token);   // explicit per-request injection
    static std::string csrfToken();            // explicit token, warna naya random UUID v4
    static std::string lastCsrfToken();        // aakhri render me use hua token

    // ---- missing-key warning (dev mode) ----
    // Default OFF (koi behaviour change nahi). On karo to har wo $variable jo
    // data me nahi hai record hota hai aur handler bulaya jata hai
    // (default handler: nova::Log::warn). Dono engine isi path se jate hain —
    // compiled template bhi Template::evaluateText use karta hai.
    static void setMissingKeyWarning(bool on);
    static bool missingKeyWarning();
    static void setMissingKeyHandler(std::function<void(const std::string&)> handler);
    static std::vector<std::string> missingKeys();
    static std::size_t missingKeyCount();
    static void clearMissingKeys();
    static void noteMissingKey(const std::string& key);   // internal (expression parser)

    // ---- C++ helpers (template ke andar se C++ function) ----
    static void helper(const std::string& name, Helper fn);    // {{ price($x) }} -> aapka lambda
    static bool hasHelper(const std::string& name);
    static void clearHelpers();

    // ---- expression ko bahar se chalao (compiled templates bhi isi ko use karte hain) ----
    static Json evaluate(const std::string& expression, const Json& data = Json::object());
    static std::string evaluateText(const std::string& expression, const Json& data = Json::object(),
                                    bool escape = true);
    static std::string text(const Json& value);                // Json -> display string

    // ---- static helpers ----
    static std::string escape(const std::string& text);        // & < > " '
    static std::string unescape(const std::string& text);
    static bool validate(const std::string& source, std::string* error = nullptr);
    static std::vector<std::string> variables(const std::string& source);   // $names used
    static std::string stripComments(const std::string& source);
    static bool hasDirective(const std::string& source, const std::string& directive);
};

} // namespace nova
