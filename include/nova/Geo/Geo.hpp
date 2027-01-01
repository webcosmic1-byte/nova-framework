#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <nova/Geo/GeoPoint.hpp>

namespace nova {

// ============================================================
//  nova::Geo — distance, bearing, geohash, polygon, "nearby"
//
//  Usage:
//      nova::GeoPoint delhi(28.6139, 77.2090);
//      nova::GeoPoint mumbai(19.0760, 72.8777);
//
//      nova::Geo::distanceKm(delhi, mumbai);      // ~1148 km
//      nova::Geo::bearingDeg(delhi, mumbai);      // ~203 (SSW)
//      nova::Geo::midpoint(delhi, mumbai);
//      auto box = nova::Geo::boundingBox(delhi, 5000);   // 5 km ka box
//
//      std::string hash = nova::Geo::geohashEncode(delhi, 7);   // "ttnfucj"
//      auto point = nova::Geo::geohashDecode(hash);
//      auto around = nova::Geo::geohashNeighbours(hash);         // 8 padosi
//
//      nova::Geo::pointInPolygon(point, polygon);
//      auto near = nova::Geo::nearby(me, shops, 3000);           // sorted by distance
//
//  Distance haversine se, Earth radius 6371008.8 m (mean radius) — 0.5% ke
//  andar accurate, jo "nearby" jaise kaam ke liye kaafi hai.
//  Bounding box thoda bada (buffer ke saath) hota hai — usme se filter
//  distance se hi hota hai.
// ============================================================
class Geo {
public:
    struct BoundingBox {
        double minLat = 0.0;
        double minLon = 0.0;
        double maxLat = 0.0;
        double maxLon = 0.0;
        bool contains(const GeoPoint& point) const;
    };

    struct Nearby {
        std::size_t index = 0;      // original vector ka index
        GeoPoint point;
        double distanceMetres = 0.0;
    };

    // ---- distance / direction ----
    static double distanceMetres(const GeoPoint& a, const GeoPoint& b);   // haversine
    static double distanceKm(const GeoPoint& a, const GeoPoint& b);
    static double bearingDeg(const GeoPoint& from, const GeoPoint& to);   // 0..360 (0 = North)
    static GeoPoint midpoint(const GeoPoint& a, const GeoPoint& b);
    static GeoPoint destination(const GeoPoint& from, double bearingDeg, double distanceMetres);

    // ---- bounding box ----
    static BoundingBox boundingBox(const GeoPoint& centre, double radiusMetres);

    // ---- geohash ----
    static std::string geohashEncode(const GeoPoint& point, int precision = 9);
    static GeoPoint geohashDecode(const std::string& hash);               // galat -> std::invalid_argument
    static bool tryGeohashDecode(const std::string& hash, GeoPoint& out);
    static std::vector<std::string> geohashNeighbours(const std::string& hash);   // 8 padosi
    static GeoPoint geohashCentre(const std::string& hash);               // alias of decode

    // ---- polygon ----
    static bool pointInPolygon(const GeoPoint& point, const std::vector<GeoPoint>& polygon);

    // ---- nearby ----
    // maxRadiusMetres <= 0 -> sab points, distance ke hisaab se sorted
    static std::vector<Nearby> nearby(const GeoPoint& origin, const std::vector<GeoPoint>& points,
                                      double maxRadiusMetres = 0.0, std::size_t limit = 0);
};

} // namespace nova
