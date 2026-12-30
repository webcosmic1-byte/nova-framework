// ============================================================
//  nova::Markdown self-check (Section C)
// ============================================================

#include <nova/Format/Markdown.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Markdown")

    // ---- headings ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("# Title"), "<h1>Title</h1>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("## Sub"), "<h2>Sub</h2>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("###### H6"), "<h6>H6</h6>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("####### nope"), "<p>####### nope</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("#notheading"), "<p>#notheading</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("# Bold **inside**"), "<h1>Bold <strong>inside</strong></h1>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("### Closed ###"), "<h3>Closed</h3>\n");
    }

    // ---- paragraphs ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("Hello world"), "<p>Hello world</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("one\ntwo"), "<p>one\ntwo</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("one\n\ntwo"), "<p>one</p>\n<p>two</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render(""), "");
        NOVA_CHECK_STR_EQ(Markdown::render("\n\n  \n"), "");
        NOVA_CHECK_STR_EQ(Markdown::render("a\r\nb"), "<p>a\nb</p>\n");
    }

    // ---- hard line break (2 trailing spaces / backslash) ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("one  \ntwo"), "<p>one<br>\ntwo</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("one\\\ntwo"), "<p>one<br>\ntwo</p>\n");
    }

    // ---- inline emphasis ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("**bold**"), "<p><strong>bold</strong></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("*italic*"), "<p><em>italic</em></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("***both***"), "<p><strong><em>both</em></strong></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("__bold__"), "<p><strong>bold</strong></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("_italic_"), "<p><em>italic</em></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("~~gone~~"), "<p><del>gone</del></p>\n");
        // unmatched marker literal rehta hai
        NOVA_CHECK_STR_EQ(Markdown::render("a * b"), "<p>a * b</p>\n");
        // word ke andar underscore emphasis nahi
        NOVA_CHECK_STR_EQ(Markdown::render("snake_case_name"), "<p>snake_case_name</p>\n");
        // escape
        NOVA_CHECK_STR_EQ(Markdown::render("\\*not em\\*"), "<p>*not em*</p>\n");
    }

    // ---- inline code ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("use `x = 1` here"), "<p>use <code>x = 1</code> here</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("``a ` b``"), "<p><code>a ` b</code></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("`<b>`"), "<p><code>&lt;b&gt;</code></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("`*no em*`"), "<p><code>*no em*</code></p>\n");
        // band nahi hua -> literal
        NOVA_CHECK_STR_EQ(Markdown::render("a ` b"), "<p>a ` b</p>\n");
    }

    // ---- fenced code blocks ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("```\nint x = 1;\n```"),
                          "<pre><code>int x = 1;\n</code></pre>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("```cpp\nint x = 1;\n```"),
                          "<pre><code class=\"language-cpp\">int x = 1;\n</code></pre>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("```\n<b>hi</b>\n```"),
                          "<pre><code>&lt;b&gt;hi&lt;/b&gt;\n</code></pre>\n");
        // ** and * code block me literal
        NOVA_CHECK_STR_EQ(Markdown::render("```\n**x**\n```"),
                          "<pre><code>**x**\n</code></pre>\n");
        // code block ke baad paragraph
        NOVA_CHECK_STR_EQ(Markdown::render("```\nx\n```\nafter"),
                          "<pre><code>x\n</code></pre>\n<p>after</p>\n");
        Markdown::Options opt;
        opt.codeLanguageClass = false;
        NOVA_CHECK_STR_EQ(Markdown::render("```cpp\nx\n```", opt), "<pre><code>x\n</code></pre>\n");
    }

    // ---- blockquotes ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("> quote"), "<blockquote>\n<p>quote</p>\n</blockquote>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("> one\n> two"),
                          "<blockquote>\n<p>one\ntwo</p>\n</blockquote>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("> **bold** quote"),
                          "<blockquote>\n<p><strong>bold</strong> quote</p>\n</blockquote>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("> > nested"),
                          "<blockquote>\n<blockquote>\n<p>nested</p>\n</blockquote>\n</blockquote>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("> a\n\nafter"),
                          "<blockquote>\n<p>a</p>\n</blockquote>\n<p>after</p>\n");
    }

    // ---- lists ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("- a\n- b"), "<ul>\n<li>a</li>\n<li>b</li>\n</ul>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("* a\n+ b"), "<ul>\n<li>a</li>\n<li>b</li>\n</ul>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("1. a\n2. b"), "<ol>\n<li>a</li>\n<li>b</li>\n</ol>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("3. a\n4. b"), "<ol start=\"3\">\n<li>a</li>\n<li>b</li>\n</ol>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("- **bold** item"), "<ul>\n<li><strong>bold</strong> item</li>\n</ul>\n");
        // nested
        NOVA_CHECK_STR_EQ(Markdown::render("- a\n  - b\n- c"),
                          "<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n</li>\n<li>c</li>\n</ul>\n");
        // list ke baad paragraph
        NOVA_CHECK_STR_EQ(Markdown::render("- a\n\ntext"), "<ul>\n<li>a</li>\n</ul>\n<p>text</p>\n");
    }

    // ---- links / images / autolinks ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("[Nova](https://example.com)"),
                          "<p><a href=\"https://example.com\">Nova</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[Nova](https://example.com \"site\")"),
                          "<p><a href=\"https://example.com\" title=\"site\">Nova</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[**b**](u)"), "<p><a href=\"u\"><strong>b</strong></a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("![alt](img.png)"),
                          "<p><img src=\"img.png\" alt=\"alt\"></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("![a](i.png \"t\")"),
                          "<p><img src=\"i.png\" alt=\"a\" title=\"t\"></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("<https://example.com>"),
                          "<p><a href=\"https://example.com\">https://example.com</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("<ram@example.com>"),
                          "<p><a href=\"mailto:ram@example.com\">ram@example.com</a></p>\n");
        // link text me escape
        NOVA_CHECK_STR_EQ(Markdown::render("[a & b](u?a=1&b=2)"),
                          "<p><a href=\"u?a=1&amp;b=2\">a &amp; b</a></p>\n");
        // bracket bina link -> literal
        NOVA_CHECK_STR_EQ(Markdown::render("[just text]"), "<p>[just text]</p>\n");
    }

    // ---- horizontal rule ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("---"), "<hr>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("***"), "<hr>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("___"), "<hr>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("- - -"), "<hr>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("--"), "<p>--</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("a\n\n---\n\nb"), "<p>a</p>\n<hr>\n<p>b</p>\n");
    }

    // ---- GFM tables ----
    {
        const std::string md = "| Name | Age |\n| ---- | --: |\n| Ram  | 20  |\n| Sita | 21  |\n";
        const std::string want =
            "<table>\n<thead>\n<tr><th>Name</th><th style=\"text-align:right\">Age</th></tr>\n"
            "</thead>\n<tbody>\n"
            "<tr><td>Ram</td><td style=\"text-align:right\">20</td></tr>\n"
            "<tr><td>Sita</td><td style=\"text-align:right\">21</td></tr>\n"
            "</tbody>\n</table>\n";
        NOVA_CHECK_STR_EQ(Markdown::render(md), want);

        NOVA_CHECK_STR_EQ(Markdown::render("| a | b |\n| :- | -: |\n| **x** | `y` |"),
                          "<table>\n<thead>\n<tr><th style=\"text-align:left\">a</th>"
                          "<th style=\"text-align:right\">b</th></tr>\n</thead>\n<tbody>\n"
                          "<tr><td style=\"text-align:left\"><strong>x</strong></td>"
                          "<td style=\"text-align:right\"><code>y</code></td></tr>\n"
                          "</tbody>\n</table>\n");

        // tables off -> paragraph
        Markdown::Options opt;
        opt.tables = false;
        const std::string off = Markdown::render("| a | b |\n| - | - |\n| 1 | 2 |", opt);
        NOVA_CHECK_TRUE(off.rfind("<p>", 0) == 0);

        // header ke baad table nahi (delimiter row nahi hai)
        NOVA_CHECK_STR_EQ(Markdown::render("| a | b |\n| c | d |"), "<p>| a | b |\n| c | d |</p>\n");
    }

    // ---- raw HTML escape ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("<script>alert(1)</script>"),
                          "<p>&lt;script&gt;alert(1)&lt;/script&gt;</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("5 < 6 & 7 > 2"), "<p>5 &lt; 6 &amp; 7 &gt; 2</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("<div class=\"x\">hi</div>"),
                          "<p>&lt;div class=&quot;x&quot;&gt;hi&lt;/div&gt;</p>\n");
    }

    // ---- renderToHtml alias + renderInline ----
    {
        NOVA_CHECK_STR_EQ(Markdown::renderToHtml("**b**"), Markdown::render("**b**"));
        NOVA_CHECK_STR_EQ(Markdown::renderInline("a `b` **c**"),
                          "a <code>b</code> <strong>c</strong>");
        NOVA_CHECK_STR_EQ(Markdown::renderInline("*i*"), "<em>i</em>");
    }

    // ---- options: hardBreaks ----
    {
        Markdown::Options opt;
        opt.hardBreaks = true;
        NOVA_CHECK_STR_EQ(Markdown::render("a\nb", opt), "<p>a<br>\nb</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("a\nb"), "<p>a\nb</p>\n");
    }

    // ---- mixed document ----
    {
        const std::string md = "# Title\n\nPara with **bold** and [link](u).\n\n- one\n- two\n\n"
                               "> quote\n\n```cpp\ncode();\n```\n\n---\n";
        const std::string html = Markdown::render(md);
        NOVA_CHECK_TRUE(html.find("<h1>Title</h1>") != std::string::npos);
        NOVA_CHECK_TRUE(html.find("<p>Para with <strong>bold</strong> and <a href=\"u\">link</a>.</p>") !=
                        std::string::npos);
        NOVA_CHECK_TRUE(html.find("<ul>\n<li>one</li>\n<li>two</li>\n</ul>") != std::string::npos);
        NOVA_CHECK_TRUE(html.find("<blockquote>\n<p>quote</p>\n</blockquote>") != std::string::npos);
        NOVA_CHECK_TRUE(html.find("<pre><code class=\"language-cpp\">code();\n</code></pre>") !=
                        std::string::npos);
        NOVA_CHECK_TRUE(html.find("<hr>") != std::string::npos);
    }

    // ---- pathological input (koi hang nahi) ----
    {
        const std::string many(20000, '*');
        NOVA_CHECK_TRUE(!Markdown::render(many).empty());
        const std::string manyTicks(20000, '`');
        NOVA_CHECK_TRUE(!Markdown::render(manyTicks).empty());
        const std::string manyBrackets(20000, '[');
        NOVA_CHECK_TRUE(!Markdown::render(manyBrackets).empty());
        const std::string manyPipes(5000, '|');
        NOVA_CHECK_TRUE(!Markdown::render(manyPipes).empty());
    }

NOVA_TEST_END()
