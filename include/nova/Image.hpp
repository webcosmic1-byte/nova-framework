#pragma once

// ============================================================
//  <nova/Image.hpp> — poora Image module ek include me
//
//      #include <nova/Image.hpp>
//
//      nova::Image img(64, 64, nova::Image::Color{20, 120, 255, 255});
//      std::string png = img.toPng();
//      nova::Image back = nova::Image::load(png);
//      back.thumbnail(32, 32).savePng("thumb.png");
// ============================================================

#include <nova/Image/Image.hpp>
#include <nova/Image/ImageError.hpp>
