# Format (data formats & parsers)

Header: `#include <nova/Format.hpp>` (ya alag-alag: `nova/Format/Csv.hpp`, ...)

Ek jagah: CSV, INI, TOML, YAML, XML, HTML parser, URI, QueryString, MIME,
Gzip, Zip, Tar, Protobuf, SQL parser, Diff.

Har parser galat input par `nova::FormatError` throw karta hai (FormatError.hpp).
TOML / YAML / CSV-to-JSON `nova::Json` par kaam karte hain.

## Csv

```cpp
#include <nova/Format/Csv.hpp>

auto rows = nova::Csv::parse("name,age\nRam,20\nSita,21\n");
// rows[0] = {"name", "age"}, rows[1] = {"Ram", "20"}

auto table = nova::Csv::parseWithHeaders("name,age\nRam,20\n");
table.headers;      // {"name", "age"}
table.rows[0][0];   // "Ram"

std::string text = nova::Csv::write(rows);       // wapas CSV
nova::Csv::escapeField("a,b");                   // "\"a,b\""

// CSV <-> JSON
nova::Json json = nova::Csv::toJson("name,age\nRam,20\n");   // [{"name":"Ram","age":"20"}]
std::string csv = nova::Csv::fromJson(json);                  // "name,age\nRam,20\n"
```

- Quoted field: `"a,b"` ek hi field, andar `""` -> ek `"`; quoted field me newline bhi chal jati hai.
- CRLF aur LF dono. Galat (band na hua) quote -> `FormatError`.
- `parse(text, ';')` — custom delimiter.

## Ini

```cpp
#include <nova/Format/Ini.hpp>

nova::Ini ini = nova::Ini::parse(R"(
[server]
host = 127.0.0.1
port = 8080   # comment
)");

ini.get("server", "port");           // "8080"
ini.get("server", "missing", "x");   // "x"
ini.has("server", "host");           // true
ini.sections();                      // {"server"}
ini.keys("server");                  // {"host", "port"}
ini.set("server", "port", "9090");
ini.remove("server", "host");
ini.dump();                          // wapas INI text
ini.save("config.ini");
nova::Ini::parseFile("config.ini");
```

`;` aur `#` comment; section se pehle wali keys `""` section me; quotes hata diye jaate hain.

`dump()` keys/values ki tarah **section naam** ko bhi escape karta hai: normal naam
(`[server]`) byte-identical rehta hai, par newline / `]` / `#` / `;` / quote wale naam
quote ho jate hain (`["a]b"]`) — isliye `parse(dump())` wapas wahi section deta hai.

## Toml

```cpp
#include <nova/Format/Toml.hpp>

nova::Json cfg = nova::Toml::parse(R"(
title = "Nova"

[server]
host = "127.0.0.1"
port = 8080

[[users]]
name = "Ram"
)");

cfg["server"]["port"].toInt();      // 8080
cfg["users"][0]["name"].asString(); // "Ram"

std::string text = nova::Toml::dump(cfg);   // Json -> TOML
nova::Toml::parseFile("config.toml");
```

Support: `[table]`, `[a.b]`, `[[array.of.tables]]`, dotted keys, basic/literal strings
(escapes + `"""` multiline), integers (dec/hex/oct/bin, underscores), floats,
booleans, arrays (multi-line, trailing comma), inline tables `{a = 1}`.
Dates/times string ki tarah rehti hain; `inf`/`nan` bhi string ("inf"/"nan").

## Yaml

```cpp
#include <nova/Format/Yaml.hpp>

nova::Json cfg = nova::Yaml::parse(R"(
server:
  host: 127.0.0.1
  port: 8080
users:
  - Ram
  - Sita
)");

cfg["server"]["port"].toInt();   // 8080
cfg["users"][1].asString();      // "Sita"

std::string text = nova::Yaml::dump(cfg);   // Json -> YAML
nova::Yaml::parseFile("config.yaml");
```

Support: block mappings, block sequences (`- item`), nested indent, plain /
single-quoted / double-quoted scalars, block scalars (`|` aur `>`), flow
sequences `[a, b]`, flow maps `{a: 1}`, comments `#`, null/true/false/numbers,
`---` (pehla document).

Do baatein dhyan me rakho:

* **Folded (`>`) me khaali line newline rehti hai** — `"a\n\nb"` folded style me
  `"a\n\nb"` hi rehta hai, space se join nahi hota (sirf non-blank lines fold hoti hain).
* **Number strict hai** — poora scalar number hona chahiye. `x: 1e` / `x: 1e+` string
  rehta hai (pehle `1.0` ban jata tha), `x: 1e3` float hi hai.

## Xml

```cpp
#include <nova/Format/Xml.hpp>

nova::XmlNode root = nova::Xml::parse("<books count=\"2\"><book id=\"1\"><title>Nova</title></book></books>");

root.name;                    // "books"
root.attribute("count");      // "2"
root.childrenNamed("book");   // 1 element
root.firstChild("book");      // pointer (nullptr ho sakta)
root.innerText();             // sab text

auto books  = nova::Xml::select(root, "/books/book");        // vector<XmlNode>
auto titles = nova::Xml::selectText(root, "/books/book/title");   // {"Nova"}
auto ids    = nova::Xml::selectAttribute(root, "/books/book", "id"); // {"1"}

std::string out = nova::Xml::dump(root, true);   // pretty XML
```

XPath (basic): `/a/b`, `//b` (koi bhi neeche), `*`, `@attr`, `[1]` (1-based).
Entities (`&amp; &lt; &#65;`), comments, `<?xml?>`, CDATA sab chalte hain.

## HtmlParser

```cpp
#include <nova/Format/HtmlParser.hpp>

nova::HtmlNode doc = nova::HtmlParser::parse(R"(
<div class="card"><h1 id="title">Nova</h1><a href="/docs">Docs</a></div>)");

auto links = nova::HtmlParser::query(doc, "a[href]");
links[0].attribute("href");                       // "/docs"

nova::HtmlParser::queryFirst(doc, "div.card h1#title").innerText();   // "Nova"
nova::HtmlParser::query(doc, "a, h1");            // comma list
```

Selector: tag, `#id`, `.class`, `[attr]`, `[attr=value]`, `*`, descendant `a b`,
child `a > b`, comma list. Parsing lenient hai: void tags (`br`, `img`, ...),
implicit close (`<p>`, `<li>`, `<td>`), comments, `<script>`/`<style>` raw text.

Tree ki depth **256** par cap hai — `<div>` x 100k jaisa untrusted HTML gehra tree nahi
banata (cap ke aage ke elements flat siblings ban jate hain, text waisa hi milta hai),
isliye `innerText()` / `query()` ka recursion stack overflow nahi hota. Xml ka bhi wahi
limit hai.

## Markdown

```cpp
#include <nova/Format/Markdown.hpp>

nova::Markdown::Options opt;
opt.escapeHtml = false;          // raw HTML allowed (default true = escape)
std::string html = nova::Markdown::render(md, opt);
```

* `escapeHtml = true` (default): markdown me likha `<script>` text ban ke dikhta hai.
  `escapeHtml = false`: raw HTML jaisa hai waisa nikalta hai (inline code, link URL/alt
  aur fenced code phir bhi escape hote hain).
* Link/image ka URL scheme **allow-list** hai: `http`, `https`, `mailto`, `tel` aur
  relative URL (`/path`, `#frag`, `?q`, `path`) allowed hain; `javascript:`, `data:`,
  `vbscript:`, `file:` jaisa koi bhi doosra scheme **block** hota hai. Obfuscation
  (mixed case, leading/trailing whitespace, control characters, HTML entities jaise
  `java&#115;cript:`, percent-encoded colon `%3A`) bhi pakda jata hai.
  Blocked link ka sirf **text** render hota hai — `<a>` tag banta hi nahi
  (`[click](javascript:alert(1))` -> `click`). Blocked image ka sirf alt text aata hai.
  Purana behaviour chahiye to `opt.allowUnsafeUrls = true` karo (default `false`,
  yaani safe).
* Recursion depth **64** par cap hai — `>>>>>>...` ya `*_*_*_...` jaisi lambi line
  stack overflow nahi karti; cap ke baad ka content escaped plain text ban jata hai.
  (Xml / Json / MessagePack / Bson me bhi wahi depth guard hai.)

## Uri

```cpp
#include <nova/Format/Uri.hpp>

nova::Uri u = nova::Uri::parse("https://user@example.com:8080/docs/index.html?a=1#top");
u.scheme;   // "https"
u.userinfo; // "user"
u.host;     // "example.com"
u.port;     // 8080  (-1 = nahi diya)
u.path;     // "/docs/index.html"
u.query;    // "a=1"
u.fragment; // "top"
u.authority();  // "user@example.com:8080"
u.toString();   // poori URI wapas

nova::Uri::tryParse(text, out);   // bool — kabhi throw nahi
```

IPv6 host `[::1]:8080` bhi chalta hai. Galat URI -> `FormatError`.

## QueryString

```cpp
#include <nova/Format/QueryString.hpp>

auto pairs = nova::QueryString::parse("a=1&b=hello%20world&flag");
// {{"a","1"}, {"b","hello world"}, {"flag",""}}

nova::QueryString::get("a=1&b=2", "b");          // "2"
nova::QueryString::has("a=1&b=2", "a");          // true
nova::QueryString::build({{"name", "Ram Kumar"}, {"page", "2"}});   // "name=Ram+Kumar&page=2"
nova::QueryString::set("a=1", "b", "2");         // "a=1&b=2"
nova::QueryString::remove("a=1&b=2", "a");       // "b=2"
```

## Mime

```cpp
#include <nova/Format/Mime.hpp>

nova::Mime::fromExtension("jpg");          // "image/jpeg"
nova::Mime::fromExtension(".PNG");         // "image/png"
nova::Mime::fromFileName("photo.JPG");     // "image/jpeg"
nova::Mime::fromFileName("noext");         // "application/octet-stream"
nova::Mime::extensionFor("image/png");     // "png"
nova::Mime::isImage("image/png");          // true
nova::Mime::isText("application/json");    // true
nova::Mime::isVideo("video/mp4");          // true
nova::Mime::isArchive("application/zip");  // true
```

## Gzip

```cpp
#include <nova/Format/Gzip.hpp>

std::string gz = nova::Gzip::compress("hello world");
std::string back = nova::Gzip::decompress(gz);   // "hello world"

nova::Gzip::compressFile("big.txt", "big.txt.gz");
nova::Gzip::decompressFile("big.txt.gz", "big.txt");
```

DEFLATE (RFC 1951) + gzip header/CRC (RFC 1952) khud implement hai — koi zlib nahi.
Galat / toota hua gzip -> `FormatError`.

## Zip

```cpp
#include <nova/Format/Zip.hpp>

std::vector<nova::Zip::Entry> entries = {{"hello.txt", "Hello, Nova!"}, {"docs/readme.md", "# Nova"}};
nova::Zip::write("out.zip", entries);

auto read = nova::Zip::read("out.zip");
read[0].name;   // "hello.txt"
read[0].data;   // "Hello, Nova!"

std::string bytes = nova::Zip::writeBytes(entries);
auto fromMemory = nova::Zip::readBytes(bytes);
nova::Zip::names(bytes);   // {"hello.txt", "docs/readme.md"}
```

Write: deflate (method 8). Read: stored (0) aur deflated (8) dono.

## Tar

```cpp
#include <nova/Format/Tar.hpp>

std::vector<nova::Tar::Entry> entries = {{"hello.txt", "Hello, Nova!"}};
nova::Tar::write("out.tar", entries);

auto read = nova::Tar::read("out.tar");
read[0].name;   // "hello.txt"
read[0].data;   // "Hello, Nova!"

std::string bytes = nova::Tar::writeBytes(entries);
auto fromMemory = nova::Tar::readBytes(bytes);
```

ustar format; directories skip hoti hain. Name 100 byte se lamba -> `FormatError`.

## Protobuf

```cpp
#include <nova/Format/Protobuf.hpp>

nova::Protobuf::Schema schema;
schema.fields.push_back({"id",    1, nova::Protobuf::Type::Int64});
schema.fields.push_back({"name",  2, nova::Protobuf::Type::String});
schema.fields.push_back({"active", 3, nova::Protobuf::Type::Bool});
schema.fields.push_back({"tags",  4, nova::Protobuf::Type::String, true});   // repeated

nova::Json message = nova::Json::object();
message["id"] = 42;
message["name"] = "Nova";
message["active"] = true;
message["tags"].pushBack("web");

std::string bytes = nova::Protobuf::encode(schema, message);
nova::Json back = nova::Protobuf::decode(schema, bytes);
back["id"].toInt();       // 42
back["tags"][0];          // "web"
```

Types: `Int32`, `Int64`, `UInt32`, `UInt64`, `SInt32`, `SInt64` (zigzag), `Bool`,
`Double`, `Float`, `String`, `Bytes`. Unknown fields decode me skip ho jaate hain.

## Sql

```cpp
#include <nova/Format/Sql.hpp>

auto q = nova::Sql::parseSelect(
    "SELECT id, name AS n FROM users WHERE age > 18 AND city = 'Delhi' ORDER BY id DESC LIMIT 10");
q.columns[1].alias;   // "n"
q.table;              // "users"
q.where[0].column;    // "age"
q.where[0].op;        // ">"
q.where[0].value;     // "18"
q.orderBy;            // "id"
q.descending;         // true
q.limit;              // 10

auto ins = nova::Sql::parseInsert("INSERT INTO users (name, age) VALUES ('Ram', 20)");
auto upd = nova::Sql::parseUpdate("UPDATE users SET name = 'Sita' WHERE id = 1");
auto del = nova::Sql::parseDelete("DELETE FROM users WHERE id = 1");

nova::Sql::tokenize("SELECT * FROM t");   // tokens
nova::Sql::quote("user name");            // "`user name`"
nova::Sql::escape("O'Brien");             // "O''Brien"
```

Operators: `=`, `!=`, `<>`, `<`, `>`, `<=`, `>=`, `LIKE`. AND se judi conditions.

## Diff

```cpp
#include <nova/Format/Diff.hpp>

auto changes = nova::Diff::diff("a\nb\n", "a\nc\n");
// {Equal "a", Delete "b", Insert "c"}

std::string patch = nova::Diff::unified("a\nb\n", "a\nc\n");   // unified diff
std::string back  = nova::Diff::apply("a\nb\n", patch);         // "a\nc\n"

bool conflict = false;
std::string merged = nova::Diff::merge(base, ours, theirs, &conflict);
// conflict true -> "<<<<<<< ours ... ======= ... >>>>>>> theirs" markers
```

`Change` me `op` (`Equal`/`Insert`/`Delete`), `line`, `oldLine`, `newLine` (1-based) hai.
