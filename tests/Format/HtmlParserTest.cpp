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

    // ---- regression: td/th/tr ka auto close (nested nahi) ----
    {
        const HtmlNode doc = HtmlParser::parse("<table><tr><td>a<td>b<th>c<tr><td>d</table>");
        const std::size_t rows = HtmlParser::query(doc, "tr").size();
        const std::size_t cells = HtmlParser::query(doc, "td").size();
        const std::size_t heads = HtmlParser::query(doc, "th").size();
        NOVA_CHECK_EQ(rows, 2u);
        NOVA_CHECK_EQ(cells, 3u);
        NOVA_CHECK_EQ(heads, 1u);
        const auto tds = HtmlParser::query(doc, "td");
        NOVA_CHECK_STR_EQ(tds[0].innerText(), "a");
        NOVA_CHECK_STR_EQ(tds[1].innerText(), "b");
        NOVA_CHECK_STR_EQ(tds[2].innerText(), "d");
    }

    // ---- regression: quoted attribute value ke andar ka space selector nahi todta ----
    {
        const HtmlNode doc = HtmlParser::parse("<a title=\"hello world\" href=\"/x\">t</a><a title=\"bye\">u</a>");
        const std::size_t spaced = HtmlParser::query(doc, "a[title=\"hello world\"]").size();
        const std::size_t simple = HtmlParser::query(doc, "a[title=\"bye\"]").size();
        const std::size_t none = HtmlParser::query(doc, "a[title=\"nope\"]").size();
        NOVA_CHECK_EQ(spaced, 1u);
        NOVA_CHECK_EQ(simple, 1u);
        NOVA_CHECK_EQ(none, 0u);
        NOVA_CHECK_STR_EQ(HtmlParser::queryFirst(doc, "a[title=\"hello world\"]").attribute("href"), "/x");
    }

NOVA_TEST_END()
