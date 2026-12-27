#pragma once

#include <string>
#include <string_view>

namespace nova {

// ============================================================
//  nova::Html — HTML escape / unescape
//
//  Usage:
//      nova::Html::escape("<b>Tom & Jerry</b>");
//          // "&lt;b&gt;Tom &amp; Jerry&lt;/b&gt;"
//      nova::Html::escape("He said \"hi\"");
//          // "He said &quot;hi&quot;"
//      nova::Html::unescape("&lt;b&gt;&amp;&lt;/b&gt;");   // "<b>&</b>"
//      nova::Html::unescape("&#39;");                       // "'"
//      nova::Html::unescape("&#x27;");                      // "'"
//
//  escape() ye 5 characters badalta hai: & < > " '
//  unescape() named (&amp; &lt; &gt; &quot; &#39; &apos; &nbsp; ...) aur
//  numeric (&#65; / &#x41;) dono samajhta hai. Naam jo nahi pata wo
//  waisa hi rehta hai (throw nahi hota).
// ============================================================
class Html {
public:
    static std::string escape(std::string_view text);
    static std::string escapeAttribute(std::string_view text);   // escape() jaisa hi
    static std::string unescape(std::string_view text);
};

} // namespace nova
