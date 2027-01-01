#include "scene.h"

#include "surface.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {

constexpr float kPi = 3.14159265f;

struct Color {
    float r, g, b;  // linear
};

// ---------------------------------------------------------------- utilities

uint32_t hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

// Repeatable random numbers, so the map is identical on every headset.
struct Random {
    uint32_t state;
    float next() { state = hash(state + 0x9e3779b9U); return float(state >> 8) / 16777216.0f; }
    float range(float lo, float hi) { return lo + (hi - lo) * next(); }
};

uint8_t toUnorm(float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }
int8_t toSnorm(float v) { return int8_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f)); }

// ---------------------------------------------------------------- occluders
// Simple shapes that stand in for the real geometry when baking shadows.

struct Occluder {
    Vec3 lo, hi;     // bounding box
    bool sphere;     // if true: an ellipsoid filling the box
};

bool rayHits(const Occluder& o, Vec3 origin, Vec3 dir, float maxDist) {
    if (o.sphere) {
        const Vec3 c = (o.lo + o.hi) * 0.5f;
        const Vec3 r = (o.hi - o.lo) * 0.5f;
        const Vec3 p{(origin.x - c.x) / r.x, (origin.y - c.y) / r.y, (origin.z - c.z) / r.z};
        const Vec3 d{dir.x / r.x, dir.y / r.y, dir.z / r.z};
        const float a = dot(d, d), b = dot(p, d), k = dot(p, p) - 1.0f;
        if (k < 0.0f) return false;  // started inside: the surface shades itself
        const float disc = b * b - a * k;
        if (disc < 0.0f) return false;
        const float t = (-b - std::sqrt(disc)) / a;
        return t > 0.0f && t < maxDist;
    }
    float t0 = 0.0f, t1 = maxDist;
    const float org[3] = {origin.x, origin.y, origin.z};
    const float dr[3] = {dir.x, dir.y, dir.z};
    const float lo[3] = {o.lo.x, o.lo.y, o.lo.z};
    const float hi[3] = {o.hi.x, o.hi.y, o.hi.z};
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(dr[i]) < 1e-7f) {
            if (org[i] < lo[i] || org[i] > hi[i]) return false;
            continue;
        }
        float a = (lo[i] - org[i]) / dr[i];
        float b = (hi[i] - org[i]) / dr[i];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 >= t1) return false;
    }
    return true;
}

// ---------------------------------------------------------------- builder

class Builder {
public:
    SceneMesh mesh;
    std::vector<Occluder> occluders;

    uint32_t vertex(Vec3 p, Vec3 n, Color c, Material m) {
        Vertex v{};
        v.position[0] = p.x; v.position[1] = p.y; v.position[2] = p.z;
        v.normal[0] = toSnorm(n.x); v.normal[1] = toSnorm(n.y); v.normal[2] = toSnorm(n.z);
        v.color[0] = toUnorm(c.r); v.color[1] = toUnorm(c.g); v.color[2] = toUnorm(c.b);
        v.color[3] = 255;
        v.surface[0] = 255; v.surface[1] = 255; v.surface[2] = uint8_t(m);
        mesh.vertices.push_back(v);
        return uint32_t(mesh.vertices.size() - 1);
    }

    void triangle(uint32_t a, uint32_t b, uint32_t c) {
        mesh.indices.insert(mesh.indices.end(), {a, b, c});
    }

    // Flat rectangle: corner + two edges. The front face is cross(edgeU, edgeV).
    // It is split into cells no larger than `cell` so baked light has detail.
    void quad(Vec3 corner, Vec3 edgeU, Vec3 edgeV, Color c, Material m, float cell) {
        const Vec3 n = normalize(cross(edgeU, edgeV));
        const int nu = std::max(1, int(std::ceil(length(edgeU) / cell)));
        const int nv = std::max(1, int(std::ceil(length(edgeV) / cell)));
        const uint32_t base = uint32_t(mesh.vertices.size());
        // Line the window grid up with the wall's lower-numbered corner.
        const Vec3 far = corner + edgeU;
        const float along = std::fabs(n.x) > std::fabs(n.z) ? std::min(corner.z, far.z) : std::min(corner.x, far.x);
        const float bays = along / kBayWidth;
        const uint8_t gridStart = m == Material::Facade ? toUnorm(bays - std::floor(bays)) : uint8_t(0);
        for (int j = 0; j <= nv; ++j)
            for (int i = 0; i <= nu; ++i) {
                const uint32_t v = vertex(corner + edgeU * (float(i) / nu) + edgeV * (float(j) / nv), n, c, m);
                mesh.vertices[v].surface[3] = gridStart;
            }
        for (int j = 0; j < nv; ++j) {
            for (int i = 0; i < nu; ++i) {
                const uint32_t a = base + uint32_t(j * (nu + 1) + i);
                const uint32_t b = a + 1, d = a + uint32_t(nu + 1), e = d + 1;
                triangle(a, b, e);
                triangle(a, e, d);
            }
        }
    }

    // Axis-aligned box without its (never visible) bottom face.
    void box(Vec3 lo, Vec3 hi, Color side, Material sideMat, Color top, Material topMat,
             float cell = 1.5f, bool occlude = true, bool solid = true) {
        const Vec3 d = hi - lo;
        quad({lo.x, lo.y, hi.z}, {d.x, 0, 0}, {0, d.y, 0}, side, sideMat, cell);   // +Z
        quad({hi.x, lo.y, lo.z}, {-d.x, 0, 0}, {0, d.y, 0}, side, sideMat, cell);  // -Z
        quad({hi.x, lo.y, hi.z}, {0, 0, -d.z}, {0, d.y, 0}, side, sideMat, cell);  // +X
        quad({lo.x, lo.y, lo.z}, {0, 0, d.z}, {0, d.y, 0}, side, sideMat, cell);   // -X
        quad({lo.x, hi.y, hi.z}, {d.x, 0, 0}, {0, 0, -d.z}, top, topMat, cell);    // +Y
        if (lo.y > 0.05f)  // raised boxes are visible from below
            quad({lo.x, lo.y, lo.z}, {d.x, 0, 0}, {0, 0, d.z}, side, sideMat, cell);
        if (occlude) occluders.push_back({lo, hi, false});
        if (solid) mesh.solids.push_back({lo, hi, false});
    }

    void box(Vec3 lo, Vec3 hi, Color c, Material m, float cell = 1.5f) { box(lo, hi, c, m, c, m, cell); }

    // Cylinder (or cone section) from `a` to `b`.
    void cylinder(Vec3 a, Vec3 b, float ra, float rb, int sides, Color c, Material m,
                  bool caps = true) {
        const Vec3 axis = normalize(b - a);
        const Vec3 ref = std::fabs(axis.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        const Vec3 u = normalize(cross(ref, axis));
        const Vec3 v = cross(axis, u);
        const uint32_t base = uint32_t(mesh.vertices.size());
        for (int i = 0; i <= sides; ++i) {
            const float t = 2.0f * kPi * float(i) / float(sides);
            const Vec3 n = u * std::cos(t) + v * std::sin(t);
            vertex(a + n * ra, n, c, m);
            vertex(b + n * rb, n, c, m);
        }
        for (int i = 0; i < sides; ++i) {
            const uint32_t p = base + uint32_t(i) * 2;
            triangle(p, p + 2, p + 3);
            triangle(p, p + 3, p + 1);
        }
        if (caps) {
            for (int end = 0; end < 2; ++end) {
                const Vec3 centre = end ? b : a;
                const Vec3 n = end ? axis : axis * -1.0f;
                const float r = end ? rb : ra;
                const uint32_t mid = vertex(centre, n, c, m);
                for (int i = 0; i <= sides; ++i) {
                    const float t = 2.0f * kPi * float(i) / float(sides);
                    vertex(centre + (u * std::cos(t) + v * std::sin(t)) * r, n, c, m);
                }
                for (int i = 0; i < sides; ++i) {
                    const uint32_t p = mid + 1 + uint32_t(i);
                    if (end) triangle(mid, p, p + 1); else triangle(mid, p + 1, p);
                }
            }
        }
        const float r = std::max(ra, rb);
        const Vec3 pad{r, r, r};
        // Only near-vertical cylinders make a believable box shadow.
        if (std::fabs(axis.y) > 0.9f) {
            const Vec3 in{r * 0.8f, 0, r * 0.8f};
            mesh.solids.push_back({Vec3{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)} - in,
                                   Vec3{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)} + in, false});
            occluders.push_back({Vec3{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)} - in,
                                 Vec3{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)} + in, false});
        } else {
            occluders.push_back({Vec3{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)} - pad * 0.7f,
                                 Vec3{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)} + pad * 0.7f, true});
        }
    }

    // Lumpy ball of leaves.
    void leafBall(Vec3 centre, Vec3 radius, Color c, uint32_t seed) {
        constexpr int kRings = 9, kSides = 12;
        const uint32_t base = uint32_t(mesh.vertices.size());
        for (int j = 0; j <= kRings; ++j) {
            const float phi = kPi * float(j) / kRings;
            for (int i = 0; i <= kSides; ++i) {
                const float th = 2.0f * kPi * float(i) / kSides;
                const Vec3 n{std::sin(phi) * std::cos(th), std::cos(phi), std::sin(phi) * std::sin(th)};
                // Seam columns and poles must agree, or the ball splits open.
                const bool pole = j == 0 || j == kRings;
                const uint32_t key = pole ? uint32_t(j) * 97u : uint32_t(j) * 97u + uint32_t(i % kSides);
                const float bump = 0.80f + 0.35f * float(hash(seed * 7919u + key) & 255) / 255.0f;
                const float tint = 0.75f + 0.5f * float(hash(seed * 104729u + key) & 255) / 255.0f;
                const Vec3 p{centre.x + n.x * radius.x * bump, centre.y + n.y * radius.y * bump,
                             centre.z + n.z * radius.z * bump};
                vertex(p, n, {c.r * tint, c.g * tint, c.b * tint}, Material::Foliage);
            }
        }
        for (int j = 0; j < kRings; ++j) {
            for (int i = 0; i < kSides; ++i) {
                const uint32_t a = base + uint32_t(j * (kSides + 1) + i);
                const uint32_t b = a + 1, d = a + kSides + 1, e = d + 1;
                if (j != 0) triangle(a, b, e);
                if (j != kRings - 1) triangle(a, e, d);
            }
        }
        occluders.push_back({centre - radius * 0.92f, centre + radius * 0.92f, true});
    }

    void bakeLight();
};

// Bakes soft sun shadows and ambient occlusion into the vertices once, at
// start-up. At run time the lighting then costs almost nothing.
void Builder::bakeLight() {
    const Vec3 sun = sunDirection();
    const Vec3 su = normalize(cross({0, 1, 0}, sun));
    const Vec3 sv = cross(sun, su);
    constexpr float kSoft = 0.02f;       // sun's apparent radius (soft shadow edge)
    constexpr float kBakeRange = 120.0f; // beyond this, leave fully lit

    // Every shadow ray points almost the same way, so flatten the occluders
    // along that direction into a 2D grid: each vertex then tests only a few.
    constexpr int kGrid = 96;
    constexpr float kHalf = 180.0f, kCell = 2.0f * kHalf / kGrid;
    std::vector<std::vector<uint32_t>> grid(kGrid * kGrid);
    const auto cellOf = [](float v) { return std::clamp(int((v + kHalf) / kCell), 0, kGrid - 1); };
    for (uint32_t i = 0; i < occluders.size(); ++i) {
        const Occluder& o = occluders[i];
        float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
        for (int k = 0; k < 8; ++k) {
            const Vec3 p{k & 1 ? o.hi.x : o.lo.x, k & 2 ? o.hi.y : o.lo.y, k & 4 ? o.hi.z : o.lo.z};
            u0 = std::min(u0, dot(p, su)); u1 = std::max(u1, dot(p, su));
            v0 = std::min(v0, dot(p, sv)); v1 = std::max(v1, dot(p, sv));
        }
        const float pad = 2.5f;
        for (int y = cellOf(v0 - pad); y <= cellOf(v1 + pad); ++y)
            for (int x = cellOf(u0 - pad); x <= cellOf(u1 + pad); ++x)
                grid[size_t(y * kGrid + x)].push_back(i);
    }

    constexpr int kAoRays = 12;
    constexpr float kAoRange = 4.0f;
    std::vector<uint32_t> nearby;
    for (Vertex& vert : mesh.vertices) {
        const Material m = Material(vert.surface[2]);
        const Vec3 p{vert.position[0], vert.position[1], vert.position[2]};
        if (m == Material::Emissive || std::fabs(p.x) > kBakeRange || std::fabs(p.z) > kBakeRange) continue;
        const Vec3 n = normalize(Vec3{vert.normal[0] / 127.0f, vert.normal[1] / 127.0f, vert.normal[2] / 127.0f});
        const Vec3 origin = p + n * 0.03f;

        if (dot(n, sun) > 0.0f) {
            const auto& cell = grid[size_t(cellOf(dot(origin, sv)) * kGrid + cellOf(dot(origin, su)))];
            int lit = 0;
            constexpr int kSunRays = 5;
            for (int r = 0; r < kSunRays; ++r) {
                const float a = 2.0f * kPi * float(r) / (kSunRays - 1);
                const float s = r == 0 ? 0.0f : kSoft;
                const Vec3 d = normalize(sun + su * (std::cos(a) * s) + sv * (std::sin(a) * s));
                bool blocked = false;
                for (uint32_t i : cell)
                    if (rayHits(occluders[i], origin, d, 300.0f)) { blocked = true; break; }
                if (!blocked) ++lit;
            }
            vert.surface[0] = toUnorm(float(lit) / kSunRays);
        } else {
            vert.surface[0] = 0;
        }

        nearby.clear();
        for (uint32_t i = 0; i < occluders.size(); ++i) {
            const Occluder& o = occluders[i];
            if (origin.x > o.lo.x - kAoRange && origin.x < o.hi.x + kAoRange &&
                origin.y > o.lo.y - kAoRange && origin.y < o.hi.y + kAoRange &&
                origin.z > o.lo.z - kAoRange && origin.z < o.hi.z + kAoRange) nearby.push_back(i);
        }
        float open = 0, total = 0;
        for (int r = 0; r < kAoRays; ++r) {  // Fibonacci hemisphere around the normal
            const float z = (float(r) + 0.5f) / kAoRays;
            const float rad = std::sqrt(1.0f - z * z), a = 2.3999632f * float(r);
            const Vec3 ref = std::fabs(n.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
            const Vec3 t = normalize(cross(ref, n)), b = cross(n, t);
            const Vec3 d = t * (rad * std::cos(a)) + b * (rad * std::sin(a)) + n * z;
            total += z;
            bool blocked = d.y < 0.0f && origin.y + d.y * kAoRange < 0.0f && n.y < 0.5f && origin.y < 1.0f;
            for (size_t i = 0; i < nearby.size() && !blocked; ++i)
                blocked = rayHits(occluders[nearby[i]], origin, d, kAoRange);
            if (!blocked) open += z;
        }
        vert.surface[1] = toUnorm(0.25f + 0.75f * open / total);
    }
}

// ---------------------------------------------------------------- the block
// Layout, seen from above (player at the origin looking toward -Z):
//   main road   |x| < 4.5, running along Z
//   cross road  -46 < z < -36, running along X
//   pavements   4.5 < |x| < 8
//   buildings   |x| > 8

constexpr float kStorey = 3.2f;
constexpr Color kAsphalt{0.055f, 0.057f, 0.060f};
constexpr Color kPavement{0.30f, 0.29f, 0.27f};
constexpr Color kPaint{0.62f, 0.60f, 0.55f};
constexpr Color kSteel{0.16f, 0.17f, 0.18f};

// A 9 m wide road around the town that joins both ends of the cross street and
// the main road, so there is somewhere to drive. A rectangle with round corners.
constexpr float kLoopX = 130.0f, kLoopNorth = -41.0f, kLoopSouth = 130.0f, kLoopCorner = 40.0f, kLoopHalf = 4.5f;

// Distance from the middle of the loop road; negative is inside the loop.
float fromLoop(float x, float z) {
    const float middle = (kLoopNorth + kLoopSouth) * 0.5f, half = (kLoopSouth - kLoopNorth) * 0.5f;
    const float qx = std::fabs(x) - (kLoopX - kLoopCorner), qz = std::fabs(z - middle) - (half - kLoopCorner);
    return std::hypot(std::max(qx, 0.0f), std::max(qz, 0.0f)) + std::min(std::max(qx, qz), 0.0f) - kLoopCorner;
}

void addLoopRoad(Builder& b) {
    // Walk around the loop from one end of the cross street to the other.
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
    strip(-kLoopHalf, kLoopHalf, 0.004f, 4, kAsphalt, 0, at.size() - 1);
    for (float e : {-4.1f, 4.1f}) strip(e - 0.05f, e + 0.05f, 0.012f, 1, kPaint, 0, at.size() - 1);
    for (size_t i = 2; i + 1 < at.size(); i += 2) strip(-0.07f, 0.07f, 0.012f, 1, kPaint, i, i + 1);
    // The main road carries on south to meet it.
    b.quad({-4.5f, 0.002f, kLoopSouth}, {9, 0, 0}, {0, 0, -60}, kAsphalt, Material::Asphalt, 2.5f);
    for (float z = 120; z > 72; z -= 6) b.quad({-0.07f, 0.010f, z}, {0.14f, 0, 0}, {0, 0, -3}, kPaint, Material::Asphalt, 1.5f);
    // Marker posts on the outside show the road's shape from a distance.
    for (size_t i = 3; i < at.size(); i += 5) {
        const Vec3 c = at[i] + out[i] * 5.6f;
        b.box({c.x - 0.05f, 0, c.z - 0.05f}, {c.x + 0.05f, 0.95f, c.z + 0.05f}, {0.55f, 0.54f, 0.50f}, Material::Plain, {0.55f, 0.54f, 0.50f}, Material::Plain, 1.0f, true, false);
        b.box({c.x - 0.055f, 0.72f, c.z - 0.055f}, {c.x + 0.055f, 0.84f, c.z + 0.055f}, {0.60f, 0.07f, 0.03f}, Material::Plain, {0.60f, 0.07f, 0.03f}, Material::Plain, 1.0f, false, false);
    }
}

void addGround(Builder& b) {
    b.quad({-4.5f, 0, 70}, {9, 0, 0}, {0, 0, -140}, kAsphalt, Material::Asphalt, 0.5f);
    for (int side = -1; side <= 1; side += 2) {
        const float x0 = side < 0 ? -90.0f : 4.5f;
        b.quad({x0, 0, -36}, {85.5f, 0, 0}, {0, 0, -10}, kAsphalt, Material::Asphalt, 1.0f);
        // Grass lots, cut around the roads.
        b.quad({x0, 0, 70}, {85.5f, 0, 0}, {0, 0, -106}, {0.075f, 0.095f, 0.035f}, Material::Grass, 1.5f);
        b.quad({x0, 0, -46}, {85.5f, 0, 0}, {0, 0, -24}, {0.075f, 0.095f, 0.035f}, Material::Grass, 1.5f);
        // Pavements with a raised kerb.
        const float w0 = side < 0 ? -8.0f : 4.5f;
        b.box({w0, 0, -35.5f}, {w0 + 3.5f, 0.14f, 70}, kPavement, Material::Concrete, kPavement,
              Material::Concrete, 0.6f, false);
        b.box({w0, 0, -70}, {w0 + 3.5f, 0.14f, -46.5f}, kPavement, Material::Concrete, kPavement,
              Material::Concrete, 0.6f, false);
    }
    // Lane markings: a dashed centre line, edge lines and a crossing.
    for (float z = 66; z > -70; z -= 6) {
        if (z < -30 && z > -50) continue;
        b.quad({-0.07f, 0.008f, z}, {0.14f, 0, 0}, {0, 0, -3}, kPaint, Material::Asphalt, 1.0f);
    }
    for (int side = -1; side <= 1; side += 2) {
        b.quad({side * 4.1f - 0.05f, 0.008f, 70}, {0.1f, 0, 0}, {0, 0, -103}, kPaint, Material::Asphalt, 1.0f);
    }
    for (float x = -4.0f; x < 3.9f; x += 1.0f)
        b.quad({x, 0.008f, -32.6f}, {0.5f, 0, 0}, {0, 0, -2.4f}, kPaint, Material::Asphalt, 0.6f);

    addLoopRoad(b);

    // Open country and a ring of hills out to 900 m, to give a real horizon.
    const CountryHills& hills = countryHills();
    const uint32_t base = uint32_t(b.mesh.vertices.size());
    for (size_t i = 0; i < hills.points.size(); ++i) {
        const float shade = 0.8f + 0.4f * float(hash(uint32_t(i)) & 255) / 255.0f;
        b.vertex(hills.points[i], {0, 1, 0}, {0.060f * shade, 0.078f * shade, 0.032f * shade}, Material::Grass);
    }
    for (uint32_t i : hills.triangles) b.mesh.indices.push_back(base + i);
}

void addBuilding(Builder& b, Vec3 lo, Vec3 size, Color wall, Random& rng) {
    const Vec3 hi = lo + size;
    const Color roof{0.10f, 0.10f, 0.10f}, trim{wall.r * 0.7f, wall.g * 0.7f, wall.b * 0.7f};
    b.box(lo, hi, wall, Material::Facade, roof, Material::Concrete);
    // Parapet around the roof edge.
    constexpr float t = 0.3f, h = 0.9f;
    b.box({lo.x, hi.y, lo.z}, {hi.x, hi.y + h, lo.z + t}, trim, Material::Concrete);
    b.box({lo.x, hi.y, hi.z - t}, {hi.x, hi.y + h, hi.z}, trim, Material::Concrete);
    b.box({lo.x, hi.y, lo.z + t}, {lo.x + t, hi.y + h, hi.z - t}, trim, Material::Concrete);
    b.box({hi.x - t, hi.y, lo.z + t}, {hi.x, hi.y + h, hi.z - t}, trim, Material::Concrete);
    // Roof machinery.
    for (int i = 0; i < 2; ++i) {
        const float x = rng.range(lo.x + 1.5f, hi.x - 4.0f), z = rng.range(lo.z + 1.5f, hi.z - 4.0f);
        b.box({x, hi.y, z}, {x + rng.range(1.2f, 2.4f), hi.y + rng.range(1.0f, 2.2f), z + rng.range(1.2f, 2.4f)},
              {0.35f, 0.36f, 0.36f}, Material::Metal);
    }
    // Door and canopy on the side that faces the main road.
    const bool right = lo.x > 0;
    const float face = right ? lo.x : hi.x, dir = right ? -1.0f : 1.0f;
    const float zc = (lo.z + hi.z) * 0.5f;
    const auto slab = [&](float out0, float out1, float y0, float y1, float halfZ, Color c, Material m) {
        const float a = face + dir * out0, e = face + dir * out1;
        b.box({std::min(a, e), y0, zc - halfZ}, {std::max(a, e), y1, zc + halfZ}, c, m);
    };
    slab(0.0f, 0.06f, 0.14f, 2.45f, 0.85f, {0.07f, 0.09f, 0.10f}, Material::Metal);
    slab(0.0f, 1.30f, 2.70f, 2.85f, 1.50f, trim, Material::Metal);
}

void addTree(Builder& b, float x, float z, float height, uint32_t seed) {
    Random rng{seed};
    const Color bark{0.07f, 0.05f, 0.035f}, leaf{0.075f, 0.12f, 0.032f};
    b.cylinder({x, 0, z}, {x, height * 0.55f, z}, 0.20f, 0.12f, 8, bark, Material::Plain, false);
    const float r = height * 0.24f;
    b.leafBall({x, height * 0.72f, z}, {r * 1.25f, r * 1.05f, r * 1.25f}, leaf, seed);
    for (int i = 0; i < 3; ++i) {
        const float a = rng.range(0, 2 * kPi), d = r * 0.75f;
        b.leafBall({x + std::cos(a) * d, height * rng.range(0.56f, 0.70f), z + std::sin(a) * d},
                   {r * 0.8f, r * 0.7f, r * 0.8f}, leaf, seed * 31u + uint32_t(i));
    }
}

void addStreetLamp(Builder& b, float x, float z) {
    const float reach = x > 0 ? -1.8f : 1.8f;
    b.cylinder({x, 0.14f, z}, {x, 6.2f, z}, 0.09f, 0.06f, 8, kSteel, Material::Metal);
    b.cylinder({x, 6.1f, z}, {x + reach, 6.35f, z}, 0.045f, 0.045f, 6, kSteel, Material::Metal);
    const float head = x + reach;
    b.box({head - 0.3f, 6.28f, z - 0.13f}, {head + 0.3f, 6.42f, z + 0.13f}, kSteel, Material::Metal);
}

// Sloped concrete road barrier, running along X or Z.
void addBarrier(Builder& b, float x, float z, bool alongX) {
    const Color c{0.34f, 0.33f, 0.31f};
    const auto part = [&](float halfWidth, float y0, float y1) {
        if (alongX) b.box({x - 1.5f, y0, z - halfWidth}, {x + 1.5f, y1, z + halfWidth}, c, Material::Concrete, 0.5f);
        else b.box({x - halfWidth, y0, z - 1.5f}, {x + halfWidth, y1, z + 1.5f}, c, Material::Concrete, 0.5f);
    };
    part(0.30f, 0.0f, 0.18f);
    part(0.20f, 0.18f, 0.42f);
    part(0.11f, 0.42f, 0.95f);
}

// A wall ladder that leads to a roof. `z` is the wall's face; rungs stick out toward +Z.
void addLadder(Builder& b, float x, float z, float top) {
    constexpr float kOut = 0.16f, kHalf = 0.24f;
    for (int s = -1; s <= 1; s += 2)
        b.box({x + s * kHalf - 0.02f, 0.0f, z + kOut - 0.03f}, {x + s * kHalf + 0.02f, top, z + kOut + 0.03f},
              kSteel, Material::Metal, kSteel, Material::Metal, 1.5f, true, false);
    for (float y = 0.3f; y < top - 0.05f; y += 0.3f)
        b.box({x - kHalf, y - 0.014f, z + kOut - 0.014f}, {x + kHalf, y + 0.014f, z + kOut + 0.014f},
              {0.30f, 0.30f, 0.29f}, Material::Metal, {0.30f, 0.30f, 0.29f}, Material::Metal, 1.0f, false, false);
    b.mesh.solids.push_back({{x - kHalf, 0.0f, z}, {x + kHalf, top, z + kOut + 0.03f}, true});
}

// Folding table that holds the loose objects near the starting point.
void addTable(Builder& b, Vec3 lo, Vec3 hi) {
    b.box({lo.x, hi.y - 0.045f, lo.z}, hi, {0.20f, 0.155f, 0.10f}, Material::Plain, 0.3f);
    for (int i = 0; i < 4; ++i) {
        const float x = i & 1 ? hi.x - 0.06f : lo.x + 0.06f, z = i & 2 ? hi.z - 0.06f : lo.z + 0.06f;
        b.cylinder({x, lo.y, z}, {x, hi.y - 0.045f, z}, 0.018f, 0.018f, 8, kSteel, Material::Metal, false);
    }
}

void addCheckpoint(Builder& b) {
    addBarrier(b, -3.3f, -17.0f, true);  // the lane between them is wide enough for the jeep
    addBarrier(b, 3.4f, -20.5f, true);
    // Sandbag wall: rows of flattened bags, offset like bricks.
    Random rng{77};
    for (int row = 0; row < 5; ++row) {
        for (int i = 0; i < 4 - (row & 1); ++i) {
            const float bx = 2.25f + 0.58f * float(i) + (row & 1 ? 0.29f : 0.0f), y = 0.19f * float(row);
            const float k = rng.range(0.85f, 1.1f);
            b.box({bx, y, -15.4f}, {bx + 0.55f, y + 0.18f, -15.05f},
                  {0.27f * k, 0.22f * k, 0.13f * k}, Material::Concrete, 0.3f);
        }
    }
    // Guard mast with a slowly blinking warning lamp.
    b.cylinder({-4.3f, 0, -16.0f}, {-4.3f, 3.0f, -16.0f}, 0.05f, 0.05f, 8, kSteel, Material::Metal);
    b.box({-4.38f, 3.0f, -16.08f}, {-4.22f, 3.2f, -15.92f}, {1.0f, 0.16f, 0.03f}, Material::Emissive);
    addTable(b, kTableLo, kTableHi);
    // Stand for the keypad, which the game draws.
    b.cylinder({kKeypad.x, 0, kKeypad.z - 0.05f}, {kKeypad.x, kKeypad.y - 0.03f, kKeypad.z - 0.05f}, 0.035f, 0.030f, 10, kSteel, Material::Metal);
    b.cylinder({kKeypad.x, 0, kKeypad.z - 0.05f}, {kKeypad.x, 0.03f, kKeypad.z - 0.05f}, 0.20f, 0.18f, 16, kSteel, Material::Metal);
    // Status board: the game writes on it.
    b.box({kBoard.x - 0.80f, kBoard.y - 0.42f, kBoard.z - 0.08f}, {kBoard.x + 0.80f, kBoard.y + 0.42f, kBoard.z}, {0.030f, 0.034f, 0.036f}, Material::Plain, 0.4f);
    for (int s = -1; s <= 1; s += 2)
        b.cylinder({kBoard.x + s * 0.6f, 0, kBoard.z - 0.04f}, {kBoard.x + s * 0.6f, kBoard.y - 0.42f, kBoard.z - 0.04f}, 0.03f, 0.03f, 8, kSteel, Material::Metal, false);
    addLadder(b, -9.6f, -31.0f + 6 * kBayWidth, 4 * kStorey + 0.9f);  // up the red building
}

}  // namespace

const CountryHills& countryHills() {
    static const CountryHills hills = [] {
        CountryHills h;
        constexpr int kRings = 18, kSides = 72;
        for (int j = 0; j <= kRings; ++j) {
            const float t = float(j) / kRings;
            const float r = 60.0f + 840.0f * t * t;
            for (int i = 0; i <= kSides; ++i) {
                const float a = 2.0f * kPi * float(i % kSides) / kSides;
                const float ridge = 0.5f + 0.25f * std::sin(a * 3 + 1) + 0.15f * std::sin(a * 7 + 2) + 0.10f * std::sin(a * 17);
                h.points.push_back({std::cos(a) * r, -0.02f + 110.0f * ridge * std::pow(std::max(0.0f, t - 0.45f) / 0.55f, 1.6f), std::sin(a) * r});
            }
        }
        for (uint32_t j = 0; j < kRings; ++j)
            for (uint32_t i = 0; i < kSides; ++i) {
                const uint32_t a = j * (kSides + 1) + i, d = a + kSides + 1;
                h.triangles.insert(h.triangles.end(), {a, a + 1, d + 1, a, d + 1, d});
            }
        return h;
    }();
    return hills;
}

Vec3 sunDirection() { return normalize(Vec3{0.52f, 0.60f, 0.42f}); }

Surface surfaceAt(Vec3 p) {
    if (std::fabs(p.x) > 95.0f || std::fabs(p.z) > 75.0f)  // out of town: the loop road, or open country
        return std::fabs(fromLoop(p.x, p.z)) < kLoopHalf || (std::fabs(p.x) < 4.5f && p.z > 0 && p.z < kLoopSouth) ? Surface::Asphalt : Surface::Grass;
    if (p.y > 0.08f) return Surface::Concrete;  // pavements, roofs, barriers
    const bool mainRoad = std::fabs(p.x) < 4.5f && std::fabs(p.z) < 70.0f;
    const bool crossRoad = p.z > -46.0f && p.z < -36.0f && std::fabs(p.x) < 90.0f;
    return mainRoad || crossRoad ? Surface::Asphalt : Surface::Grass;
}

SceneMesh buildRavenCityBlock(bool bakeLight) {
    Builder b;
    b.mesh.vertices.reserve(90000);
    b.mesh.indices.reserve(420000);
    addGround(b);

    Random rng{2026};
    const Color walls[] = {{0.32f, 0.27f, 0.21f}, {0.23f, 0.235f, 0.24f}, {0.27f, 0.105f, 0.07f},
                           {0.36f, 0.34f, 0.30f}, {0.19f, 0.085f, 0.06f}, {0.155f, 0.17f, 0.19f}};
    struct Plot { float z0; int baysDeep, baysWide, storeys, wall; };
    const Plot left[] = {{34, 6, 6, 4, 0}, {13, 7, 5, 3, 2}, {-9, 7, 5, 6, 1}, {-31, 6, 5, 4, 4}, {-66, 6, 6, 8, 5}};
    const Plot right[] = {{31, 7, 5, 3, 4}, {7, 7, 6, 5, 3}, {-33, 7, 5, 7, 0}, {-67, 6, 6, 5, 2}};
    const auto plotSize = [](const Plot& p) {
        return Vec3{p.baysWide * kBayWidth, p.storeys * kStorey, p.baysDeep * kBayWidth};
    };
    for (const Plot& p : left)
        addBuilding(b, {-8.0f - p.baysWide * kBayWidth, 0, p.z0}, plotSize(p), walls[p.wall], rng);
    for (const Plot& p : right)
        addBuilding(b, {8.0f, 0, p.z0}, plotSize(p), walls[p.wall], rng);

    // Skyline behind the block: cheap boxes that fade into the haze.
    for (int i = 0; i < 46; ++i) {
        const float x = rng.range(-190, 190), z = rng.range(-330, -105);
        const float w = kBayWidth * std::floor(rng.range(5, 10)), d = kBayWidth * std::floor(rng.range(5, 10));
        const float h = kStorey * std::floor(rng.range(4, 26));
        b.box({x, 0, z}, {x + w, h, z + d}, walls[i % 6], Material::Facade, {0.1f, 0.1f, 0.1f},
              Material::Concrete, 50.0f, false);
    }
    // Trees along the loop road, well clear of it.
    for (int i = 0; i < 22; ++i) {
        const float side = i & 1 ? 1.0f : -1.0f;
        const float x = i < 14 ? side * rng.range(139, 158) : rng.range(-110, 110), z = i < 14 ? -20.0f + 10.0f * float(i) : rng.range(139, 155);
        addTree(b, x, z, rng.range(7, 11), 300u + uint32_t(i));
    }

    for (float z = 24; z > -70; z -= 18) {
        if (z < -34 && z > -48) continue;
        addStreetLamp(b, -5.1f, z);
        addStreetLamp(b, 5.1f, z - 9);
    }
    // The gap between buildings on the right is a small park.
    uint32_t seed = 11;
    const float trees[][3] = {{11.5f, -2.5f, 7.5f}, {17.0f, -6.5f, 9.0f}, {12.5f, -9.5f, 6.5f}, {20.5f, 1.0f, 8.0f},
                              {-10.5f, -11.5f, 6.0f}, {-26.0f, -12.0f, 9.0f}, {27.0f, -11.0f, 9.5f},
                              {7.2f, 2.5f, 5.5f}, {-7.2f, -33.0f, 5.5f}, {24.0f, -4.0f, 10.0f}};
    for (const auto& t : trees) {
        addTree(b, t[0], t[1], t[2], seed++);
        b.mesh.trees.push_back({t[0], t[2] * 0.7f, t[1]});
    }

    addCheckpoint(b);
    if (bakeLight) b.bakeLight();
    return std::move(b.mesh);
}

}  // namespace vern
