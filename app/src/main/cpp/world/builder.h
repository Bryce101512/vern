// Tools for building the map out of boxes, cylinders and flat pieces, and for
// baking light into it. Used only while the map is being made.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "../render/skins.h"
#include "scene.h"

namespace vern {

inline constexpr float kPi = 3.14159265f;

struct Color {
    float r, g, b;  // linear
};

// What something is covered with: a photographed skin and how it is tinted (0.5 = as photographed).
struct Stuff {
    Skin skin = Skin::Plaster;
    Color tint{0.5f, 0.5f, 0.5f};
    Material material = Material::Plain;
    uint8_t windows = 0;  // for Material::Facade: see Windows in buildings.h
};
constexpr Stuff stuff(Skin skin, float bright = 1, Color hue = {1, 1, 1}, Material m = Material::Plain) {
    return {skin, {hue.r * bright * 0.5f, hue.g * bright * 0.5f, hue.b * bright * 0.5f}, m};
}
// The same picture, brought to an average colour.
constexpr Stuff toned(Skin skin, Color average, Material m = Material::Plain) {
    const float* mean = kSkinMean[int(skin)];
    return {skin, {average.r / mean[0] * 0.5f, average.g / mean[1] * 0.5f, average.b / mean[2] * 0.5f}, m};
}
constexpr Stuff painted(Color c) { return toned(Skin::PaintedMetal, c); }
constexpr Stuff glowing(Color c, Material m = Material::Glow) { return {Skin::Plaster, c, m}; }
constexpr Stuff shade(Stuff s, float k) { return {s.skin, {s.tint.r * k, s.tint.g * k, s.tint.b * k}, s.material}; }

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
    int pick(int count) { return std::min(int(next() * float(count)), count - 1); }
};

inline uint8_t toUnorm(float v) { return uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }
inline int8_t toSnorm(float v) { return int8_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f)); }

inline Vec3 lowest(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 highest(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

// The way a skin's picture runs across a surface: level, and up the slope. Mirrored in shaders/world.vert.
inline Vec3 acrossOf(Vec3 n) { return std::fabs(n.y) > 0.99f ? Vec3{1, 0, 0} : normalize(Vec3{n.z, 0, -n.x}); }

// Simple shapes that stand in for the real geometry when baking light.
struct Occluder {
    Vec3 lo, hi;     // bounding box
    bool sphere;     // if true: an ellipsoid filling the box
};

class Builder {
public:
    SceneMesh mesh;
    std::vector<Occluder> occluders;
    std::vector<Vec3> lamps;  // ceiling lights, baked into the rooms they are in
    std::vector<Vec3> streetLamps;  // baked for the night only

    // Everything added from now on is drawn at these distances only.
    Detail detail = Detail::Always;
    // A building must switch between its near and far versions as one piece, so
    // all of it belongs to the map square its anchor is in.
    bool anchored = false;
    Vec3 anchor;
    // Where pictures start, so that bricks and window bays begin at a building's corner.
    Vec3 origin;

    // A place on a skin, in repeats, before it is wrapped.
    struct Place { float u, v; };
    Place placeOf(Vec3 p, Vec3 n, Skin s) const {
        const Vec3 a = acrossOf(n), d = p - origin;
        const float k = 1.0f / kSkinSize[int(s)];
        return {dot(d, a) * k, dot(d, cross(n, a)) * k};
    }
    uint32_t vertex(Vec3 p, Vec3 n, const Stuff& s, Place at) {
        Vertex v{};
        v.position[0] = p.x; v.position[1] = p.y; v.position[2] = p.z;
        v.normal[0] = toSnorm(n.x); v.normal[1] = toSnorm(n.y); v.normal[2] = toSnorm(n.z);
        v.color[0] = toUnorm(s.tint.r); v.color[1] = toUnorm(s.tint.g); v.color[2] = toUnorm(s.tint.b);
        v.surface[0] = uint8_t(s.skin); v.surface[1] = 255; v.surface[2] = uint8_t(s.material);
        v.place[0] = int16_t(std::lround(std::clamp(at.u, -31.9f, 31.9f) * 1024.0f));
        v.place[1] = int16_t(std::lround(std::clamp(at.v, -31.9f, 31.9f) * 1024.0f));
        mesh.vertices.push_back(v);
        return uint32_t(mesh.vertices.size() - 1);
    }

    void triangle(uint32_t a, uint32_t b, uint32_t c) {
        mesh.indices.insert(mesh.indices.end(), {a, b, c});
        tags.push_back({detail, int16_t(anchored ? squareOf(anchor) : -1)});
    }

    // Four corners going round, each with its own normal, with one piece of picture across them.
    void patch(const Vec3 (&p)[4], const Vec3 (&n)[4], const Stuff& s) {
        const Vec3 flat = normalize(cross(p[1] - p[0], p[3] - p[0]));
        const Place base = placeOf(p[0], flat, s.skin);
        uint32_t i[4];
        for (int k = 0; k < 4; ++k) {
            const Place at = placeOf(p[k], flat, s.skin);
            i[k] = vertex(p[k], n[k], s, {at.u - std::floor(base.u), at.v - std::floor(base.v)});
        }
        triangle(i[0], i[1], i[2]);
        triangle(i[0], i[2], i[3]);
    }

    // Flat rectangle: corner + two edges. The front face is cross(edgeU, edgeV).
    // It is split into cells no larger than `cell` so baked light has detail.
    void quad(Vec3 corner, Vec3 edgeU, Vec3 edgeV, const Stuff& s, float cell) {
        const float size = kSkinSize[int(s.skin)], lu = length(edgeU), lv = length(edgeV);
        // A vertex can only count so many repeats.
        if (lu > size * 30) { quad(corner, edgeU * 0.5f, edgeV, s, cell); quad(corner + edgeU * 0.5f, edgeU * 0.5f, edgeV, s, cell); return; }
        if (lv > size * 30) { quad(corner, edgeU, edgeV * 0.5f, s, cell); quad(corner + edgeV * 0.5f, edgeU, edgeV * 0.5f, s, cell); return; }
        const Vec3 n = normalize(cross(edgeU, edgeV));
        const int nu = std::max(1, int(std::ceil(lu / cell)));
        const int nv = std::max(1, int(std::ceil(lv / cell)));
        const uint32_t base = uint32_t(mesh.vertices.size());
        const Place first = placeOf(corner, n, s.skin);
        // Line the window grid up with the building's corner.
        const float bays = dot(s.material == Material::Facade ? origin : Vec3{}, acrossOf(n)) / kBayWidth;
        const uint8_t gridStart = s.material == Material::Facade ? uint8_t((int((bays - std::floor(bays)) * 64.0f + 0.5f) & 63) | s.windows << 6) : uint8_t(0);
        for (int j = 0; j <= nv; ++j)
            for (int i = 0; i <= nu; ++i) {
                const Vec3 p = corner + edgeU * (float(i) / nu) + edgeV * (float(j) / nv);
                const Place at = placeOf(p, n, s.skin);
                const uint32_t v = vertex(p, n, s, {at.u - std::floor(first.u), at.v - std::floor(first.v)});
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
    // Flat rectangle facing `n`, whichever way round its edges are given.
    void face(Vec3 corner, Vec3 u, Vec3 v, Vec3 n, const Stuff& s, float cell) {
        if (dot(cross(u, v), n) < 0) quad(corner, v, u, s, cell);
        else quad(corner, u, v, s, cell);
    }

    // Axis-aligned box without its (never visible) bottom face.
    void box(Vec3 lo, Vec3 hi, const Stuff& side, const Stuff& top, float cell = 1.5f, bool occlude = true, bool solid = true) {
        const Vec3 d = hi - lo;
        quad({lo.x, lo.y, hi.z}, {d.x, 0, 0}, {0, d.y, 0}, side, cell);   // +Z
        quad({hi.x, lo.y, lo.z}, {-d.x, 0, 0}, {0, d.y, 0}, side, cell);  // -Z
        quad({hi.x, lo.y, hi.z}, {0, 0, -d.z}, {0, d.y, 0}, side, cell);  // +X
        quad({lo.x, lo.y, lo.z}, {0, 0, d.z}, {0, d.y, 0}, side, cell);   // -X
        quad({lo.x, hi.y, hi.z}, {d.x, 0, 0}, {0, 0, -d.z}, top, cell);   // +Y
        if (lo.y > 0.05f)  // raised boxes are visible from below
            quad({lo.x, lo.y, lo.z}, {d.x, 0, 0}, {0, 0, d.z}, side, cell);
        if (occlude) occluder(lo, hi, false);
        if (solid) this->solid(lo, hi);
    }
    void box(Vec3 lo, Vec3 hi, const Stuff& s, float cell = 1.5f, bool occlude = true, bool solid = true) { box(lo, hi, s, s, cell, occlude, solid); }

    // Cylinder (or cone section) from `a` to `b`.
    void cylinder(Vec3 a, Vec3 b, float ra, float rb, int sides, const Stuff& s, bool caps = true) {
        const Vec3 axis = normalize(b - a);
        const Vec3 ref = std::fabs(axis.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        const Vec3 u = normalize(cross(ref, axis));
        const Vec3 v = cross(axis, u);
        const float size = kSkinSize[int(s.skin)], round = std::max(1.0f, std::round(2 * kPi * std::max(ra, rb) / size)), along = length(b - a) / size;
        const uint32_t base = uint32_t(mesh.vertices.size());
        for (int i = 0; i <= sides; ++i) {
            const float t = 2.0f * kPi * float(i) / float(sides), at = round * float(i) / float(sides);
            const Vec3 n = u * std::cos(t) + v * std::sin(t);
            vertex(a + n * ra, n, s, {at, 0});
            vertex(b + n * rb, n, s, {at, along});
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
                const uint32_t mid = vertex(centre, n, s, {0, 0});
                for (int i = 0; i <= sides; ++i) {
                    const float t = 2.0f * kPi * float(i) / float(sides);
                    vertex(centre + (u * std::cos(t) + v * std::sin(t)) * r, n, s, {std::cos(t) * r / size, std::sin(t) * r / size});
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

    bool first() const { return detail != Detail::Far && detail != Detail::Beyond; }
    void solid(Vec3 lo, Vec3 hi) { if (first()) mesh.solids.push_back({lo, hi, false}); }
    void occluder(Vec3 lo, Vec3 hi, bool sphere) { if (first()) occluders.push_back({lo, hi, sphere}); }

    // Bakes into the vertices how much sky they see and what lamps add, once, at
    // start-up. The sun's own shadows are drawn while the game runs.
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


// Shared surfaces and sizes.
inline constexpr float kStorey = 3.2f;
inline constexpr Stuff kAsphalt = stuff(Skin::Asphalt, 1, {1, 1, 1}, Material::Road);
inline constexpr Stuff kPavement = stuff(Skin::Pavement);
inline constexpr Stuff kKerb = stuff(Skin::Concrete, 0.85f);
inline constexpr Stuff kLine{Skin::Asphalt, {0.56f, 0.55f, 0.51f}, Material::Paint};
inline constexpr Stuff kSteel = toned(Skin::PaintedMetal, {0.14f, 0.145f, 0.15f}, Material::Metal);
inline constexpr Stuff kGrass = stuff(Skin::Grass, 1, {1, 1, 1}, Material::Ground);

// While it exists, everything built belongs together (see Builder::anchor), and pictures start at `corner`.
class Anchor {
public:
    Anchor(Builder& b, Vec3 at, Vec3 corner) : b_(b), had_(b.anchored), was_(b.anchor), from_(b.origin) { b.anchored = true; b.anchor = at; b.origin = corner; }
    Anchor(Builder& b, Vec3 at) : Anchor(b, at, b.origin) {}
    ~Anchor() { b_.anchored = had_; b_.anchor = was_; b_.origin = from_; b_.detail = Detail::Always; }

private:
    Builder& b_;
    bool had_;
    Vec3 was_, from_;
};

}  // namespace vern
