# Geo

Header: `#include <nova/Geo.hpp>` (ya `nova/Geo/Geo.hpp`, `nova/Geo/GeoPoint.hpp`)

Distance, bearing, geohash, polygon aur "nearby" sort — sab pure C++ me, koi
third-party library nahi. Distance haversine se, Earth radius 6371008.8 m
(mean radius) — 0.5% ke andar accurate.

```cpp
#include <nova/Geo.hpp>

nova::GeoPoint delhi(28.6139, 77.2090);
nova::GeoPoint mumbai(19.0760, 72.8777);

nova::Geo::distanceKm(delhi, mumbai);        // ~1148.1
nova::Geo::bearingDeg(delhi, mumbai);        // ~203.5 (SSW)
nova::Geo::midpoint(delhi, mumbai);          // beech ka point
auto box = nova::Geo::boundingBox(delhi, 5000);   // 5 km ka box
```

| API | Kaam |
| --- | --- |
| `distanceMetres(a, b)` / `distanceKm(a, b)` | haversine distance |
| `bearingDeg(from, to)` | 0..360, 0 = North, 90 = East |
| `midpoint(a, b)` | dono ke beech ka point (great circle) |
| `destination(from, bearingDeg, metres)` | ek bearing par itni dur ka point |
| `boundingBox(centre, radiusMetres)` | `{minLat, minLon, maxLat, maxLon}` + `contains(point)` |
| `geohashEncode(point, precision = 9)` | base32 geohash (precision 1..12) |
| `geohashDecode(hash)` | cell ka centre; galat hash -> `std::invalid_argument` |
| `tryGeohashDecode(hash, out)` | wahi, `bool` deta hai |
| `geohashCentre(hash)` | `geohashDecode` ka alias |
| `geohashNeighbours(hash)` | 8 padosi cell (NW, N, NE, W, E, SW, S, SE) |
| `pointInPolygon(point, polygon)` | ray casting; 3 se kam point -> `false` |
| `nearby(origin, points, maxRadiusMetres = 0, limit = 0)` | distance ke hisaab se sorted `Nearby{index, point, distanceMetres}` |

## Bounding box

Box radius ke hisaab se **thoda bada** hota hai (great-circle ka math), isliye
usme se filter distance se hi karna chahiye — `nearby()` yahi karta hai.
Pole ke paas box lat me clamp ho jaata hai, aur antimeridian (±180) ke
aar-paar wale box me `minLon > maxLon` ho sakta hai (tab `contains()` wrap
handle karta hai).

## Geohash

```cpp
std::string hash = nova::Geo::geohashEncode(delhi, 7);   // "ttnfucj"
nova::Geo::geohashDecode("u4pruydqqvj");                 // (57.64911, 10.40744) ke aas-paas

for (const std::string& n : nova::Geo::geohashNeighbours("ttnfucj")) {
    // 8 padosi, sab ek hi precision ke
}
```

Precision jitni badi, cell utna chhota: 1 char ~ 5000 km, 6 char ~ 1.2 km,
7 char ~ 150 m, 9 char ~ 5 m. Decode uppercase hash bhi le leta hai;
alphabet me na ho aisa character ho to `tryGeohashDecode` false deta hai.

## Nearby

```cpp
std::vector<nova::GeoPoint> shops = { /* ... */ };

auto near = nova::Geo::nearby(delhi, shops, 3000.0);   // 3 km ke andar, sorted
near[0].index;            // original vector ka index
near[0].distanceMetres;   // 0 se badhta hua

nova::Geo::nearby(delhi, shops, 0.0, 5);   // radius filter nahi, sirf top 5
```
