// ============================================================
//  nova::Dusk::Selector — locator ka (using, value) pair
//
//  W3C WebDriver ke do locator strategies: "css selector" aur "xpath".
//  Har factory ek hi jagah wo string banati hai, taaki test me lambi
//  xpath/attribute strings na likhni padein.
// ============================================================

#include <nova/Dusk/Selector.hpp>

#include <cstdio>

namespace nova {
namespace Dusk {

namespace {

const char* const kCss = "css selector";
const char* const kXpath = "xpath";

// CSS attribute value ke andar double quote aur backslash ko escape karo
std::string cssAttrValue(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (char c : text) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

} // namespace

// ------------------------------------------------------------
//  construction
// ------------------------------------------------------------

Selector::Selector() = default;

Selector::Selector(std::vector<Alternative> alternatives)
    : alternatives_(std::move(alternatives))
{
}

Selector Selector::css(const std::string& selector)
{
    return Selector({Alternative{kCss, selector}});
}

Selector Selector::xpath(const std::string& expression)
{
    return Selector({Alternative{kXpath, expression}});
}

// ------------------------------------------------------------
//  helpers
// ------------------------------------------------------------

// CSS ident me sirf [A-Za-z0-9_-] aur non-ASCII seedhe chalte hain; baaki
// (jaise . # : [ ] space) ke aage backslash lagana padta hai. Pehla akshar
// digit ho to usko \3<digit> + space se likhte hain.
std::string Selector::cssEscape(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        const unsigned char u = static_cast<unsigned char>(c);
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                           || (c >= '0' && c <= '9') || c == '-' || c == '_' || u >= 0x80;
        if (!plain) {
            out.push_back('\\');
            out.push_back(c);
        } else if (i == 0 && c >= '0' && c <= '9') {
            // pehla akshar digit = ident nahi, isliye escape karo
            out += "\\3";
            out.push_back(c);
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

// XPath 1.0 me string literal me hi quote nahi ho sakta. Aasan case: sirf ek
// tarah ka quote ho. Dono ho to concat('...', "'", '...') banana padta hai.
std::string Selector::xpathLiteral(const std::string& text)
{
    const bool hasSingle = text.find('\'') != std::string::npos;
    const bool hasDouble = text.find('"') != std::string::npos;

    if (!hasSingle) return "'" + text + "'";
    if (!hasDouble) return "\"" + text + "\"";

    std::string out = "concat(";
    std::string chunk;
    bool first = true;
    for (char c : text) {
        if (c == '\'') {
            if (!chunk.empty()) {
                if (!first) out += ", ";
                out += "'" + chunk + "'";
                chunk.clear();
                first = false;
            }
            if (!first) out += ", ";
            out += "\"'\"";
            first = false;
        } else {
            chunk.push_back(c);
        }
    }
    if (!chunk.empty()) {
        if (!first) out += ", ";
        out += "'" + chunk + "'";
    }
    out += ")";
    return out;
}

// ------------------------------------------------------------
//  factories jo css/xpath par banate hain
// ------------------------------------------------------------

Selector Selector::id(const std::string& id)
{
    return css("#" + cssEscape(id));
}

Selector Selector::name(const std::string& name)
{
    return css("[name=\"" + cssAttrValue(name) + "\"]");
}

Selector Selector::className(const std::string& name)
{
    return css("." + cssEscape(name));
}

Selector Selector::tag(const std::string& name)
{
    return css(name);
}

Selector Selector::data(const std::string& attr, const std::string& value)
{
    return css("[data-" + attr + "=\"" + cssAttrValue(value) + "\"]");
}

Selector Selector::linkText(const std::string& text)
{
    return xpath("//a[normalize-space(.)=" + xpathLiteral(text) + "]");
}

Selector Selector::text(const std::string& text)
{
    return xpath("//*[contains(., " + xpathLiteral(text) + ")]");
}

Selector Selector::any(const std::vector<Selector>& alternatives)
{
    std::vector<Alternative> flat;
    for (const Selector& one : alternatives) {
        for (const Alternative& alt : one.alternatives_) {
            // wahi (using, value) do baar aaye to ek hi baar rakho
            bool seen = false;
            for (const Alternative& have : flat) {
                if (have.using_ == alt.using_ && have.value == alt.value) {
                    seen = true;
                    break;
                }
            }
            if (!seen) flat.push_back(alt);
        }
    }
    return Selector(std::move(flat));
}

// ------------------------------------------------------------
//  W3C pair
// ------------------------------------------------------------

std::string Selector::using_() const
{
    if (alternatives_.empty()) return kCss;
    return alternatives_.front().using_;
}

std::string Selector::value() const
{
    if (alternatives_.empty()) return std::string();
    return alternatives_.front().value;
}

Json Selector::toJson() const
{
    Json out = Json::object();
    out["using"] = using_();
    out["value"] = value();
    return out;
}

std::string Selector::toString() const
{
    if (alternatives_.empty()) return "css selector: (khali)";
    if (alternatives_.size() == 1) return using_() + ": " + value();

    std::string out = "any(";
    for (std::size_t i = 0; i < alternatives_.size(); ++i) {
        if (i != 0) out += " | ";
        out += alternatives_[i].using_ + ": " + alternatives_[i].value;
    }
    out += ")";
    return out;
}

} // namespace Dusk
} // namespace nova
