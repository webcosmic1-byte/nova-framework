#pragma once

// ============================================================
//  nova::Dusk — browser testing (W3C WebDriver) ka umbrella header
//
//      #include <nova/Dusk.hpp>
//
//      nova::Dusk::WebDriver driver("http://127.0.0.1:9515");
//      driver.startSession({{"browserName", "chrome"}});
//      driver.navigate("https://example.com");
//      driver.element(nova::Dusk::Selector::css("#q")).type("nova").submit();
//      driver.endSession();
//
//  Abhi yahan sirf protocol layer hai (WebDriver + Selector + Element).
//  High-level Browser API aur DOM mode baad me isi header me judenge.
// ============================================================

#include <nova/Dusk/Error.hpp>
#include <nova/Dusk/Selector.hpp>
#include <nova/Dusk/Element.hpp>
#include <nova/Dusk/WebDriver.hpp>
#include <nova/Dusk/AssertionFailed.hpp>
#include <nova/Dusk/Browser.hpp>
#include <nova/Dusk/Page.hpp>
#include <nova/Dusk/DomBrowser.hpp>
