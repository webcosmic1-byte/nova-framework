// ============================================================
//  internal: raw DEFLATE (RFC 1951) + CRC32 + gzip (RFC 1952)
//  Private header — public headers me nahi aata.
// ============================================================

#pragma once

#include <cstdint>
#include <string>

namespace nova {
namespace format_detail {

std::string deflateRaw(const std::string& data);
std::string inflateRaw(const std::string& data);

std::uint32_t crc32(const void* data, std::size_t size);

} // namespace format_detail
} // namespace nova
