// ============================================================
//  nova::Live::HtmlDiff — server-side HTML tree diff (implementation)
// ============================================================

#include <nova/Live/Diff.hpp>

#include <algorithm>
#include <string>

#include <nova/Format/HtmlParser.hpp>

namespace nova {
namespace Live {

namespace {

std::string escapeText(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char ch : text) {
        if (ch == '&') out += "&amp;";
        else if (ch == '<') out += "&lt;";
        else if (ch == '>') out += "&gt;";
        else out += ch;
    }
    return out;
}

std::string escapeAttr(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (char ch : text) {
        if (ch == '&') out += "&amp;";
        else if (ch == '<') out += "&lt;";
        else if (ch == '>') out += "&gt;";
        else if (ch == '"') out += "&quot;";
        else out += ch;
    }
    return out;
}

bool isVoidTag(const std::string& tag)
{
    static const char* kVoid[] = {"area", "base", "br", "col", "embed", "hr", "img", "input",
                                  "link", "meta", "param", "source", "track", "wbr"};
    for (const char* v : kVoid) {
        if (tag == v) return true;
    }
    return false;
}

// node -> HTML text (add/remove/replace change me oldValue/newValue ke liye)
std::string markup(const HtmlNode& node)
{
    if (node.tag == "#document") {
        std::string out = escapeText(node.text);
        for (const HtmlNode& child : node.children) out += markup(child);
        return out;
    }
    std::string out = "<" + node.tag;
    for (const auto& attr : node.attributes) {
        out += " " + attr.first + "=\"" + escapeAttr(attr.second) + "\"";
    }
    out += ">";
    if (isVoidTag(node.tag)) return out;
    out += escapeText(node.text);
    for (const HtmlNode& child : node.children) out += markup(child);
    out += "</" + node.tag + ">";
    return out;
}

std::string childPath(const std::string& parent, std::size_t index)
{
    const std::string idx = std::to_string(index);
    return parent.empty() ? idx : parent + "/" + idx;
}

class Differ {
public:
    explicit Differ(const HtmlDiffOptions& options) : opt_(options) {}

    HtmlDiff run(const HtmlNode& oldRoot, const HtmlNode& newRoot)
    {
        compare("", oldRoot, newRoot);
        out_.changed = !out_.changes.empty();
        return out_;
    }

private:
    bool full() const { return out_.changes.size() >= opt_.maxChanges; }

    void add(const std::string& path, const std::string& kind, const std::string& name,
             const std::string& oldValue, const std::string& newValue)
    {
        if (full()) return;
        HtmlChange change;
        change.path = path;
        change.kind = kind;
        change.name = name;
        change.oldValue = oldValue;
        change.newValue = newValue;
        out_.changes.push_back(change);
    }

    void compare(const std::string& path, const HtmlNode& a, const HtmlNode& b)
    {
        if (full()) return;

        // tag badla -> poora node replace (andar dhundhna bekaar hai)
        if (a.tag != b.tag) {
            add(path, "replace", "", opt_.includeMarkup ? markup(a) : a.tag,
                opt_.includeMarkup ? markup(b) : b.tag);
            return;
        }

        // text: HtmlParser text ko parent ke `text` me jodta hai
        if (a.text != b.text) add(path, "text", "", a.text, b.text);

        // attributes: purane me hai par naye me nahi -> hata; naye me naya -> juda
        for (const auto& attr : a.attributes) {
            if (opt_.ignoreWireAttributes && attr.first.rfind("wire:", 0) == 0) continue;
            std::string newValue;
            bool found = false;
            for (const auto& other : b.attributes) {
                if (other.first == attr.first) {
                    newValue = other.second;
                    found = true;
                    break;
                }
            }
            if (!found) add(path, "attr", attr.first, attr.second, "");
            else if (newValue != attr.second) add(path, "attr", attr.first, attr.second, newValue);
        }
        for (const auto& attr : b.attributes) {
            if (opt_.ignoreWireAttributes && attr.first.rfind("wire:", 0) == 0) continue;
            bool inOld = false;
            for (const auto& other : a.attributes) {
                if (other.first == attr.first) { inOld = true; break; }
            }
            if (!inOld) add(path, "attr", attr.first, "", attr.second);
        }

        // children: jodi bhar compare karo, phir bache hue add/remove
        const std::size_t common = std::min(a.children.size(), b.children.size());
        for (std::size_t i = 0; i < common; ++i) {
            if (full()) return;
            compare(childPath(path, i), a.children[i], b.children[i]);
        }
        for (std::size_t i = common; i < a.children.size(); ++i) {
            add(childPath(path, i), "remove", "",
                opt_.includeMarkup ? markup(a.children[i]) : a.children[i].tag, "");
        }
        for (std::size_t i = common; i < b.children.size(); ++i) {
            add(childPath(path, i), "add", "",
                "", opt_.includeMarkup ? markup(b.children[i]) : b.children[i].tag);
        }
    }

    HtmlDiffOptions opt_;
    HtmlDiff out_;
};

} // namespace

// ---- HtmlChange ----

Json HtmlChange::toJson() const
{
    Json json = Json::object();
    json["path"] = path;
    json["kind"] = kind;
    if (!name.empty()) json["name"] = name;
    json["old"] = oldValue;
    json["new"] = newValue;
    return json;
}

HtmlChange HtmlChange::fromJson(const Json& json)
{
    HtmlChange change;
    if (!json.isObject()) return change;
    change.path = json.value("path", Json("")).asString();
    change.kind = json.value("kind", Json("")).asString();
    change.name = json.value("name", Json("")).asString();
    change.oldValue = json.value("old", Json("")).asString();
    change.newValue = json.value("new", Json("")).asString();
    return change;
}

// ---- HtmlDiff ----

Json HtmlDiff::toJson() const
{
    Json list = Json::array();
    for (const HtmlChange& change : changes) list.pushBack(change.toJson());
    Json json = Json::object();
    json["changed"] = changed;
    json["changes"] = list;
    return json;
}

HtmlDiff HtmlDiff::fromJson(const Json& json)
{
    HtmlDiff diff;
    if (!json.isObject()) return diff;
    const Json list = json.value("changes", Json::array());
    if (list.isArray()) {
        for (const Json& item : list.getArray()) diff.changes.push_back(HtmlChange::fromJson(item));
    }
    diff.changed = !diff.changes.empty();
    return diff;
}

// ---- diffHtml ----

HtmlDiff diffHtml(const std::string& oldHtml, const std::string& newHtml,
                  const HtmlDiffOptions& options)
{
    // same string -> kuch nahi badla (parse bhi mat karo)
    if (oldHtml == newHtml) return HtmlDiff();

    HtmlDiffOptions opts = options;
    if (opts.maxChanges == 0) opts.maxChanges = 1;   // 0 ka matlab "cap nahi" nahi hai

    // HtmlParser lenient hai — kabhi throw nahi karta, par safety ke liye try/catch
    try {
        const HtmlNode oldRoot = HtmlParser::parse(oldHtml);
        const HtmlNode newRoot = HtmlParser::parse(newHtml);
        Differ differ(opts);
        return differ.run(oldRoot, newRoot);
    } catch (...) {
        // parse me kuch bhi gadbad ho to poora replace batao
        HtmlDiff fallback;
        HtmlChange change;
        change.kind = "replace";
        change.oldValue = oldHtml;
        change.newValue = newHtml;
        fallback.changes.push_back(change);
        fallback.changed = true;
        return fallback;
    }
}

} // namespace Live
} // namespace nova
