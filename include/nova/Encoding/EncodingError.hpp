#pragma once

#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::EncodingError — bad input to Base64 / Hex / Url / Html / Punycode
//
//  decode() family ise throw karti hai. tryDecode() / isValid() kabhi
//  throw nahi karte (wo bool dete hain).
// ============================================================
class EncodingError : public std::runtime_error {
public:
    explicit EncodingError(const std::string& what) : std::runtime_error(what) {}
};

} // namespace nova
