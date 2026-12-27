// ============================================================
//  nova::HtmlParser self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::HtmlParser")

    {
        const HtmlNode doc = HtmlParser::parse(R"(
<!DOCTYPE html>
<html>
<body>
  <div class="card big" id="main">
    <h1 id="title">Nova</h1>
    <a href="/docs">Docs</a>
    <a href="https://example.com">Example</a>
  </div>
</body>
</html>)");

        NOVA_CHECK_EQ(HtmlParser::query(doc, "a").size(), 2u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "a[href]").size(), 2u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "a[href=/docs]").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "div.card").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "div.big").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "div.small").size(), 0u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "#title").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "div.card h1").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "div > h1").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "body > h1").size(), 0u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "a, h1").size(), 3u);

        NOVA_CHECK_STR_EQ(HtmlParser::queryFirst(doc, "h1#title").innerText(), "Nova");
        NOVA_CHECK_STR_EQ(HtmlParser::queryFirst(doc, "a[href]").attribute("href"), "/docs");
    }

    // ---- entities + void tags ----
    {
        const HtmlNode doc = HtmlParser::parse("<p>Tom &amp; Jerry<br>line2</p><img src=\"a.png\">");
        NOVA_CHECK_STR_EQ(doc.children[0].text, "Tom & Jerryline2");   // text parent par jama hota hai
        NOVA_CHECK_STR_EQ(doc.children[0].innerText(), "Tom & Jerryline2");
        NOVA_CHECK_EQ(HtmlParser::query(doc, "br").size(), 1u);
        NOVA_CHECK_EQ(HtmlParser::query(doc, "img").size(), 1u);
        NOVA_CHECK_STR_EQ(HtmlParser::queryFirst(doc, "img").attribute("src"), "a.png");
    }

    // ---- unquoted attributes + implicit close ----
    {
        const HtmlNode doc = HtmlParser::parse("<ul><li>one<li>two</ul>");
        NOVA_CHECK_EQ(HtmlParser::query(doc, "li").size(), 2u);
        NOVA_CHECK_STR_EQ(HtmlParser::query(doc, "li")[1].innerText(), "two");
    }

    // ---- script content ----
    {
        const HtmlNode doc = HtmlParser::parse("<div><script>if (a < b) { x(); }</script></div>");
        NOVA_CHECK_STR_EQ(HtmlParser::queryFirst(doc, "script").text, "if (a < b) { x(); }");
    }

    // ---- class list ----
    {
        const HtmlNode doc = HtmlParser::parse("<p class=\"a b c\">x</p>");
        const HtmlNode p = HtmlParser::queryFirst(doc, "p");
        NOVA_CHECK_TRUE(p.hasClass("b"));
        NOVA_CHECK_FALSE(p.hasClass("d"));
    }

NOVA_TEST_END()
