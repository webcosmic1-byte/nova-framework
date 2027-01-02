// ============================================================
//  nova::Dusk::Element — ek WebDriver element ke actions/reads
//
//  Har method seedha ek W3C endpoint hai:
//    POST /session/{id}/element/{eid}/click
//    POST /session/{id}/element/{eid}/clear
//    POST /session/{id}/element/{eid}/value      {text: "..."}
//    POST /session/{id}/element/{eid}/submit
//    GET  /session/{id}/element/{eid}/text
//    GET  /session/{id}/element/{eid}/attribute/{name}
//    GET  /session/{id}/element/{eid}/property/{name}
//    GET  /session/{id}/element/{eid}/name
//    GET  /session/{id}/element/{eid}/displayed|enabled|selected
//    POST /session/{id}/element/{eid}/element | /elements   (andar dhoondo)
//
//  Element ke paas WebDriver ka public call() hi use hota hai, isliye
//  WebDriver ke andar ke private helpers yahan nahi chahiye.
// ============================================================

#include <nova/Dusk/Element.hpp>

#include <string>
#include <vector>

#include <nova/Dusk/Error.hpp>
#include <nova/Dusk/WebDriver.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Dusk {

namespace {

const char* const kElementKey = "element-6066-11e4-a52e-4f735466cecf";

// {"element-6066-...":"abc"} ya purana {"ELEMENT":"abc"} — dono se id
std::string elementIdFrom(const Json& item)
{
    if (item.isString()) return item.asString();
    if (!item.isObject()) return std::string();

    const Json w3c = item[kElementKey];
    if (w3c.isString()) return w3c.asString();

    const Json legacy = item["ELEMENT"];
    if (legacy.isString()) return legacy.asString();

    return std::string();
}

// CSS attribute value ke andar " aur \ ko escape karo
std::string attrValue(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 4);
    for (char c : text) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

// text value ka JSON: {"text": "...", "value": ["a","b",...]}
// ("value" purane drivers ke liye — W3C wale "text" hi padhte hain)
Json textPayload(const std::string& text)
{
    Json body = Json::object();
    body["text"] = text;

    Json chars = Json::array();
    for (std::size_t i = 0; i < text.size(); ++i) {
        // UTF-8 byte ko 1-char string banao (sendKeys ke liye kaafi hai)
        chars.pushBack(Json(std::string(1, text[i])));
    }
    body["value"] = chars;
    return body;
}

} // namespace

// ------------------------------------------------------------
//  construction
// ------------------------------------------------------------

Element::Element(WebDriver* driver, std::string elementId)
    : driver_(driver), elementId_(std::move(elementId))
{
}

// ------------------------------------------------------------
//  internal
// ------------------------------------------------------------

std::string Element::path(const std::string& suffix) const
{
    return "/element/" + elementId_ + suffix;
}

Json Element::callDriver(const std::string& method, const std::string& suffix,
                         const Json& body) const
{
    if (!valid()) {
        throw DuskError("Dusk: khali Element — pehle driver.element(...) ya elementById(...) se lo");
    }
    return driver_->call(method, path(suffix), body);
}

// ------------------------------------------------------------
//  actions
// ------------------------------------------------------------

Element& Element::click()
{
    callDriver("POST", "/click");
    return *this;
}

Element& Element::clear()
{
    callDriver("POST", "/clear");
    return *this;
}

Element& Element::type(const std::string& text)
{
    callDriver("POST", "/value", textPayload(text));
    return *this;
}

Element& Element::submit()
{
    callDriver("POST", "/submit");
    return *this;
}

Element& Element::select(const std::string& optionValueOrText)
{
    // pehle <option value="..."> se try karo
    try {
        Element option = element(Selector::css("option[value=\"" + attrValue(optionValueOrText) + "\"]"));
        option.click();
        return *this;
    } catch (const DuskError& e) {
        if (e.errorCode() != "no such element") throw;
    }

    // value nahi mili -> visible text se (".//" = isi element ke andar)
    Element byText = element(Selector::xpath(".//option[normalize-space(.)="
                                             + Selector::xpathLiteral(optionValueOrText) + "]"));
    byText.click();
    return *this;
}

Element& Element::attach(const std::string& filePath)
{
    // <input type=file> par path sendKeys karne se file lag jaati hai
    return type(filePath);
}

Element& Element::hover()
{
    if (!valid()) {
        throw DuskError("Dusk: khali Element — pehle driver.element(...) se lo");
    }
    driver_->pointerMoveTo(elementId_);
    return *this;
}

Element& Element::scrollIntoView()
{
    Json ref = Json::object();
    ref[kElementKey] = elementId_;

    std::vector<Json> args;
    args.push_back(ref);

    driver_->execute("arguments[0].scrollIntoView({block: 'center', inline: 'nearest'});", args);
    return *this;
}

// ------------------------------------------------------------
//  reads
// ------------------------------------------------------------

std::string Element::text() const
{
    const Json value = callDriver("GET", "/text");
    return value.isString() ? value.asString() : std::string();
}

std::string Element::attribute(const std::string& name) const
{
    // naam me space/special char ho sakta hai -> url-encode
    const Json value = callDriver("GET", "/attribute/" + Http::Request::urlEncode(name));
    return value.isString() ? value.asString() : std::string();
}

std::string Element::property(const std::string& name) const
{
    const Json value = callDriver("GET", "/property/" + Http::Request::urlEncode(name));
    return value.isString() ? value.asString() : std::string();
}

std::string Element::value() const
{
    // input ka live value DOM property hota hai; attribute sirf shuruaati value.
    // property khali/na-mile to attribute par gir jaate hain.
    const std::string prop = property("value");
    if (!prop.empty()) return prop;
    return attribute("value");
}

std::string Element::tagName() const
{
    const Json value = callDriver("GET", "/name");
    return value.isString() ? value.asString() : std::string();
}

bool Element::isDisplayed() const
{
    const Json value = callDriver("GET", "/displayed");
    return value.isBoolean() ? value.toBool() : false;
}

bool Element::isEnabled() const
{
    const Json value = callDriver("GET", "/enabled");
    return value.isBoolean() ? value.toBool() : false;
}

bool Element::isSelected() const
{
    const Json value = callDriver("GET", "/selected");
    return value.isBoolean() ? value.toBool() : false;
}

// ------------------------------------------------------------
//  children
// ------------------------------------------------------------

std::vector<Element> Element::elements(const Selector& selector) const
{
    const std::vector<Selector::Alternative>& alts = selector.alternatives();
    for (const Selector::Alternative& alt : alts) {
        Json body = Json::object();
        body["using"] = alt.using_;
        body["value"] = alt.value;

        const Json value = callDriver("POST", "/elements", body);

        std::vector<Element> out;
        if (value.isArray()) {
            const std::vector<Json> list = value.getArray();
            for (const Json& item : list) {
                const std::string id = elementIdFrom(item);
                if (!id.empty()) out.push_back(driver_->elementById(id));
            }
        }
        if (!out.empty()) return out;
    }
    return std::vector<Element>();
}

Element Element::element(const Selector& selector) const
{
    const std::vector<Selector::Alternative>& alts = selector.alternatives();
    std::string lastMessage;
    for (const Selector::Alternative& alt : alts) {
        Json body = Json::object();
        body["using"] = alt.using_;
        body["value"] = alt.value;

        try {
            const Json value = callDriver("POST", "/element", body);
            const std::string id = elementIdFrom(value);
            if (!id.empty()) return driver_->elementById(id);
        } catch (const DuskError& e) {
            if (e.errorCode() == "no such element") {
                lastMessage = e.what();
                continue;
            }
            throw;
        }
    }
    std::string message = "Dusk: andar koi element nahi mila — " + selector.toString();
    if (!lastMessage.empty()) message += " (" + lastMessage + ")";
    throw DuskError(message, "no such element");
}

} // namespace Dusk
} // namespace nova
