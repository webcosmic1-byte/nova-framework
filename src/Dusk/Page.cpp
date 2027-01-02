// ============================================================
//  src/Dusk/Page.cpp — nova::Dusk::Page (page object ka base)
// ============================================================

#include <nova/Dusk/Page.hpp>

#include <nova/Dusk/Browser.hpp>

namespace nova {
namespace Dusk {

Page::~Page() = default;

// Default: page par kuch assert nahi — sub-class apni marzi se override kare.
void Page::assert(Browser&) {}

// Page kholo aur phir uske assertions chala do.
Page& Page::with(Browser& browser)
{
    browser.visit(*this);
    // (this->assert)(...) — <cassert> ke macro se safe rahe
    (this->assert)(browser);
    return *this;
}

} // namespace Dusk
} // namespace nova
