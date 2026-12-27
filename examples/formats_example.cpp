// ============================================================
//  nova::Format — chhota example (CSV, INI, TOML, YAML, XML, HTML, URI,
//  QueryString, Mime, Gzip, Zip, Tar, Protobuf, Sql, Diff)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_formats_example
// ============================================================

#include <nova/Format.hpp>

#include <iostream>

int main()
{
    // ---- CSV ----
    const auto rows = nova::Csv::parse("name,age\nRam,20\nSita,21\n");
    std::cout << "CSV rows        : " << rows.size() << " (first: " << rows[1][0] << ")\n";
    std::cout << "CSV -> JSON     : " << nova::Csv::toJson("name,age\nRam,20\n").dump() << "\n";

    // ---- INI ----
    const nova::Ini ini = nova::Ini::parse("[server]\nhost = 127.0.0.1\nport = 8080\n");
    std::cout << "INI port        : " << ini.get("server", "port") << "\n";

    // ---- TOML ----
    const nova::Json toml = nova::Toml::parse("title = \"Nova\"\n[server]\nport = 8080\n");
    std::cout << "TOML port       : " << toml["server"]["port"].toInt() << "\n";

    // ---- YAML ----
    const nova::Json yaml = nova::Yaml::parse("server:\n  port: 8080\nusers:\n  - Ram\n  - Sita\n");
    std::cout << "YAML user       : " << yaml["users"][1].asString() << "\n";

    // ---- XML ----
    const nova::XmlNode xml = nova::Xml::parse("<books><book id=\"1\"><title>Nova</title></book></books>");
    std::cout << "XML title       : " << nova::Xml::selectText(xml, "/books/book/title")[0] << "\n";

    // ---- HTML ----
    const nova::HtmlNode html = nova::HtmlParser::parse("<div class=\"card\"><a href=\"/docs\">Docs</a></div>");
    std::cout << "HTML link       : " << nova::HtmlParser::queryFirst(html, "a[href]").attribute("href") << "\n";

    // ---- URI ----
    const nova::Uri uri = nova::Uri::parse("https://example.com:8080/docs?x=1#top");
    std::cout << "URI             : " << uri.scheme << "://" << uri.host << ":" << uri.port << uri.path << "\n";

    // ---- QueryString ----
    std::cout << "QueryString     : " << nova::QueryString::get("a=1&b=hello%20world", "b") << "\n";

    // ---- Mime ----
    std::cout << "MIME            : " << nova::Mime::fromFileName("photo.JPG") << "\n";

    // ---- Gzip ----
    const std::string gz = nova::Gzip::compress("hello world hello world hello world");
    std::cout << "Gzip            : " << gz.size() << " bytes -> " << nova::Gzip::decompress(gz) << "\n";

    // ---- Zip ----
    const std::string zipBytes = nova::Zip::writeBytes({{"hello.txt", "Hello, Nova!"}});
    std::cout << "Zip entry       : " << nova::Zip::readBytes(zipBytes)[0].data << "\n";

    // ---- Tar ----
    const std::string tarBytes = nova::Tar::writeBytes({{"hello.txt", "Hello, Nova!"}});
    std::cout << "Tar entry       : " << nova::Tar::readBytes(tarBytes)[0].data << "\n";

    // ---- Protobuf ----
    nova::Protobuf::Schema schema;
    schema.fields.push_back({"id", 1, nova::Protobuf::Type::Int64});
    schema.fields.push_back({"name", 2, nova::Protobuf::Type::String});

    nova::Json message = nova::Json::object();
    message["id"] = 42;
    message["name"] = "Nova";

    const std::string pb = nova::Protobuf::encode(schema, message);
    const nova::Json back = nova::Protobuf::decode(schema, pb);
    std::cout << "Protobuf        : id=" << back["id"].toInt() << " name=" << back["name"].asString() << "\n";

    // ---- Sql ----
    const auto query = nova::Sql::parseSelect("SELECT id, name FROM users WHERE age > 18 LIMIT 10");
    std::cout << "SQL             : table=" << query.table << " where=" << query.where[0].column
              << " " << query.where[0].op << " " << query.where[0].value << " limit=" << query.limit << "\n";

    // ---- Diff ----
    const std::string patch = nova::Diff::unified("a\nb\n", "a\nc\n");
    std::cout << "Diff apply      : " << nova::Diff::apply("a\nb\n", patch) << "\n";

    return 0;
}
