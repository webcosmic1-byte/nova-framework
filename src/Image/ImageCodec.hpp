// ============================================================
//  internal: Image ke codecs (PNG / BMP / PPM / JPEG)
//  Private header — public headers me nahi aata.
// ============================================================

#pragma once

#include <nova/Image/Image.hpp>

#include <string>

namespace nova {
namespace image_detail {

std::string encodePng(const Image& img);
Image decodePng(const std::string& bytes);

std::string encodeBmp(const Image& img);
Image decodeBmp(const std::string& bytes);

std::string encodePpm(const Image& img);
Image decodePpm(const std::string& bytes);

// JPEG: sirf likhna (baseline, 4:4:4, quality 1..100)
std::string encodeJpeg(const Image& img, int quality);

} // namespace image_detail
} // namespace nova
