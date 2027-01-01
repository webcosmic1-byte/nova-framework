// ============================================================
//  nova::Geo — haversine, bearing, geohash, polygon, nearby
// ============================================================

#include <nova/Geo/Geo.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace nova {

namespace {

const double kPi = 3.14159265358979323846;
const double kEarthRadiusMetres = 6371008.8;   // mean radius
const char* const kBase32 = "0123456789bcdefghjkmnpqrstuvwxyz";

double toRad(double degrees)
{
    return degrees * kPi / 180.0;
}

double toDeg(double radians)
{
    return radians * 180.0 / kPi;
}

double clampValue(double value, double low, double high)
{
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

// -180..180 ke andar le aao
double wrapLon(double lon)
{
    while (lon > 180.0) {
        lon -= 360.0;
    }
    while (lon < -180.0) {
        lon += 360.0;
    }
    return lon;
}

int base32Index(char ch)
{
    for (int i = 0; i < 32; ++i) {
        if (kBase32[i] == ch) {
            return i;
        }
    }
    return -1;
}

} // namespace

bool Geo::BoundingBox::contains(const GeoPoint& point) const
{
    if (point.lat < minLat || point.lat > maxLat) {
        return false;
    }
    if (minLon <= maxLon) {
        return point.lon >= minLon && point.lon <= maxLon;
    }
    // antimeridian (-180/180) ke aar-paar wala box
    return point.lon >= minLon || point.lon <= maxLon;
}

// ---- distance / direction ----

double Geo::distanceMetres(const GeoPoint& a, const GeoPoint& b)
{
    const double lat1 = toRad(a.lat);
    const double lat2 = toRad(b.lat);
    const double dLat = toRad(b.lat - a.lat);
    const double dLon = toRad(b.lon - a.lon);

    const double sinLat = std::sin(dLat / 2.0);
    const double sinLon = std::sin(dLon / 2.0);
    double h = sinLat * sinLat + std::cos(lat1) * std::cos(lat2) * sinLon * sinLon;
    if (h > 1.0) {
        h = 1.0;
    }
    const double c = 2.0 * std::atan2(std::sqrt(h), std::sqrt(1.0 - h));
    return kEarthRadiusMetres * c;
}

double Geo::distanceKm(const GeoPoint& a, const GeoPoint& b)
{
    return distanceMetres(a, b) / 1000.0;
}

double Geo::bearingDeg(const GeoPoint& from, const GeoPoint& to)
{
    const double lat1 = toRad(from.lat);
    const double lat2 = toRad(to.lat);
    const double dLon = toRad(to.lon - from.lon);

    const double y = std::sin(dLon) * std::cos(lat2);
    const double x = std::cos(lat1) * std::sin(lat2) - std::sin(lat1) * std::cos(lat2) * std::cos(dLon);
    double bearing = toDeg(std::atan2(y, x));
    if (bearing < 0.0) {
        bearing += 360.0;
    }
    return bearing;
}

GeoPoint Geo::midpoint(const GeoPoint& a, const GeoPoint& b)
{
    const double lat1 = toRad(a.lat);
    const double lat2 = toRad(b.lat);
    const double dLon = toRad(b.lon - a.lon);

    const double x = std::cos(lat2) * std::cos(dLon);
    const double y = std::cos(lat2) * std::sin(dLon);
    const double lat3 = std::atan2(std::sin(lat1) + std::sin(lat2),
                                   std::sqrt((std::cos(lat1) + x) * (std::cos(lat1) + x) + y * y));
    const double lon3 = toRad(a.lon) + std::atan2(y, std::cos(lat1) + x);
    return GeoPoint(toDeg(lat3), wrapLon(toDeg(lon3)));
}

GeoPoint Geo::destination(const GeoPoint& from, double bearingDeg, double distanceMetres)
{
    const double angular = distanceMetres / kEarthRadiusMetres;
    const double lat1 = toRad(from.lat);
    const double lon1 = toRad(from.lon);
    const double bearing = toRad(bearingDeg);

    const double lat2 = std::asin(clampValue(std::sin(lat1) * std::cos(angular) +
                                                     std::cos(lat1) * std::sin(angular) * std::cos(bearing),
                                             -1.0, 1.0));
    const double lon2 = lon1 + std::atan2(std::sin(bearing) * std::sin(angular) * std::cos(lat1),
                                          std::cos(angular) - std::sin(lat1) * std::sin(lat2));
    return GeoPoint(toDeg(lat2), wrapLon(toDeg(lon2)));
}

// ---- bounding box ----

Geo::BoundingBox Geo::boundingBox(const GeoPoint& centre, double radiusMetres)
{
    BoundingBox box;
    const double radius = radiusMetres < 0.0 ? 0.0 : radiusMetres;
    const double angular = radius / kEarthRadiusMetres;
    const double latDelta = toDeg(angular);

    box.minLat = centre.lat - latDelta;
    box.maxLat = centre.lat + latDelta;
    if (box.minLat < -90.0) {
        box.minLat = -90.0;
    }
    if (box.maxLat > 90.0) {
        box.maxLat = 90.0;
    }

    double lonDelta = 180.0;
    if (box.minLat > -90.0 && box.maxLat < 90.0) {
        const double cosLat = std::cos(toRad(centre.lat));
        if (cosLat > 1e-12) {
            const double value = std::sin(angular) / cosLat;
            if (value < 1.0) {
                lonDelta = toDeg(std::asin(value));
            }
        }
    }
    if (lonDelta >= 180.0) {
        box.minLon = -180.0;
        box.maxLon = 180.0;
        return box;
    }
    box.minLon = wrapLon(centre.lon - lonDelta);
    box.maxLon = wrapLon(centre.lon + lonDelta);
    return box;
}

// ---- geohash ----

std::string Geo::geohashEncode(const GeoPoint& point, int precision)
{
    if (precision <= 0) {
        precision = 9;
    }
    if (precision > 12) {
        precision = 12;
    }
    double minLat = -90.0;
    double maxLat = 90.0;
    double minLon = -180.0;
    double maxLon = 180.0;
    const double lat = clampValue(point.lat, -90.0, 90.0);
    const double lon = clampValue(point.lon, -180.0, 180.0);

    std::string out;
    out.reserve(static_cast<std::size_t>(precision));
    bool isLon = true;
    int bit = 0;
    int value = 0;
    while (static_cast<int>(out.size()) < precision) {
        if (isLon) {
            const double mid = (minLon + maxLon) / 2.0;
            if (lon >= mid) {
                value = (value << 1) | 1;
                minLon = mid;
            } else {
                value = value << 1;
                maxLon = mid;
            }
        } else {
            const double mid = (minLat + maxLat) / 2.0;
            if (lat >= mid) {
                value = (value << 1) | 1;
                minLat = mid;
            } else {
                value = value << 1;
                maxLat = mid;
            }
        }
        isLon = !isLon;
        ++bit;
        if (bit == 5) {
            out.push_back(kBase32[value]);
            bit = 0;
            value = 0;
        }
    }
    return out;
}

bool Geo::tryGeohashDecode(const std::string& hash, GeoPoint& out)
{
    if (hash.empty()) {
        return false;
    }
    double minLat = -90.0;
    double maxLat = 90.0;
    double minLon = -180.0;
    double maxLon = 180.0;
    bool isLon = true;
    for (const char raw : hash) {
        const char ch = static_cast<char>(std::tolower(static_cast<unsigned char>(raw)));
        const int index = base32Index(ch);
        if (index < 0) {
            return false;
        }
        for (int mask = 16; mask > 0; mask >>= 1) {
            const bool bitSet = (index & mask) != 0;
            if (isLon) {
                const double mid = (minLon + maxLon) / 2.0;
                if (bitSet) {
                    minLon = mid;
                } else {
                    maxLon = mid;
                }
            } else {
                const double mid = (minLat + maxLat) / 2.0;
                if (bitSet) {
                    minLat = mid;
                } else {
                    maxLat = mid;
                }
            }
            isLon = !isLon;
        }
    }
    out.lat = (minLat + maxLat) / 2.0;
    out.lon = (minLon + maxLon) / 2.0;
    return true;
}

GeoPoint Geo::geohashDecode(const std::string& hash)
{
    GeoPoint point;
    if (!tryGeohashDecode(hash, point)) {
        throw std::invalid_argument("nova::Geo: galat geohash '" + hash + "'");
    }
    return point;
}

GeoPoint Geo::geohashCentre(const std::string& hash)
{
    return geohashDecode(hash);
}

std::vector<std::string> Geo::geohashNeighbours(const std::string& hash)
{
    std::vector<std::string> out;
    if (hash.empty()) {
        return out;
    }
    GeoPoint centre;
    if (!tryGeohashDecode(hash, centre)) {
        return out;
    }
    const int precision = static_cast<int>(hash.size());
    const int totalBits = precision * 5;
    const int lonBits = (totalBits + 1) / 2;
    const int latBits = totalBits / 2;
    const double cellHeight = 180.0 / std::pow(2.0, latBits);
    const double cellWidth = 360.0 / std::pow(2.0, lonBits);

    static const int kOrder[8][2] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1},
                                     {0, 1},   {1, -1}, {1, 0},  {1, 1}};
    out.reserve(8);
    for (const auto& offset : kOrder) {
        GeoPoint neighbour(centre.lat + offset[0] * cellHeight, centre.lon + offset[1] * cellWidth);
        // dhruv ke paas lat clamp, lon wrap
        neighbour.lat = clampValue(neighbour.lat, -90.0, 90.0);
        neighbour.lon = wrapLon(neighbour.lon);
        out.push_back(geohashEncode(neighbour, precision));
    }
    return out;
}

// ---- polygon ----

bool Geo::pointInPolygon(const GeoPoint& point, const std::vector<GeoPoint>& polygon)
{
    const std::size_t count = polygon.size();
    if (count < 3) {
        return false;
    }
    bool inside = false;
    for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
        const double latI = polygon[i].lat;
        const double latJ = polygon[j].lat;
        if ((latI > point.lat) == (latJ > point.lat)) {
            continue;
        }
        const double crossLon = (polygon[j].lon - polygon[i].lon) * (point.lat - latI) / (latJ - latI) +
                                polygon[i].lon;
        if (point.lon < crossLon) {
            inside = !inside;
        }
    }
    return inside;
}

// ---- nearby ----

std::vector<Geo::Nearby> Geo::nearby(const GeoPoint& origin, const std::vector<GeoPoint>& points,
                                     double maxRadiusMetres, std::size_t limit)
{
    std::vector<Nearby> out;
    out.reserve(points.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        const double distance = distanceMetres(origin, points[i]);
        if (maxRadiusMetres > 0.0 && distance > maxRadiusMetres) {
            continue;
        }
        Nearby item;
        item.index = i;
        item.point = points[i];
        item.distanceMetres = distance;
        out.push_back(item);
    }
    std::stable_sort(out.begin(), out.end(), [](const Nearby& a, const Nearby& b) {
        return a.distanceMetres < b.distanceMetres;
    });
    if (limit > 0 && out.size() > limit) {
        out.resize(limit);
    }
    return out;
}

} // namespace nova
