#pragma once

// ============================================================
//  <nova/Live.hpp> — poora nova::Live module ek include me
//
//      #include <nova/Live.hpp>
//
//      // 1. component (aap likhte ho)
//      class Counter : public nova::Live::Component { ... };
//
//      // 2. registry
//      nova::Live::LiveRegistry::instance().add("counter", [] {
//          return std::make_shared<Counter>();
//      });
//
//      // 3. pehla render (transport agent ye karta hai)
//      auto c = nova::Live::LiveRegistry::instance().create("counter");
//      c->mount();
//      std::string html = nova::Live::renderComponentHtml(*c);
//
//      // 4. update request
//      nova::Json snapshot;
//      nova::Json result = nova::Live::handleUpdate(snapshotJson, updates, calls, snapshot);
//
//  Wave 1 = component core. Aage aane wale waves (template directives,
//  HTTP/WebSocket transport, client JS) isi API ke upar bante hain.
// ============================================================

#include <nova/Live/Component.hpp>
#include <nova/Live/LiveEnvelope.hpp>
#include <nova/Live/LiveRegistry.hpp>
