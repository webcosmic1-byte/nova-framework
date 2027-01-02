// ============================================================
//  nova::Markdown link-scheme regression tests (bug-report finding 6)
//
//  Pehle `[x](javascript:alert(1))` seedha `<a href="javascript:alert(1)">`
//  ban jata tha — raw HTML to escape hota hai par link ka scheme check nahi.
//  Ab scheme allow-list hai: http / https / mailto / tel aur relative URL
//  allowed, baaki sab block (aur blocked link ka sirf text render hota hai).
// ============================================================

#include <nova/Format/Markdown.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Markdown link scheme")

    // ---- javascript: aur doosre khatarnak schemes block ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("[x](javascript:alert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](JAVASCRIPT:alert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](JaVaScRiPt:alert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](javascript:void(0))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](data:text/html,<script>alert(1)</script>)"),
                          "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](vbscript:msgbox(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](file:///etc/passwd)"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](blob:https://e.com/1)"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](chrome://settings)"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](javascript:alert(1) \"title\")"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("see [click me](javascript:alert(1)) now"),
                          "<p>see click me now</p>\n");
    }

    // ---- obfuscation: whitespace, control chars, entities, percent-encoding ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("[x](  javascript:alert(1)  )"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](java&#115;cript:alert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](javascript&#58;alert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](&#x6a;avascript:alert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](javascript&colon;alert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](javascript%3Aalert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](java\001script:alert(1))"), "<p>x</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](<javascript:alert(1)>)"), "<p>x</p>\n");

        // tab URL ko tod deta hai -> sirf "java" bacha, wo bhi safe hai
        const std::string tabbed = Markdown::render("[x](java\tscript:alert(1))");
        NOVA_CHECK_TRUE(tabbed.find("javascript") == std::string::npos);
        NOVA_CHECK_TRUE(tabbed.find("script:") == std::string::npos);

        // newline wala payload bhi kahin javascript: nahi banata
        const std::string lined = Markdown::render("[x](java\nscript:alert(1))");
        NOVA_CHECK_TRUE(lined.find("javascript") == std::string::npos);
        NOVA_CHECK_TRUE(lined.find("href=\"java") == std::string::npos);
    }

    // ---- allowed schemes ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("[x](https://example.com)"),
                          "<p><a href=\"https://example.com\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](http://example.com/a?b=1#c)"),
                          "<p><a href=\"http://example.com/a?b=1#c\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](HTTPS://EXAMPLE.COM/p)"),
                          "<p><a href=\"HTTPS://EXAMPLE.COM/p\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](mailto:ram@example.com)"),
                          "<p><a href=\"mailto:ram@example.com\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](tel:+911234567890)"),
                          "<p><a href=\"tel:+911234567890\">x</a></p>\n");
    }

    // ---- relative URLs (koi scheme nahi) allowed ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("[x](/path)"),
                          "<p><a href=\"/path\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](#frag)"),
                          "<p><a href=\"#frag\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](?q=1)"),
                          "<p><a href=\"?q=1\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](path/to/page)"),
                          "<p><a href=\"path/to/page\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](u)"), "<p><a href=\"u\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](/a:b)"),
                          "<p><a href=\"/a:b\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](?a=b:c)"),
                          "<p><a href=\"?a=b:c\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](path/to:file)"),
                          "<p><a href=\"path/to:file\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](//cdn.example.com/a.js)"),
                          "<p><a href=\"//cdn.example.com/a.js\">x</a></p>\n");
    }

    // ---- blocked link me label ka inline markdown aur title bachta hai ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("[**bold**](javascript:alert(1))"),
                          "<p><strong>bold</strong></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[a `b` c](javascript:alert(1))"),
                          "<p>a <code>b</code> c</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("[x](javascript:alert(1) \"tip\")"), "<p>x</p>\n");
    }

    // ---- image ka src bhi allow-list se guzarta hai ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("![alt](img.png)"),
                          "<p><img src=\"img.png\" alt=\"alt\"></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("![alt](/static/a.png \"t\")"),
                          "<p><img src=\"/static/a.png\" alt=\"alt\" title=\"t\"></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("![alt](javascript:alert(1))"), "<p>alt</p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("![a<b>](javascript:alert(1))"),
                          "<p>a&lt;b&gt;</p>\n");
    }

    // ---- autolink par koi asar nahi ----
    {
        NOVA_CHECK_STR_EQ(Markdown::render("<https://example.com>"),
                          "<p><a href=\"https://example.com\">https://example.com</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("<javascript:alert(1)>"),
                          "<p>&lt;javascript:alert(1)&gt;</p>\n");
    }

    // ---- opt-out: allowUnsafeUrls = true par purana behaviour ----
    {
        Markdown::Options opt;
        opt.allowUnsafeUrls = true;
        NOVA_CHECK_STR_EQ(Markdown::render("[x](javascript:alert(1))", opt),
                          "<p><a href=\"javascript:alert(1)\">x</a></p>\n");
        NOVA_CHECK_STR_EQ(Markdown::render("![alt](javascript:alert(1))", opt),
                          "<p><img src=\"javascript:alert(1)\" alt=\"alt\"></p>\n");
    }

NOVA_TEST_END()
