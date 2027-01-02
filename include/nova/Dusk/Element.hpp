#pragma once

#include <string>
#include <vector>

#include <nova/Dusk/Selector.hpp>

namespace nova {
namespace Dusk {

class WebDriver;

// ============================================================
//  nova::Dusk::Element — WebDriver ka ek element (uske element id ke around)
//
//  Ye halka wrapper hai: andar sirf (driver, element id) rehta hai, aur har
//  method seedha W3C endpoint par jaati hai. Isliye ye kabhi "stale" nahi
//  hota — agar page badal gaya to WebDriver khud "stale element reference"
//  wali DuskError dega.
//
//  Usage:
//      nova::Dusk::Element input = driver.element(Selector::css("#q"));
//      input.type("nova").submit();
//      std::string text = input.text();
// ============================================================
class Element {
public:
    Element() = default;                                  // khali (valid() == false)
    Element(WebDriver* driver, std::string elementId);

    bool valid() const { return driver_ != nullptr && !elementId_.empty(); }
    const std::string& id() const { return elementId_; }

    // ---- actions (chainable) ----
    Element& click();                                     // POST /element/{id}/click
    Element& clear();                                     // POST /element/{id}/clear
    Element& type(const std::string& text);               // POST /element/{id}/value
    Element& submit();                                    // POST /element/{id}/submit
    // <select> ka option: pehle value se, phir visible text se
    Element& select(const std::string& optionValueOrText);
    // <input type=file>: path ko sendKeys kar deta hai
    Element& attach(const std::string& filePath);
    // pointer ko element par le jao (W3C actions)
    Element& hover();
    // element ko screen ke beech me lao (execute/sync scrollIntoView)
    Element& scrollIntoView();

    // ---- reads ----
    std::string text() const;                             // rendered text
    std::string attribute(const std::string& name) const; // HTML attribute (null -> "")
    std::string property(const std::string& name) const;  // DOM property (value/checked...)
    std::string value() const;                            // property("value"), khali ho to attribute("value")
    std::string tagName() const;                          // GET /element/{id}/name
    bool isDisplayed() const;
    bool isEnabled() const;
    bool isSelected() const;

    // ---- children (element ke andar hi dhoondta hai) ----
    std::vector<Element> elements(const Selector& selector) const;
    Element element(const Selector& selector) const;

private:
    Json callDriver(const std::string& method, const std::string& path,
                    const Json& body = Json()) const;
    std::string path(const std::string& suffix) const;

    WebDriver* driver_ = nullptr;
    std::string elementId_;
};

} // namespace Dusk
} // namespace nova
