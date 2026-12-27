// ============================================================
//  nova::Html self-check
// ============================================================

#include <nova/Encoding/Html.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Html")

    // ---- escape ----
    NOVA_CHECK_STR_EQ(Html::escape(""), "");
    NOVA_CHECK_STR_EQ(Html::escape("plain text"), "plain text");
    NOVA_CHECK_STR_EQ(Html::escape("<b>Tom & Jerry</b>"), "&lt;b&gt;Tom &amp; Jerry&lt;/b&gt;");
    NOVA_CHECK_STR_EQ(Html::escape("He said \"hi\""), "He said &quot;hi&quot;");
    NOVA_CHECK_STR_EQ(Html::escape("it's"), "it&#39;s");
    NOVA_CHECK_STR_EQ(Html::escape("a<b>c&d\"e'f"), "a&lt;b&gt;c&amp;d&quot;e&#39;f");
    NOVA_CHECK_STR_EQ(Html::escapeAttribute("<a href=\"x\">"), "&lt;a href=&quot;x&quot;&gt;");

    // ---- unescape ----
    NOVA_CHECK_STR_EQ(Html::unescape("&lt;b&gt;Tom &amp; Jerry&lt;/b&gt;"), "<b>Tom & Jerry</b>");
    NOVA_CHECK_STR_EQ(Html::unescape("&quot;hi&quot;"), "\"hi\"");
    NOVA_CHECK_STR_EQ(Html::unescape("&#39;"), "'");
    NOVA_CHECK_STR_EQ(Html::unescape("&apos;"), "'");
    NOVA_CHECK_STR_EQ(Html::unescape("&#65;&#66;&#67;"), "ABC");        // decimal
    NOVA_CHECK_STR_EQ(Html::unescape("&#x41;&#x42;"), "AB");            // hex
    NOVA_CHECK_STR_EQ(Html::unescape("&nbsp;"), "\xc2\xa0");
    NOVA_CHECK_STR_EQ(Html::unescape("&copy;"), "\xc2\xa9");
    NOVA_CHECK_STR_EQ(Html::unescape("&euro;"), "\xe2\x82\xac");
    NOVA_CHECK_STR_EQ(Html::unescape("&rupee;"), "\xe2\x82\xb9");

    // ---- unknown entity waisa hi rehta hai ----
    NOVA_CHECK_STR_EQ(Html::unescape("&unknown;"), "&unknown;");
    NOVA_CHECK_STR_EQ(Html::unescape("Tom & Jerry"), "Tom & Jerry");
    NOVA_CHECK_STR_EQ(Html::unescape("&amp"), "&amp");                 // ';' nahi hai

    // ---- round trip ----
    {
        const std::string text = "<script>alert('xss')</script> & \"quotes\"";
        NOVA_CHECK_STR_EQ(Html::unescape(Html::escape(text)), text);
    }

    // ---- UTF-8 code point numeric entity ----
    NOVA_CHECK_STR_EQ(Html::unescape("&#x20B9;"), "\xe2\x82\xb9");    // rupee sign
    NOVA_CHECK_STR_EQ(Html::unescape("&#8377;"), "\xe2\x82\xb9");

NOVA_TEST_END()
