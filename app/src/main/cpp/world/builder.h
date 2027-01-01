// Tools for building the map out of boxes, cylinders and flat pieces, and for
// baking light into it. Used only while the map is being made.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "scene.h"

namespace vern {

inline constexpr float kPi = 3.14159265f;

struct Color {
    float r, g, b;  // linear
};

// ---------------------------------------------------------------- utilities

inline uint32_t hash(uint32_t x) {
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

inline uint8_t toUnorm(float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }
inline int8_t toSnorm(float v) { return int8_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f)); }

inline Vec3 lowest(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 highest(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

// Simple shapes that stand in for the real geometry when baking shadows.
struct Occluder {
    Vec3 lo, hi;     // bounding box
    bool sphere;     // if true: an ellipsoid filling the box
};

class Builder {
public:
    SceneMesh mesh;
    std::vector<Occluder> occluders;
    std::vector<Vec3> lamps;  // ceiling lights, baked into the rooms they are in

    // Everything added from now on is drawn always, only when its part of the
    // map is near, or only when it is far (a cheaper stand-in for the near one).
    Detail detail = Detail::Always;
    // A building must switch between its near and far versions as one piece, so
    // all of it belongs to the map square its anchor is in.
    bool anchored = false;
    Vec3 anchor;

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
        tags.push_back({detail, int16_t(anchored ? squareOf(anchor) : -1)});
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
        if (occlude) occluder(lo, hi, false);
        if (solid) this->solid(lo, hi);
    }

    void box(Vec3 lo, Vec3 hi, Color c, Material m, float cell = 1.5f, bool occlude = true, bool solid = true) { box(lo, hi, c, m, c, m, cell, occlude, solid); }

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
            solid(lowest(a, b) - in, highest(a, b) + in);
            occluder(lowest(a, b) - in, highest(a, b) + in, false);
        } else {
            occluder(lowest(a, b) - pad * 0.7f, highest(a, b) + pad * 0.7f, true);
        }
    }

    // Lumpy ball of leaves.
    void leafBall(Vec3 centre, Vec3 radius, Color c, uint32_t seed) {
        const int kRings = detail == Detail::Far ? 4 : 9, kSides = detail == Detail::Far ? 6 : 12;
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
        occluder(centre - radius * 0.92f, centre + radius * 0.92f, true);
    }

    void solid(Vec3 lo, Vec3 hi) { if (detail != Detail::Far) mesh.solids.push_back({lo, hi, false}); }
    void occluder(Vec3 lo, Vec3 hi, bool sphere) { if (detail != Detail::Far) occluders.push_back({lo, hi, sphere}); }

    // Bakes soft sun shadows and ambient occlusion into the vertices once, at
    // start-up. At run time the lighting then costs almost nothing.
    void bakeLight();
    // Sorts the triangles into map squares, so the renderer can skip what is out of sight.
    void makeChunks();

private:
    static constexpr float kSquare = 48.0f;
    static constexpr int kAcross = 48;
    static int squareOf(Vec3 p) {
        const auto cell = [](float v) { return std::clamp(int(std::floor(v / kSquare)) + kAcross / 2, 0, kAcross - 1); };
        return cell(p.z) * kAcross + cell(p.x);
    }
    struct Tag { Detail detail; int16_t square; };
    std::vector<Tag> tags;  // one per triangle
};


// Shared colours and sizes.
inline constexpr float kStorey = 3.2f;
inline constexpr Color kAsphalt{0.055f, 0.057f, 0.060f};
inline constexpr Color kPavement{0.30f, 0.29f, 0.27f};
inline constexpr Color kPaint{0.62f, 0.60f, 0.55f};
inline constexpr Color kSteel{0.16f, 0.17f, 0.18f};
inline constexpr Color kGrass{0.075f, 0.095f, 0.035f};

// While it exists, everything built belongs together (see Builder::anchor).
class Anchor {
public:
    Anchor(Builder& b, Vec3 at) : b_(b), had_(b.anchored), was_(b.anchor) { b.anchored = true; b.anchor = at; }
    ~Anchor() { b_.anchored = had_; b_.anchor = was_; b_.detail = Detail::Always; }

private:
    Builder& b_;
    bool had_;
    Vec3 was_;
};

}  // namespace vern
