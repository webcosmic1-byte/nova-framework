#pragma once

namespace nova {

// ============================================================
//  nova::GeoPoint — ek lat/lon jodi (degrees, WGS84)
//
//      nova::GeoPoint mumbai(19.0760, 72.8777);
//      mumbai.lat;  mumbai.lon;
// ============================================================
struct GeoPoint {
    double lat = 0.0;   // -90 .. 90
    double lon = 0.0;   // -180 .. 180

    GeoPoint() = default;
    GeoPoint(double latitude, double longitude) : lat(latitude), lon(longitude) {}
};

} // namespace nova
