// ============================================================
//  nova::Uri / QueryString / Mime self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Uri / QueryString / Mime")

    // ---- Uri ----
    {
        const Uri uri = Uri::parse("https://user@example.com:8080/docs/index.html?a=1&b=2#top");
        NOVA_CHECK_STR_EQ(uri.scheme, "https");
        NOVA_CHECK_STR_EQ(uri.userinfo, "user");
        NOVA_CHECK_STR_EQ(uri.host, "example.com");
        NOVA_CHECK_EQ(uri.port, 8080);
        NOVA_CHECK_STR_EQ(uri.path, "/docs/index.html");
        NOVA_CHECK_STR_EQ(uri.query, "a=1&b=2");
        NOVA_CHECK_STR_EQ(uri.fragment, "top");
        NOVA_CHECK_TRUE(uri.isAbsolute());
        NOVA_CHECK_STR_EQ(uri.toString(), "https://user@example.com:8080/docs/index.html?a=1&b=2#top");
        NOVA_CHECK_STR_EQ(uri.authority(), "user@example.com:8080");
    }
    {
        const Uri uri = Uri::parse("http://example.com");
        NOVA_CHECK_EQ(uri.port, -1);
        NOVA_CHECK_STR_EQ(uri.path, "");
    }
    {
        const Uri uri = Uri::parse("/about?x=2");
        NOVA_CHECK_FALSE(uri.isAbsolute());
        NOVA_CHECK_STR_EQ(uri.path, "/about");
        NOVA_CHECK_STR_EQ(uri.query, "x=2");
    }
    {
        const Uri uri = Uri::parse("http://[::1]:8080/x");
        NOVA_CHECK_STR_EQ(uri.host, "::1");
        NOVA_CHECK_EQ(uri.port, 8080);
    }
    {
        Uri out;
        NOVA_CHECK_TRUE(Uri::tryParse("mailto:a@b.com", out));
        NOVA_CHECK_STR_EQ(out.scheme, "mailto");
        NOVA_CHECK_FALSE(Uri::tryParse("http://example.com:99999/", out));
    }
    NOVA_CHECK_THROWS(Uri::parse("http://example.com:abc/"));

    // ---- QueryString ----
    {
        const auto pairs = QueryString::parse("a=1&b=hello%20world&flag");
        NOVA_CHECK_EQ(pairs.size(), 3u);
        NOVA_CHECK_STR_EQ(pairs[0].first, "a");
        NOVA_CHECK_STR_EQ(pairs[0].second, "1");
        NOVA_CHECK_STR_EQ(pairs[1].second, "hello world");
        NOVA_CHECK_STR_EQ(pairs[2].first, "flag");
        NOVA_CHECK_STR_EQ(pairs[2].second, "");
    }
    NOVA_CHECK_STR_EQ(QueryString::get("a=1&b=2", "b"), "2");
    NOVA_CHECK_STR_EQ(QueryString::get("a=1", "x", "0"), "0");
    NOVA_CHECK_TRUE(QueryString::has("a=1&b=2", "a"));
    NOVA_CHECK_FALSE(QueryString::has("a=1", "z"));
    NOVA_CHECK_STR_EQ(QueryString::build({{"name", "Ram Kumar"}, {"page", "2"}}), "name=Ram+Kumar&page=2");
    NOVA_CHECK_STR_EQ(QueryString::set("a=1", "b", "2"), "a=1&b=2");
    NOVA_CHECK_STR_EQ(QueryString::set("a=1", "a", "9"), "a=9");
    NOVA_CHECK_STR_EQ(QueryString::remove("a=1&b=2", "a"), "b=2");

    // ---- Mime ----
    NOVA_CHECK_STR_EQ(Mime::fromExtension("jpg"), "image/jpeg");
    NOVA_CHECK_STR_EQ(Mime::fromExtension(".PNG"), "image/png");
    NOVA_CHECK_STR_EQ(Mime::fromFileName("photo.JPG"), "image/jpeg");
    NOVA_CHECK_STR_EQ(Mime::fromFileName("noext"), "application/octet-stream");
    NOVA_CHECK_STR_EQ(Mime::fromFileName("file.unknownext"), "application/octet-stream");
    NOVA_CHECK_STR_EQ(Mime::extensionFor("image/jpeg"), "jpg");
    NOVA_CHECK_TRUE(Mime::isImage("image/png"));
    NOVA_CHECK_FALSE(Mime::isImage("text/plain"));
    NOVA_CHECK_TRUE(Mime::isText("application/json"));
    NOVA_CHECK_TRUE(Mime::isVideo("video/mp4"));
    NOVA_CHECK_TRUE(Mime::isArchive("application/zip"));
    NOVA_CHECK_STR_EQ(Mime::fallback(), "application/octet-stream");

NOVA_TEST_END()
