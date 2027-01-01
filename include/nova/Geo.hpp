#pragma once

// ============================================================
//  <nova/Geo.hpp> — poora Geo module ek include me
//
//      #include <nova/Geo.hpp>
//
//      nova::GeoPoint delhi(28.6139, 77.2090);
//      nova::GeoPoint mumbai(19.0760, 72.8777);
//
//      nova::Geo::distanceKm(delhi, mumbai);            // ~1148 km
//      nova::Geo::bearingDeg(delhi, mumbai);            // ~203
//      nova::Geo::geohashEncode(delhi, 7);              // "ttnfucj"
//      nova::Geo::geohashNeighbours("ttnfucj");         // 8 padosi
//      nova::Geo::nearby(me, shops, 3000);              // 3 km ke andar, sorted
// ============================================================

#include <nova/Geo/Geo.hpp>
#include <nova/Geo/GeoPoint.hpp>
