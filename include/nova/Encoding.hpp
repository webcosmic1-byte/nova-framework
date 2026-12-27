#pragma once

// ============================================================
//  <nova/Encoding.hpp> — ek hi include me poora Encoding module
//
//      #include <nova/Encoding.hpp>
//      nova::Base64::encode("Hello");
//      nova::Hex::decode("4869");
//      nova::Url::encode("a b");
//      nova::Html::escape("<b>");
//      nova::Punycode::toAscii("münchen.de");
// ============================================================

#include <nova/Encoding/Base64.hpp>
#include <nova/Encoding/EncodingError.hpp>
#include <nova/Encoding/Hex.hpp>
#include <nova/Encoding/Html.hpp>
#include <nova/Encoding/Punycode.hpp>
#include <nova/Encoding/Url.hpp>
