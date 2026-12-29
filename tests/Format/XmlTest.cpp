// ============================================================
//  nova::Xml self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Xml")

    // ---- parse ----
    {
        const XmlNode root = Xml::parse(R"(<?xml version="1.0"?>
<books count="2">
  <!-- list -->
  <book id="1"><title>Nova</title></book>
  <book id="2"><title>Json</title></book>
</books>)");

        NOVA_CHECK_STR_EQ(root.name, "books");
        NOVA_CHECK_STR_EQ(root.attribute("count"), "2");
        NOVA_CHECK_TRUE(root.hasAttribute("count"));
        NOVA_CHECK_FALSE(root.hasAttribute("nope"));
        NOVA_CHECK_EQ(root.children.size(), 2u);
        NOVA_CHECK_EQ(root.childrenNamed("book").size(), 2u);
        NOVA_CHECK_STR_EQ(root.firstChild("book")->attribute("id"), "1");
    }

    // ---- XPath ----
    {
        const XmlNode root = Xml::parse(
            "<books><book id=\"1\"><title>Nova</title></book><book id=\"2\"><title>Json</title></book></books>");

        NOVA_CHECK_EQ(Xml::select(root, "/books/book").size(), 2u);
        NOVA_CHECK_EQ(Xml::select(root, "//title").size(), 2u);
        NOVA_CHECK_EQ(Xml::select(root, "/books/book[1]").size(), 1u);
        NOVA_CHECK_STR_EQ(Xml::select(root, "/books/book[1]")[0].attribute("id"), "1");

        const auto titles = Xml::selectText(root, "/books/book/title");
        NOVA_CHECK_EQ(titles.size(), 2u);
        NOVA_CHECK_STR_EQ(titles[0], "Nova");
        NOVA_CHECK_STR_EQ(titles[1], "Json");

        const auto ids = Xml::selectAttribute(root, "/books/book", "id");
        NOVA_CHECK_EQ(ids.size(), 2u);
        NOVA_CHECK_STR_EQ(ids[1], "2");

        NOVA_CHECK_EQ(Xml::select(root, "/books/nope").size(), 0u);
    }

    // ---- entities + CDATA ----
    {
        const XmlNode root = Xml::parse("<text>Tom &amp; Jerry &lt;3&gt; &#65;</text>");
        NOVA_CHECK_STR_EQ(root.text, "Tom & Jerry <3> A");

        const XmlNode cdata = Xml::parse("<text><![CDATA[a < b & c]]></text>");
        NOVA_CHECK_STR_EQ(cdata.text, "a < b & c");
    }

    // ---- dump ----
    {
        const XmlNode root = Xml::parse("<root><item id=\"1\">x</item></root>");
        const std::string text = Xml::dump(root, false);
        NOVA_CHECK_STR_EQ(text, "<root><item id=\"1\">x</item></root>");
    }
    {
        const XmlNode root = Xml::parse("<root><a>1</a></root>");
        const XmlNode again = Xml::parse(Xml::dump(root, true));
        NOVA_CHECK_STR_EQ(again.children[0].text, "1");
    }

    // ---- galat XML ----
    NOVA_CHECK_THROWS(Xml::parse("<a><b></a></b>"));
    NOVA_CHECK_THROWS(Xml::parse("<a>"));
    NOVA_CHECK_THROWS(Xml::parse("not xml"));

    // ---- regression: leading UTF-8 BOM skip hota hai ----
    {
        const XmlNode root = Xml::parse("\xEF\xBB\xBF<root><a>1</a></root>");
        NOVA_CHECK_STR_EQ(root.name, "root");
        NOVA_CHECK_STR_EQ(root.children[0].name, "a");
    }

    // ---- regression: 20 000 nested tags -> FormatError (stack overflow nahi) ----
    {
        std::string deep;
        for (int i = 0; i < 20000; ++i) deep += "<a>";
        for (int i = 0; i < 20000; ++i) deep += "</a>";
        NOVA_CHECK_THROWS(Xml::parse(deep));
        // thodi gehri (par limit ke andar) nesting abhi bhi chalti hai
        std::string shallow;
        for (int i = 0; i < 50; ++i) shallow += "<a>";
        shallow += "x";
        for (int i = 0; i < 50; ++i) shallow += "</a>";
        const XmlNode ok = Xml::parse(shallow);
        NOVA_CHECK_STR_EQ(ok.name, "a");
    }

NOVA_TEST_END()
