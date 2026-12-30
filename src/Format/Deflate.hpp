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
// maxOutput: decompression bomb se bachne ke liye output size limit
std::string inflateRaw(const std::string& data, std::size_t maxOutput = 64u * 1024u * 1024u);

std::uint32_t crc32(const void* data, std::size_t size);

} // namespace format_detail
} // namespace nova
