#include "terrain.h"

#include "surface.h"

namespace vern {
namespace {

constexpr Color kTrack{0.115f, 0.085f, 0.050f};

// A 9 m wide road around the town. A rectangle with round corners.
constexpr float kLoopX = 130.0f, kLoopNorth = -41.0f, kLoopSouth = 130.0f, kLoopCorner = 40.0f;

struct Road {
    float x0, z0, x1, z1;
    Surface surface;
    bool lines;
};
constexpr Road kRoads[] = {
    {-4.5f, -330, 4.5f, 310, Surface::Asphalt, true},            // Main Street, from downtown over the bridge to the farm
    {-90, -46, 90, -36, Surface::Asphalt, false},                // Raven Avenue
    {-160, -135.5f, 160, -126.5f, Surface::Asphalt, true},       // downtown streets
    {-160, -225.5f, 160, -216.5f, Surface::Asphalt, true},
    {-94.5f, -330.5f, 94.5f, -321.5f, Surface::Asphalt, true},
    {-94.5f, -326, -85.5f, -41, Surface::Asphalt, true},         // downtown avenues
    {85.5f, -326, 94.5f, -41, Surface::Asphalt, true},
    {-130, 56, 130, 64, Surface::Asphalt, true},                 // link road through the suburbs
    {-68.5f, -36, -61.5f, 130, Surface::Asphalt, false},         // residential lane
    {61, -36, 69, 130, Surface::Asphalt, false},                 // industrial lane
    {130, 41.5f, 216, 48.5f, Surface::Asphalt, false},           // to the military base
    {-330, 18, -130, 22, Surface::Dirt, false},                  // forest tracks
    {-232, 22, -228, 110, Surface::Dirt, false},
    {-120, 305.5f, 120, 314.5f, Surface::Asphalt, true},         // country road
    {-64, 232, -60, 306, Surface::Dirt, false},                  // farm track
};

bool inside(const Road& r, float x, float z, float margin = 0) {
    return x > r.x0 - margin && x < r.x1 + margin && z > r.z0 - margin && z < r.z1 + margin;
}

float hillHeight(float x, float z) {
    const float r = std::hypot(x, z), a = std::atan2(z, x);
    const float t = std::sqrt(std::max(0.0f, r - 60.0f) / 840.0f);
    if (t < 0.68f) return 0;  // flat out to 450 m
    const float ridge = 0.5f + 0.25f * std::sin(a * 3 + 1) + 0.15f * std::sin(a * 7 + 2) + 0.10f * std::sin(a * 17);
    const float valley = smooth01((std::fabs(z - kRiverZ) - 30.0f) / 120.0f);  // the river has cut through them
    return 120.0f * ridge * valley * std::pow((t - 0.68f) / 0.32f, 1.5f);
}

float groundHeight(float x, float z) {
    const float across = std::fabs(z - kRiverZ);
    if (across < kRiverHalf) return kRiverBed * clampf((kRiverHalf - across) / 6.0f, 0, 1);
    return hillHeight(x, z);
}

}  // namespace

// Distance from the middle of the loop road; negative is inside the loop.
float fromLoop(float x, float z) {
    const float middle = (kLoopNorth + kLoopSouth) * 0.5f, half = (kLoopSouth - kLoopNorth) * 0.5f;
    const float qx = std::fabs(x) - (kLoopX - kLoopCorner), qz = std::fabs(z - middle) - (half - kLoopCorner);
    return std::hypot(std::max(qx, 0.0f), std::max(qz, 0.0f)) + std::min(std::max(qx, qz), 0.0f) - kLoopCorner;
}

Surface surfaceAt(Vec3 p) {
    if (std::fabs(p.z - kRiverZ) < kRiverHalf && p.y < -0.1f) return p.y < kWaterLevel + 0.05f ? Surface::Water : Surface::Grass;
    const bool country = std::hypot(p.x, p.z) > 440.0f;
    if (!country && p.y > 0.08f) return Surface::Concrete;  // pavements, floors, roofs
    for (const Road& r : kRoads) if (inside(r, p.x, p.z)) return r.surface;
    return std::fabs(fromLoop(p.x, p.z)) < kLoopHalf ? Surface::Asphalt : Surface::Grass;
}

const CountryHills& countryHills() {
    static const CountryHills hills = [] {
        CountryHills h;
        std::vector<float> xs, zs;
        for (int i = -30; i <= 30; ++i) xs.push_back(float(i) * 30.0f);
        for (int i = -30; i <= 30; ++i) if (i != 7) zs.push_back(float(i) * 30.0f);
        for (float z : {183.0f, 189.0f, 211.0f, 217.0f}) zs.push_back(z);
        std::sort(zs.begin(), zs.end());
        for (float z : zs) for (float x : xs) h.points.push_back({x, groundHeight(x, z) - 0.02f, z});
        const uint32_t row = uint32_t(xs.size());
        for (uint32_t j = 0; j + 1 < zs.size(); ++j)
            for (uint32_t i = 0; i + 1 < row; ++i) {
                const uint32_t a = j * row + i, d = a + row;
                h.triangles.insert(h.triangles.end(), {a, d, d + 1, a, d + 1, a + 1});
            }
        return h;
    }();
    return hills;
}

void addTerrain(Builder& b) {
    const CountryHills& land = countryHills();
    const uint32_t base = uint32_t(b.mesh.vertices.size());
    for (size_t i = 0; i < land.points.size(); ++i) {
        const Vec3 p = land.points[i];
        const float e = 4.0f, shade = 0.85f + 0.3f * float(hash(uint32_t(i)) & 255) / 255.0f;
        const bool bed = p.y < -0.5f;
        const Vec3 n = normalize(Vec3{hillHeight(p.x - e, p.z) - hillHeight(p.x + e, p.z), 2 * e, hillHeight(p.x, p.z - e) - hillHeight(p.x, p.z + e)});
        b.vertex(p, n, bed ? kTrack : Color{0.066f * shade, 0.085f * shade, 0.033f * shade}, Material::Grass);
    }
    for (size_t i = 0; i + 2 < land.triangles.size(); i += 3) {
        const Vec3 p = land.points[land.triangles[i]];
        const Anchor broad(b, {std::floor(p.x / 240) * 240 + 120, 0, std::floor(p.z / 240) * 240 + 120});  // open country needs no small squares
        b.triangle(base + land.triangles[i], base + land.triangles[i + 1], base + land.triangles[i + 2]);
    }

    // Lawns around the buildings, in pieces small enough to show shadows.
    b.quad({-175, 0, 178}, {350, 0, 0}, {0, 0, -518}, kGrass, Material::Grass, 4.5f);
    b.quad({172, 0, 158}, {170, 0, 0}, {0, 0, -196}, kGrass, Material::Grass, 6.0f);
    b.quad({-130, 0, 330}, {260, 0, 0}, {0, 0, -108}, kGrass, Material::Grass, 6.0f);
    b.quad({-345, 0, 150}, {170, 0, 0}, {0, 0, -190}, kGrass, Material::Grass, 6.0f);

    b.quad({-900, kWaterLevel, kRiverZ + kRiverHalf}, {1800, 0, 0}, {0, 0, -2 * kRiverHalf}, {0.030f, 0.045f, 0.038f}, Material::Water, 36.0f);
}

void addRoads(Builder& b) {
    float level = 0.004f;
    for (const Road& r : kRoads) {
        const bool alongX = r.x1 - r.x0 > r.z1 - r.z0;
        const Color c = r.surface == Surface::Dirt ? kTrack : kAsphalt;
        level += 0.0006f;  // crossing roads must not flicker against each other
        b.quad({r.x0, level, r.z1}, {r.x1 - r.x0, 0, 0}, {0, 0, r.z0 - r.z1}, c, Material::Asphalt, 2.2f);
        if (!r.lines) continue;
        const float middle = alongX ? (r.z0 + r.z1) * 0.5f : (r.x0 + r.x1) * 0.5f, half = alongX ? (r.z1 - r.z0) * 0.5f : (r.x1 - r.x0) * 0.5f;
        const float from = alongX ? r.x0 : r.z0, to = alongX ? r.x1 : r.z1;
        const auto clear = [&](float along, float side) {  // no lines across another road
            const float x = alongX ? along : side, z = alongX ? side : along;
            if (std::fabs(fromLoop(x, z)) < kLoopHalf + 1) return false;
            for (const Road& o : kRoads) if (&o != &r && o.surface == Surface::Asphalt && inside(o, x, z, 1.0f)) return false;
            return true;
        };
        const auto line = [&](float a, float e, float side, float width) {
            if (alongX) b.quad({a, 0.018f, side + width}, {e - a, 0, 0}, {0, 0, -2 * width}, kPaint, Material::Asphalt, 3.0f);
            else b.quad({side - width, 0.018f, e}, {2 * width, 0, 0}, {0, 0, a - e}, kPaint, Material::Asphalt, 3.0f);
        };
        for (float a = from + 1.5f; a + 3 < to; a += 6) if (clear(a, middle) && clear(a + 3, middle)) line(a, a + 3, middle, 0.07f);
        for (float side : {middle - half + 0.4f, middle + half - 0.4f})
            for (float a = from; a < to - 0.1f; a += 6) if (clear(a, side) && clear(std::min(a + 6, to), side)) line(a, std::min(a + 6, to), side, 0.05f);
    }
    // Finer road surface near the starting point, where you look at it up close.
    b.quad({-4.5f, 0.016f, 24}, {9, 0, 0}, {0, 0, -58}, kAsphalt, Material::Asphalt, 0.5f);
    for (float z = 22.5f; z > -33; z -= 6) b.quad({-0.07f, 0.020f, z}, {0.14f, 0, 0}, {0, 0, -3}, kPaint, Material::Asphalt, 1.0f);
    for (float x = -4.0f; x < 3.9f; x += 1.0f) b.quad({x, 0.020f, -32.6f}, {0.5f, 0, 0}, {0, 0, -2.4f}, kPaint, Material::Asphalt, 0.6f);  // crossing

    // The loop: walk around it from one end of Raven Avenue to the other.
    std::vector<Vec3> at, out;  // centre line and the direction away from town
    const auto straight = [&](Vec3 from, Vec3 to, Vec3 normal) {
        const int n = int(std::ceil(length(to - from) / 4.0f));
        for (int i = 0; i < n; ++i) { at.push_back(mix(from, to, float(i) / float(n))); out.push_back(normal); }
    };
    const auto corner = [&](Vec3 centre, float start) {
        for (int i = 0; i < 20; ++i) {
            const float a = start + 0.5f * kPi * float(i) / 20.0f;
            const Vec3 d{std::cos(a), 0, std::sin(a)};
            at.push_back(centre + d * kLoopCorner);
            out.push_back(d);
        }
    };
    const float x = kLoopX - kLoopCorner, n = kLoopNorth + kLoopCorner, s = kLoopSouth - kLoopCorner;
    corner({x, 0, n}, -0.5f * kPi);
    straight({kLoopX, 0, n}, {kLoopX, 0, s}, {1, 0, 0});
    corner({x, 0, s}, 0);
    straight({x, 0, kLoopSouth}, {-x, 0, kLoopSouth}, {0, 0, 1});
    corner({-x, 0, s}, 0.5f * kPi);
    straight({-kLoopX, 0, s}, {-kLoopX, 0, n}, {-1, 0, 0});
    corner({-x, 0, n}, kPi);
    at.push_back({-x, 0, kLoopNorth});
    out.push_back({0, 0, -1});

    const auto crossing = [&](Vec3 p) { for (const Road& r : kRoads) if (inside(r, p.x, p.z, 1.0f)) return true; return false; };
    const auto strip = [&](float from, float to, float y, int across, Color c, size_t first, size_t last) {
        const uint32_t base = uint32_t(b.mesh.vertices.size()), row = uint32_t(across + 1);
        for (size_t i = first; i <= last; ++i)
            for (int k = 0; k <= across; ++k)
                b.vertex(at[i] + out[i] * mixf(from, to, float(k) / float(across)) + Vec3{0, y, 0}, {0, 1, 0}, c, Material::Asphalt);
        for (uint32_t i = 0; i < uint32_t(last - first); ++i)
            for (uint32_t k = 0; k < uint32_t(across); ++k) {
                const uint32_t a = base + i * row + k;
                b.triangle(a, a + row, a + row + 1);
                b.triangle(a, a + row + 1, a + 1);
            }
    };
    strip(-kLoopHalf, kLoopHalf, 0.003f, 4, kAsphalt, 0, at.size() - 1);
    for (size_t i = 0; i + 1 < at.size(); ++i) {
        for (float e : {-4.1f, 4.1f})
            if (!crossing(at[i] + out[i] * e) && !crossing(at[i + 1] + out[i + 1] * e)) strip(e - 0.05f, e + 0.05f, 0.018f, 1, kPaint, i, i + 1);
        if (i % 2 == 0 && !crossing(at[i]) && !crossing(at[i + 1])) strip(-0.07f, 0.07f, 0.018f, 1, kPaint, i, i + 1);
    }
    // Marker posts on the outside show the road's shape from a distance.
    for (size_t i = 3; i < at.size(); i += 5) {
        const Vec3 c = at[i] + out[i] * 5.6f;
        if (crossing(c)) continue;
        const Color white{0.55f, 0.54f, 0.50f}, red{0.60f, 0.07f, 0.03f};
        b.box({c.x - 0.05f, 0, c.z - 0.05f}, {c.x + 0.05f, 0.95f, c.z + 0.05f}, white, Material::Plain, white, Material::Plain, 1.0f, true, false);
        b.box({c.x - 0.055f, 0.72f, c.z - 0.055f}, {c.x + 0.055f, 0.84f, c.z + 0.055f}, red, Material::Plain, red, Material::Plain, 1.0f, false, false);
    }

    // Bridge over the river: deck, pavements, railings and piers.
    const float z0 = kRiverZ - kRiverHalf - 1, z1 = kRiverZ + kRiverHalf + 1;
    const Color stone{0.25f, 0.245f, 0.23f};
    b.box({-6.2f, -0.55f, z0}, {6.2f, 0, z1}, stone, Material::Concrete, stone, Material::Concrete, 2.0f);
    for (float side : {-1.0f, 1.0f}) {
        b.box(lowest({side * 4.5f, 0, z0}, {side * 6.2f, 0, z0}), highest({side * 4.5f, 0.14f, z1}, {side * 6.2f, 0.14f, z1}), kPavement, Material::Concrete, 1.5f);
        for (float y : {0.55f, 1.05f}) b.box({side * 6.05f - 0.04f, y - 0.04f, z0}, {side * 6.05f + 0.04f, y + 0.04f, z1}, kSteel, Material::Metal, 4.0f);
        for (float z = z0 + 0.1f; z < z1; z += 2.22f) b.box({side * 6.05f - 0.05f, 0.14f, z - 0.05f}, {side * 6.05f + 0.05f, 1.05f, z + 0.05f}, kSteel, Material::Metal, 2.0f, false);
        b.solid({side * 6.05f - 0.06f, 0, z0}, {side * 6.05f + 0.06f, 1.09f, z1});
    }
    for (float z : {kRiverZ - 6, kRiverZ + 6}) b.box({-5.2f, kRiverBed - 0.5f, z - 0.6f}, {5.2f, -0.55f, z + 0.6f}, stone, Material::Concrete, 1.5f);
}

}  // namespace vern
