#include "car_model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

#include "heli_spec.h"
#include "jeep_spec.h"
#include "tank_spec.h"

namespace vern {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kYield = 16000.0f, kStiffer = 2.0f, kNodeMass = 2.0f;

// -------------------------------------------------------------------- cage

// Builds nodes on a grid wherever `kind` says there is metal, and joins neighbours.
enum class Spot { Empty, Soft, Bolted };
struct Grid {
    float yield = kYield;                            // newtons before a beam gives way
    std::vector<float> xs, ys, zs;
    std::function<Spot(float, float, float)> kind;
    std::function<Vec3(Vec3)> shape;                 // from grid to where the metal really is
    std::function<float(Vec3)> strength;             // 0 at the ends of the car, more next to the cabin
};

Cage buildCage(const Grid& g) {
    Cage c;
    const int nx = int(g.xs.size()), ny = int(g.ys.size()), nz = int(g.zs.size());
    std::vector<int> id(size_t(nx * ny * nz), -1);
    const auto at = [&](int x, int y, int z) -> int& { return id[size_t((z * ny + y) * nx + x)]; };
    const auto spot = [&](int x, int y, int z) {
        if (x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz) return Spot::Empty;
        return g.kind(g.xs[size_t(x)], g.ys[size_t(y)], g.zs[size_t(z)]);
    };
    for (int z = 0; z < nz; ++z) for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) {
        const Spot s = spot(x, y, z);
        if (s == Spot::Empty) continue;
        SoftNode n;
        n.rest = g.shape({g.xs[size_t(x)], g.ys[size_t(y)], g.zs[size_t(z)]});
        n.inverseMass = s == Spot::Bolted ? 0 : 1 / kNodeMass;
        n.outside = spot(x - 1, y, z) == Spot::Empty || spot(x + 1, y, z) == Spot::Empty || spot(x, y + 1, z) == Spot::Empty ||
                    spot(x, y - 1, z) == Spot::Empty || spot(x, y, z - 1) == Spot::Empty || spot(x, y, z + 1) == Spot::Empty;
        at(x, y, z) = int(c.nodes.size());
        c.nodes.push_back(n);
    }
    constexpr int kTo[9][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0}, {1, -1, 0}, {1, 0, 1}, {1, 0, -1}, {0, 1, 1}, {0, 1, -1}};
    for (int z = 0; z < nz; ++z) for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) {
        const int a = at(x, y, z);
        if (a < 0) continue;
        for (const auto& d : kTo) {
            const int X = x + d[0], Y = y + d[1], Z = z + d[2];
            if (X < 0 || Y < 0 || Z < 0 || X >= nx || Y >= ny || Z >= nz) continue;
            const int b = at(X, Y, Z);
            if (b < 0) continue;
            const SoftNode &p = c.nodes[size_t(a)], &q = c.nodes[size_t(b)];
            if (p.inverseMass + q.inverseMass == 0) continue;
            c.beams.push_back({uint16_t(a), uint16_t(b), length(q.rest - p.rest), g.yield * (1 + kStiffer * std::clamp(g.strength((p.rest + q.rest) * 0.5f), -0.35f, 3.0f))});
        }
    }
    return c;
}

// -------------------------------------------------------------- sheet metal

class Press {  // makes panels
public:
    explicit Press(CarModel& m, float detail) : m_(m), detail_(detail) {}

    // A panel from a function of u and v, both 0 to 1.
    template <class F>
    void sheet(CarPart part, int nu, int nv, F f) {
        nu = std::max(1, int(float(nu) * detail_ + 0.5f));
        nv = std::max(1, int(float(nv) * detail_ + 0.5f));
        const uint16_t base = uint16_t(m_.skin.size());
        for (int j = 0; j <= nv; ++j)
            for (int i = 0; i <= nu; ++i) m_.skin.push_back(f(float(i) / float(nu), float(j) / float(nv)));
        auto& list = lists_[size_t(part)];
        for (int j = 0; j < nv; ++j)
            for (int i = 0; i < nu; ++i) {
                const uint16_t a = uint16_t(base + j * (nu + 1) + i), d = uint16_t(a + nu + 1);
                for (uint16_t k : {a, uint16_t(a + 1), uint16_t(d + 1), a, uint16_t(d + 1), d}) list.push_back(k);
            }
    }
    void flat(CarPart part, Vec3 corner, Vec3 u, Vec3 v, int nu, int nv) {
        sheet(part, nu, nv, [&](float s, float t) { return corner + u * s + v * t; });
    }
    void box(CarPart part, Vec3 lo, Vec3 hi, int nx, int ny, int nz) {
        const Vec3 d = hi - lo, x{d.x, 0, 0}, y{0, d.y, 0}, z{0, 0, d.z};
        flat(part, lo + z, x, y, nx, ny);
        flat(part, lo + x, x * -1.0f, y, nx, ny);
        flat(part, hi - y, z * -1.0f, y, nz, ny);
        flat(part, lo, z, y, nz, ny);
        flat(part, lo + y + z, x, z * -1.0f, nx, nz);
        flat(part, lo, x, z, nx, nz);
    }
    void disc(CarPart part, Vec3 c, float r, float z) {  // facing along z
        const int keep = std::max(8, int(14 * detail_));
        const float was = detail_;
        detail_ = 1;
        sheet(part, keep, 1, [&](float u, float v) { return c + Vec3{std::cos(u * 2 * kPi * (z < 0 ? -1.0f : 1.0f)) * r * v, std::sin(u * 2 * kPi * (z < 0 ? -1.0f : 1.0f)) * r * v, 0.018f * z * (1 - v * v)}; });
        detail_ = was;
    }
    void finish() {
        for (size_t p = 0; p < kCarParts; ++p) {
            m_.parts[p] = {uint32_t(m_.triangles.size()), uint32_t(lists_[p].size())};
            m_.triangles.insert(m_.triangles.end(), lists_[p].begin(), lists_[p].end());
        }
        for (Vec3 v : m_.skin) m_.bindings.push_back(m_.bind(v));
        for (CarModel::HullBox& h : m_.hull) {
            if (h.face < 0) continue;
            if (h.face == 6) {
                for (size_t i = 0; i < m_.cage.nodes.size(); ++i) {
                    const Vec3 p = m_.cage.nodes[i].rest;
                    if (p.x > h.lo.x - 0.15f && p.x < h.hi.x + 0.15f && p.y > h.lo.y - 0.15f && p.y < h.hi.y + 0.15f && p.z > h.lo.z - 0.25f && p.z < h.hi.z + 0.25f)
                        h.nodes.push_back(uint16_t(i));
                }
                continue;
            }
            const int axis = h.face / 2;
            const float sign = h.face & 1 ? -1.0f : 1.0f;
            const auto get = [&](Vec3 v) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; };
            const float outer = sign > 0 ? get(h.hi) : get(h.lo);
            for (size_t i = 0; i < m_.cage.nodes.size(); ++i) {
                const SoftNode& n = m_.cage.nodes[i];
                const Vec3 p = n.rest;
                if (n.inverseMass == 0 || std::fabs(get(p) - outer) > 0.16f) continue;
                if (p.x > h.lo.x - 0.06f && p.x < h.hi.x + 0.06f && p.y > h.lo.y - 0.12f && p.y < h.hi.y + 0.12f && p.z > h.lo.z - 0.16f && p.z < h.hi.z + 0.16f)
                    h.nodes.push_back(uint16_t(i));
            }
        }
    }

private:
    CarModel& m_;
    float detail_;
    std::vector<uint16_t> lists_[kCarParts];
};

std::vector<float> steps(float from, float to, int count) {
    std::vector<float> v;
    for (int i = 0; i <= count; ++i) v.push_back(mixf(from, to, float(i) / float(count)));
    return v;
}

// Height of the opening above a wheel, or `low` away from it.
float archAbove(float z, float wheelZ, float wheelY, float radius, float low) {
    const float d = std::fabs(z - wheelZ);
    return d < radius ? std::max(low, wheelY + std::sqrt(radius * radius - d * d)) : low;
}

// -------------------------------------------------------------------- jeep

CarModel makeJeep() {
    CarModel m;
    m.mass = jeep::kMass;
    m.centre = {0, 0.60f, -0.08f};
    m.coreLo = {-0.45f, 0.58f, -0.62f};
    m.coreHi = {0.45f, 0.85f, 1.30f};
    m.length = 3.9f;
    for (int i = 0; i < 4; ++i) m.wheels[i] = jeep::wheelTop(i) - Vec3{0, 0.31f, 0};

    constexpr float kWallZ = -0.72f;
    Grid g;
    g.xs = {-0.76f, -0.52f, -0.26f, 0, 0.26f, 0.52f, 0.76f};
    g.ys = {0.52f, 0.75f, 0.98f};
    g.zs = steps(-1.92f, 1.88f, 19);
    g.kind = [](float x, float y, float z) {
        const bool edge = std::fabs(x) > 0.7f, floor = y < 0.6f;
        if (z < kWallZ - 0.05f) return Spot::Soft;                         // engine bay
        if (z < kWallZ + 0.05f) return edge ? Spot::Soft : Spot::Bolted;   // bulkhead
        if (z > 1.8f) return Spot::Soft;                                   // tailgate
        if (floor) return !edge && z < 1.35f ? Spot::Bolted : Spot::Soft;
        return edge ? Spot::Soft : Spot::Empty;                            // sides of the tub
    };
    g.shape = [](Vec3 p) { return p; };
    g.strength = [](Vec3 p) { return p.z < kWallZ ? -0.30f + 1.3f * (p.z + 1.92f) / 1.2f : p.z > 1.3f ? -0.30f + 1.3f * (1.9f - p.z) / 0.6f : 0.3f; };
    m.cage = buildCage(g);

    const auto hull = [&](Vec3 lo, Vec3 hi, int face) { m.hull.push_back({lo, hi, face, {}}); };
    hull({-0.72f, 0.50f, -0.70f}, {0.72f, 0.56f, 1.35f}, -1);                                 // floor
    hull({-0.70f, 0.56f, -0.74f}, {0.70f, 0.98f, -0.68f}, -1);                                // bulkhead
    for (float s : {-1.0f, 1.0f}) {
        hull({s * 0.38f - 0.21f, 0.56f, 0.04f}, {s * 0.38f + 0.21f, 0.84f, 0.48f}, -1);       // front seats
        hull({s * 0.38f - 0.20f, 0.75f, 0.43f}, {s * 0.38f + 0.20f, 1.29f, 0.52f}, -1);
    }
    hull({-0.70f, 1.00f, -0.78f}, {0.70f, 1.58f, -0.66f}, -1);                                // windscreen
    hull({-0.68f, 0.98f, 0.58f}, {0.68f, 1.76f, 0.66f}, -1);                                  // roll bar
    for (int lane = 0; lane < 3; ++lane) {
        const float x0 = -0.76f + 0.507f * float(lane), x1 = x0 + 0.507f;
        hull({x0, 0.53f, -1.94f}, {x1, 0.98f, -0.76f}, 5);
        hull({x0, 0.52f, 1.35f}, {x1, 0.56f, 1.92f}, 4);
        hull({x0, 0.56f, 1.86f}, {x1, 1.00f, 1.92f}, 4);
    }
    for (float s : {-1.0f, 1.0f})
        for (int k = 0; k < 3; ++k) {
            const float z0 = -0.68f + 0.85f * float(k), a = s * 0.72f, b = s * 0.785f;
            hull({std::min(a, b), 0.52f, z0}, {std::max(a, b), k == 0 ? 0.76f : 0.98f, z0 + 0.85f}, s > 0 ? 0 : 1);
        }

    Press press(m, 1);
    // Bonnet: a gentle arch that drops toward the nose.
    const auto top = [](float x, float z) { return 0.985f + 0.030f * (1 - x * x / 0.30f) - 0.045f * smooth01((-1.45f - z) / 0.45f); };
    press.sheet(CarPart::Body, 18, 22, [&](float u, float v) { const float x = mixf(-0.55f, 0.55f, u), z = mixf(kWallZ, -1.89f, v); return Vec3{x, top(x, z), z}; });
    for (float s : {-1.0f, 1.0f}) {
        press.sheet(CarPart::Body, 22, 6, [&](float u, float v) { const float z = mixf(kWallZ, -1.89f, s > 0 ? u : 1 - u); return Vec3{s * 0.55f, mixf(0.55f, top(0.55f, z), v), z}; });
        // Guards over the front wheels.
        const auto guard = [&](float u, float v, float lower) {
            const float z = mixf(-0.72f, -1.80f, v), x = mixf(0.54f, 0.88f, s > 0 ? u : 1 - u);
            const float y = 0.885f - 0.16f * smooth01((-1.50f - z) / 0.30f) - 0.13f * smooth01((z + 0.95f) / 0.23f) - lower;
            return Vec3{s * x, y, z};
        };
        press.sheet(CarPart::Dark, 6, 20, [&](float u, float v) { return guard(u, v, 0); });
        press.sheet(CarPart::Dark, 1, 20, [&](float u, float v) { const Vec3 p = guard(s > 0 ? 1 : 0, v, 0); return p - Vec3{0, 0.055f * u, 0}; });
        // Sides of the tub, low at the door and cut out around the back wheel.
        const auto edge = [](float z) { return 0.985f - 0.25f * smooth01((z + 0.70f) / 0.07f) * smooth01((-0.18f - z) / 0.10f); };
        for (float x : {0.785f, 0.752f})
            press.sheet(CarPart::Body, 44, 6, [&](float u, float v) {
                const float z = mixf(kWallZ, 1.90f, (s > 0) == (x > 0.77f) ? 1 - u : u);
                return Vec3{s * x, mixf(archAbove(z, jeep::kRearAxle, 0.37f, 0.47f, 0.50f), edge(z), v), z};
            });
        press.sheet(CarPart::Body, 44, 1, [&](float u, float v) { const float z = mixf(kWallZ, 1.90f, u); return Vec3{s * mixf(0.752f, 0.785f, v), edge(z), z}; });
        // Boxes over the back wheels.
        press.flat(CarPart::Dark, {s * 0.60f, 0.90f, 0.64f}, {s * 0.16f, 0, 0}, {0, 0, 1.02f}, 2, 8);
        press.flat(CarPart::Dark, {s * 0.60f, 0.52f, 0.64f}, {0, 0.38f, 0}, {0, 0, 1.02f}, 3, 8);
        press.flat(CarPart::Dark, {s * 0.60f, 0.52f, 0.64f}, {s * 0.16f, 0, 0}, {0, 0.38f, 0}, 2, 3);
    }
    // Nose, grille, bulkhead, floor and tailgate.
    press.sheet(CarPart::Dark, 16, 6, [&](float u, float v) { const float x = mixf(0.55f, -0.55f, u); return Vec3{x, mixf(0.55f, top(x, -1.89f), v), -1.895f}; });
    for (int i = -3; i <= 3; ++i) press.flat(CarPart::Black, {0.055f * float(i) + 0.013f, 0.67f, -1.905f}, {-0.026f, 0, 0}, {0, 0.22f, 0}, 1, 4);
    press.flat(CarPart::Dark, {-0.76f, 0.50f, kWallZ}, {1.52f, 0, 0}, {0, 0.49f, 0}, 8, 4);
    press.flat(CarPart::Dark, {-0.755f, 0.56f, 1.88f}, {1.51f, 0, 0}, {0, 0, -2.60f}, 8, 18);
    press.flat(CarPart::Black, {-0.755f, 0.50f, kWallZ}, {1.51f, 0, 0}, {0, 0, 2.60f}, 6, 14);
    press.flat(CarPart::Body, {-0.785f, 0.51f, 1.91f}, {1.57f, 0, 0}, {0, 0.48f, 0}, 16, 6);
    press.flat(CarPart::Body, {0.785f, 0.51f, 1.88f}, {-1.57f, 0, 0}, {0, 0.48f, 0}, 16, 6);
    press.flat(CarPart::Body, {-0.785f, 0.99f, 1.91f}, {1.57f, 0, 0}, {0, 0, -0.03f}, 16, 1);
    press.box(CarPart::FrontBumper, {-0.74f, 0.475f, -2.02f}, {0.74f, 0.585f, -1.93f}, 16, 1, 1);
    press.box(CarPart::RearBumper, {-0.74f, 0.48f, 1.93f}, {0.74f, 0.58f, 2.00f}, 16, 1, 1);
    press.disc(CarPart::HeadlightLeft, {-0.40f, 0.78f, -1.91f}, 0.088f, -1);
    press.disc(CarPart::HeadlightRight, {0.40f, 0.78f, -1.91f}, 0.088f, -1);
    for (float s : {-1.0f, 1.0f}) press.disc(CarPart::TailLights, {s * 0.66f, 0.62f, 1.92f}, 0.045f, 1);
    press.finish();
    return m;
}

// ------------------------------------------------------------------- sedan

CarModel makeSedan(float detail) {
    CarModel m;
    m.mass = 1280;
    m.centre = {0, 0.50f, -0.10f};
    m.coreLo = {-0.45f, 0.35f, -0.70f};
    m.coreHi = {0.45f, 0.75f, 0.95f};
    m.length = 4.3f;
    constexpr float kFront = -1.34f, kBack = 1.30f, kHalf = 2.15f;
    for (int i = 0; i < 4; ++i) m.wheels[i] = {i & 1 ? 0.74f : -0.74f, 0.32f, i < 2 ? kFront : kBack};

    // Outline: how wide, and how high the lower body is, along the car.
    const auto wide = [](float z) { const float k = std::fabs(z) / 2.15f; return 0.865f * (1 - 0.16f * k * k * k * k * k * k); };
    const auto deck = [](float z) {
        if (z < -0.95f) return mixf(0.92f, 0.70f, std::pow((-0.95f - z) / 1.20f, 1.8f));
        if (z > 1.30f) return mixf(0.96f, 0.86f, std::pow((z - 1.30f) / 0.85f, 2.0f));
        return mixf(0.92f, 0.96f, (z + 0.95f) / 2.25f);
    };
    const auto low = [](float z) { return 0.22f + 0.06f * smooth01((std::fabs(z) - 1.7f) / 0.45f); };

    Grid g;
    g.yield = 11000;  // thinner than the jeep
    g.xs = {-0.80f, -0.53f, -0.27f, 0, 0.27f, 0.53f, 0.80f};
    g.ys = {0.27f, 0.57f, 0.88f, 1.14f, 1.38f};
    g.zs = steps(-2.10f, 2.10f, 20);
    g.kind = [](float x, float y, float z) {
        const float side = std::fabs(x);
        if (y > 1.0f) {  // pillars and roof
            if (y > 1.3f) return z > -0.45f && z < 0.90f && side < 0.7f ? Spot::Soft : Spot::Empty;
            return z > -0.70f && z < 1.10f && side > 0.5f && side < 0.7f ? Spot::Soft : Spot::Empty;
        }
        if (z < -0.95f || z > 1.15f) return Spot::Soft;
        if (side > 0.7f) return Spot::Soft;                       // doors
        if (y < 0.3f) return Spot::Bolted;                        // floor
        if (y < 0.6f) return side < 0.3f || z < -0.75f || z > 0.95f ? Spot::Bolted : Spot::Empty;  // tunnel and bulkheads
        return z < -0.75f || z > 0.95f || (side > 0.5f) ? Spot::Soft : Spot::Empty;
    };
    g.shape = [=](Vec3 p) {
        if (p.y > 1.3f) return Vec3{p.x * 0.92f, 1.385f, p.z};
        if (p.y > 1.0f) return Vec3{std::copysign(0.655f, p.x), p.y, p.z};
        const float w = wide(p.z) / 0.865f, t = (p.y - 0.27f) / 0.61f;
        return Vec3{p.x * w * (1 + 0.05f * std::sin(t * kPi)), mixf(low(p.z) + 0.04f, deck(p.z) - 0.05f, t), p.z};
    };
    g.strength = [](Vec3 p) {  // soft ends, a cabin that holds
        if (p.y > 1.0f) return 1.3f;
        const float in = p.z < -0.9f ? (p.z + 2.1f) / 1.2f : p.z > 1.1f ? (2.1f - p.z) / 1.0f : 0.3f;
        return std::fabs(p.z + 0.1f) > 0.95f ? -0.33f + 2.9f * std::max(0.0f, in) : 0.3f;
    };
    m.cage = buildCage(g);
    // Struts from the floor hold the roof up until something lands on it.
    for (size_t i = 0; i < m.cage.nodes.size(); ++i) {
        const Vec3 p = m.cage.nodes[i].rest;
        if (p.y < 1.0f) continue;
        for (float x : {-0.27f, 0.27f}) for (float z : {-0.45f, 0.45f}) {
            const Vec3 foot{x, 0.57f, clampf(p.z + z, -0.75f, 0.95f)};
            size_t best = i;
            float near = 1e9f;
            for (size_t k = 0; k < m.cage.nodes.size(); ++k)
                if (m.cage.nodes[k].inverseMass == 0 && length(m.cage.nodes[k].rest - foot) < near) { near = length(m.cage.nodes[k].rest - foot); best = k; }
            if (best != i) m.cage.beams.push_back({uint16_t(i), uint16_t(best), length(m.cage.nodes[best].rest - p), kYield * 0.35f});
        }
    }

    const auto hull = [&](Vec3 lo, Vec3 hi, int face) { m.hull.push_back({lo, hi, face, {}}); };
    hull({-0.60f, 0.22f, -0.90f}, {0.60f, 0.60f, 1.10f}, -1);
    hull({-0.50f, 0.60f, -0.45f}, {0.50f, 1.18f, 0.95f}, -1);
    for (int lane = 0; lane < 3; ++lane) {
        const float x0 = -0.82f + 0.547f * float(lane), x1 = x0 + 0.547f;
        hull({x0, 0.26f, -2.13f}, {x1, 0.80f, -0.92f}, 5);
        hull({x0, 0.26f, 1.12f}, {x1, 0.90f, 2.13f}, 4);
    }
    for (float s : {-1.0f, 1.0f})
        for (int k = 0; k < 2; ++k) {
            const float z0 = -0.90f + 1.0f * float(k), a = s * 0.62f, b = s * 0.85f;
            hull({std::min(a, b), 0.24f, z0}, {std::max(a, b), 0.92f, z0 + 1.0f}, s > 0 ? 0 : 1);
        }
    hull({-0.62f, 1.18f, -0.42f}, {0.62f, 1.40f, 0.88f}, 2);

    Press press(m, detail);
    // Lower body, one half at a time: up the side, over the shoulder, across to the middle.
    for (float s : {-1.0f, 1.0f}) {
        const auto side = [&](float z, float v) {
            const float bottom = std::max(archAbove(z, kFront, 0.32f, 0.385f, low(z)), archAbove(z, kBack, 0.32f, 0.385f, low(z)));
            const float y = mixf(bottom, deck(z) - 0.055f, v);
            const float t = (y - 0.22f) / 0.70f;
            return Vec3{s * wide(z) * (0.955f + 0.05f * std::sin(clampf(t, 0, 1) * kPi)), y, z};
        };
        press.sheet(CarPart::Body, 56, 7, [&](float u, float v) { return side(mixf(-kHalf, kHalf, s > 0 ? 1 - u : u), v); });
        press.sheet(CarPart::Body, 56, 8, [&](float u, float v) {
            const float z = mixf(-kHalf, kHalf, s > 0 ? 1 - u : u), a = v * kPi * 0.5f, w = wide(z) * 0.955f;
            const float in = v < 0.35f ? std::sin(v / 0.35f * kPi * 0.5f) * 0.10f : mixf(0.10f, 1.0f, (v - 0.35f) / 0.65f);
            (void)a;
            return Vec3{s * w * (1 - in), deck(z) - 0.055f * (1 - smooth01(v / 0.35f)) + 0.018f * smooth01((v - 0.3f) / 0.7f), z};
        });
        // Door gaps and handles, a strip along the sill.
        for (float z : {-0.86f, 0.18f, 1.02f})
            press.sheet(CarPart::Black, 1, 8, [&](float u, float v) { const Vec3 p = side(z + (u - 0.5f) * 0.014f, 0.06f + 0.92f * v); return p + Vec3{s * 0.004f, 0, 0}; });
        for (float z : {0.00f, 0.84f})
            press.sheet(CarPart::Black, 2, 1, [&](float u, float v) { const Vec3 p = side(z + u * 0.16f, 0.80f + 0.05f * v); return p + Vec3{s * 0.012f, 0, 0}; });
        press.sheet(CarPart::Black, 30, 1, [&](float u, float v) { const Vec3 p = side(mixf(-0.92f, 0.90f, u), 0.10f * v); return p + Vec3{s * 0.005f, 0, 0}; });
        // Side windows, and the pillars between them.
        const auto window = [&](float z, float v) { return Vec3{s * mixf(0.795f, 0.600f, v), mixf(deck(z) - 0.03f, 1.355f, v), z}; };
        const auto slant = [](float u, float v) { return mixf(mixf(-0.86f, 1.28f, u), mixf(-0.28f, 0.72f, u), v); };
        press.sheet(s < 0 ? CarPart::GlassLeft : CarPart::GlassRight, 20, 5, [&](float u, float v) { return window(slant(s > 0 ? 1 - u : u, v), v); });
        for (const auto& [u0, u1] : {std::pair{-0.02f, 0.045f}, std::pair{0.47f, 0.51f}, std::pair{0.90f, 1.02f}})
            press.sheet(CarPart::Body, 1, 6, [&](float u, float v) { const Vec3 p = window(slant(mixf(u0, u1, s > 0 ? 1 - u : u), v), v); return p + Vec3{s * 0.008f, 0.004f, 0}; });
        press.disc(s < 0 ? CarPart::HeadlightLeft : CarPart::HeadlightRight, {s * 0.55f, 0.585f, -2.165f}, 0.085f, -1);
        press.flat(CarPart::TailLights, {s * 0.60f - 0.11f, 0.66f, 2.165f}, {0.22f, 0, 0}, {0, 0.10f, 0}, 2, 1);
    }
    const auto across = [&](CarPart part, float z0, float y0, float half0, float z1, float y1, float half1, int nu, int nv, float bow) {
        press.sheet(part, nu, nv, [&](float u, float v) {
            const float x = mixf(-1, 1, u);
            return Vec3{x * mixf(half0, half1, v), mixf(y0, y1, v) + bow * (1 - x * x), mixf(z0, z1, v)};
        });
    };
    across(CarPart::GlassFront, -0.90f, 0.925f, 0.735f, -0.32f, 1.345f, 0.575f, 14, 7, 0.022f);
    across(CarPart::GlassRear, 0.76f, 1.345f, 0.575f, 1.34f, 0.955f, 0.735f, 14, 7, 0.022f);
    across(CarPart::Body, -0.34f, 1.350f, 0.605f, 0.78f, 1.350f, 0.605f, 14, 16, 0.035f);   // roof
    // Nose and tail.
    for (float end : {-1.0f, 1.0f}) {
        const float z = end * kHalf;
        press.sheet(CarPart::Body, 16, 6, [&](float u, float v) { const float x = mixf(-1, 1, end > 0 ? u : 1 - u); return Vec3{x * wide(z) * 0.955f, mixf(low(z), deck(z) - 0.055f, v), z + end * 0.012f * (1 - x * x)}; });
        press.box(end < 0 ? CarPart::FrontBumper : CarPart::RearBumper, {-0.74f, 0.33f, end < 0 ? z - 0.065f : z - 0.01f}, {0.74f, 0.46f, end < 0 ? z + 0.01f : z + 0.065f}, 16, 1, 1);
    }
    for (int i = 0; i < 4; ++i) press.flat(CarPart::Black, {0.40f, 0.52f + 0.032f * float(i), -2.172f}, {-0.80f, 0, 0}, {0, 0.016f, 0}, 8, 1);
    press.flat(CarPart::Steel, {-0.19f, 0.50f, 2.172f}, {0.38f, 0, 0}, {0, 0.10f, 0}, 2, 1);  // number plate
    press.sheet(CarPart::Black, 6, 20, [&](float u, float v) { const float z = mixf(-2.10f, 2.10f, v); return Vec3{mixf(-0.78f, 0.78f, u) * wide(z) / 0.865f, 0.24f, z}; });
    press.finish();
    return m;
}

// -------------------------------------------------------------- helicopter

// A light scout with open sides: egg-shaped cabin, engine on the roof, thin boom.
CarModel makeHelicopter() {
    CarModel m;
    m.helicopter = true;
    m.crashSpeed = 3.0f;
    m.mass = heli::kMass;
    m.centre = {0, 1.15f, 0.10f};
    m.coreLo = {-0.40f, 0.55f, -0.90f};
    m.coreHi = {0.40f, 1.70f, 0.95f};
    m.length = 8.0f;

    Grid g;
    g.yield = 9000;
    g.xs = {-0.80f, -0.40f, 0, 0.40f, 0.80f};
    g.ys = {0.50f, 0.95f, 1.45f, 1.93f, 2.34f};
    g.zs = steps(-2.0f, 1.24f, 12);
    g.kind = [](float x, float y, float z) {
        const float side = std::fabs(x);
        if (y > 2.2f) return side < 0.5f && z > -0.2f ? Spot::Soft : Spot::Empty;   // engine
        if (y > 1.8f) return z > -1.0f ? Spot::Soft : Spot::Empty;                  // roof
        if (y < 0.6f) return side < 0.5f && z > -1.1f && z < 1.1f ? Spot::Bolted : Spot::Soft;
        if (z > 0.9f) return side < 0.5f && z < 1.1f ? Spot::Bolted : Spot::Soft;   // back wall
        return y < 1.0f && z < -1.1f ? Spot::Soft : Spot::Empty;                    // nose
    };
    // The nose is narrower and lower at the front, like an egg.
    const auto wide = [](float z) { const float k = clampf((-0.7f - z) / 1.35f, 0, 1); return 0.86f * std::sqrt(std::max(0.05f, 1 - 0.80f * k * k)); };
    const auto belly = [](float z) { return 0.44f + 0.26f * std::pow(clampf((-0.9f - z) / 1.15f, 0, 1), 2.0f) + 0.5f * smooth01((z - 1.0f) / 1.3f); };
    g.shape = [=](Vec3 p) {
        if (p.y < 1.0f) return Vec3{p.x * wide(p.z) / 0.86f, p.y < 0.6f ? belly(p.z) + 0.06f : p.y, p.z};
        return p;
    };
    g.strength = [](Vec3 p) { return p.z < -1.0f ? -0.30f + 1.8f * (p.z + 2.0f) : 0.5f; };
    m.cage = buildCage(g);
    const auto node = [&](Vec3 p) {
        m.cage.nodes.push_back({p, 1 / kNodeMass, true});
        return m.cage.nodes.size() - 1;
    };
    const auto beam = [&](size_t a, size_t b, float yield) {
        m.cage.beams.push_back({uint16_t(a), uint16_t(b), length(m.cage.nodes[a].rest - m.cage.nodes[b].rest), yield});
    };
    const auto nearest = [&](Vec3 p, bool bolted, size_t among) {
        size_t best = 0;
        float near = 1e9f;
        for (size_t k = 0; k < among; ++k)
            if (const float d = length(m.cage.nodes[k].rest - p); d < near && (!bolted || m.cage.nodes[k].inverseMass == 0)) { near = d; best = k; }
        return best;
    };
    const size_t cabin = m.cage.nodes.size();
    for (size_t i = 0; i < cabin; ++i) {  // struts hold the roof up until something lands on it
        const Vec3 p = m.cage.nodes[i].rest;
        if (p.y < 1.8f || p.y > 2.2f) continue;
        for (float x : {-0.4f, 0.4f}) for (float z : {-0.45f, 0.45f}) beam(i, nearest({x, 0.5f, clampf(p.z + z, -0.9f, 0.95f)}, true, cabin), 5000);
    }
    // The boom: rings of four points, braced like a crane.
    const auto boomY = [](float z) { return mixf(1.60f, 1.84f, clampf((z - 1.6f) / 2.4f, 0, 1)); };
    const auto boomR = [](float z) { return mixf(0.24f, 0.11f, clampf((z - 1.6f) / 3.8f, 0, 1)); };
    std::vector<std::array<size_t, 4>> rings;
    for (float z = 1.75f; z < 5.7f; z += 0.55f) {
        std::array<size_t, 4> ring;
        for (size_t k = 0; k < 4; ++k) ring[k] = node({(k & 1 ? 1.0f : -1.0f) * boomR(z), boomY(z) + (k & 2 ? 1.0f : -1.0f) * boomR(z), z});
        for (size_t a = 0; a < 4; ++a) for (size_t b = a + 1; b < 4; ++b) beam(ring[a], ring[b], 7000);
        if (!rings.empty())
            for (size_t a = 0; a < 4; ++a) for (size_t b = 0; b < 4; ++b) beam(rings.back()[a], ring[b], a == b ? 12000.0f : 5000.0f);
        rings.push_back(ring);
    }
    for (size_t a = 0; a < 4; ++a) {  // to the back wall and the roof
        const Vec3 p = m.cage.nodes[rings[0][a]].rest;
        for (const Vec3& to : {Vec3{-0.4f, 0.95f, 0.97f}, Vec3{0.4f, 0.95f, 0.97f}, Vec3{-0.4f, 1.45f, 0.97f}, Vec3{0.4f, 1.45f, 0.97f}, Vec3{p.x, 1.93f, 0.7f}})
            beam(rings[0][a], nearest(to, to.y < 1.5f, cabin), 9000);
    }
    for (const Vec3& tip : {Vec3{0, 2.42f, 5.72f}, Vec3{0, 1.36f, 5.72f}}) {
        const size_t i = node(tip);
        for (size_t k = 0; k < 4; ++k) { beam(i, rings.back()[k], 2500); beam(i, rings[rings.size() - 2][k], 2500); }
    }
    for (float s : {-1.0f, 1.0f}) {  // tailplane
        const size_t i = node({s * 0.72f, 1.86f, 4.80f});
        for (size_t k = 0; k < 4; ++k) { beam(i, rings[5][k], 2500); beam(i, rings[6][k], 2500); }
    }
    for (float s : {-1.0f, 1.0f}) {  // skids
        size_t last = 0;
        for (int k = 0; k < 5; ++k) {
            const float z = -1.45f + 0.72f * float(k);
            const size_t i = node({s * heli::kSkidX, 0.07f, z});
            if (k) beam(last, i, 12000);
            for (const Vec3& to : {Vec3{s * 0.4f, 0.5f, z}, Vec3{s * 0.4f, 0.5f, z - 0.5f}, Vec3{s * 0.4f, 0.5f, z + 0.5f}, Vec3{-s * 0.4f, 0.5f, z}})
                beam(i, nearest({to.x, to.y, clampf(to.z, -0.9f, 0.95f)}, true, cabin), 7500);
            last = i;
        }
    }

    const auto hull = [&](Vec3 lo, Vec3 hi, int face) { m.hull.push_back({lo, hi, face, {}}); };
    hull({-0.62f, 0.46f, -1.05f}, {0.62f, 0.56f, 1.05f}, -1);
    hull({-0.62f, 0.56f, 1.00f}, {0.62f, 1.86f, 1.12f}, -1);
    for (float s : {-1.0f, 1.0f}) hull({s * 0.42f - 0.21f, 0.56f, -0.62f}, {s * 0.42f + 0.21f, 0.84f, -0.20f}, -1);
    for (int lane = 0; lane < 3; ++lane) hull({-0.66f + 0.44f * float(lane), 0.50f, -2.02f}, {-0.22f + 0.44f * float(lane), 0.98f, -1.06f}, 5);
    hull({-0.72f, 1.86f, -0.95f}, {0.72f, 2.00f, 1.15f}, 2);
    hull({-0.40f, 2.00f, -0.25f}, {0.40f, 2.38f, 1.30f}, 2);
    hull({-0.20f, 1.42f, 1.12f}, {0.20f, 1.84f, 2.60f}, 6);
    hull({-0.15f, 1.62f, 2.60f}, {0.15f, 1.94f, 4.10f}, 6);
    hull({-0.12f, 1.72f, 4.10f}, {0.12f, 1.96f, 5.60f}, 6);
    hull({-0.04f, 1.36f, 5.45f}, {0.04f, 2.42f, 5.95f}, 6);
    hull({-0.72f, 1.83f, 4.62f}, {0.72f, 1.89f, 4.98f}, 6);
    for (float s : {-1.0f, 1.0f})
        for (float z : {-1.60f, 0.0f}) hull({s * heli::kSkidX - 0.045f, 0.02f, z}, {s * heli::kSkidX + 0.045f, 0.11f, z + 1.58f}, 6);

    Press press(m, 1);
    // Lower shell, from the sill on one side, under the belly, to the other.
    const auto sill = [](float z) { return 0.60f + 0.42f * smooth01((-1.02f - z) / 0.10f) + 1.40f * smooth01((z - 1.00f) / 0.12f) * (1 - 0.18f * clampf((z - 1.12f) / 1.1f, 0, 1)); };
    const auto shell = [&](float z, float a, float grow) {  // a from -1 to 1 across
        const float w = (z < 1.0f ? wide(z) : mixf(0.86f, 0.25f, smooth01((z - 1.0f) / 1.25f))) + grow, lo = belly(z) - grow, hi = std::max(sill(z), lo + 0.10f);
        const float t = a * kPi * 0.5f, side = std::pow(std::fabs(std::sin(t)), 0.62f), up = 1 - std::pow(std::max(0.0f, std::cos(t)), 0.55f);
        return Vec3{std::copysign(side, a) * w, mixf(lo, hi, up), z};
    };
    press.sheet(CarPart::Body, 30, 44, [&](float u, float v) { return shell(mixf(-2.04f, 2.25f, v), mixf(-1, 1, u), 0); });
    press.sheet(CarPart::Dark, 20, 18, [&](float u, float v) { return shell(mixf(1.02f, -2.00f, v), mixf(-1, 1, u), -0.022f); });  // lining
    press.sheet(CarPart::Body, 14, 5, [&](float u, float v) {  // rounds off the nose
        const Vec3 p = shell(-2.04f, mixf(-1, 1, u), 0), c{0, 0.84f, -2.13f};
        return mix(c, p, v);
    });
    press.sheet(CarPart::Body, 14, 8, [&](float u, float v) {  // and closes it over the pilots' feet
        const float side = mixf(-1, 1, u), z = mixf(-1.46f, -2.04f, v), w = wide(z), tip = smooth01((v - 0.75f) * 4) * (1 - std::fabs(side));
        return Vec3{side * w, 1.02f + 0.035f * (1 - side * side) * (1 - v) - 0.18f * tip, z - 0.09f * tip};
    });
    press.flat(CarPart::Dark, {-0.72f, 0.565f, 1.02f}, {1.44f, 0, 0}, {0, 0, -2.45f}, 8, 12);   // floor
    press.flat(CarPart::Dark, {0.78f, 0.56f, 1.06f}, {-1.56f, 0, 0}, {0, 1.38f, 0}, 8, 8);      // back wall
    // Roof and the engine on it.
    press.sheet(CarPart::Body, 14, 18, [&](float u, float v) {
        const float x = mixf(-1, 1, u), z = mixf(1.30f, -1.02f, v), drop = smooth01((-0.55f - z) / 0.5f);
        return Vec3{x * mixf(0.80f, 0.70f, drop), 2.02f - 0.10f * x * x * x * x - 0.07f * drop, z};
    });
    press.sheet(CarPart::Dark, 14, 10, [&](float u, float v) { return Vec3{mixf(0.78f, -0.78f, u), 1.915f, mixf(1.06f, -1.00f, v)}; });
    press.sheet(CarPart::Body, 16, 18, [&](float u, float v) {
        const float a = mixf(-1, 1, u) * kPi * 0.5f, z = mixf(2.10f, -0.50f, v);
        const float size = std::sqrt(std::max(0.0f, 1 - std::pow(clampf((0.0f - z) / 0.52f, 0, 1), 2.0f))) * (1 - 0.55f * smooth01((z - 0.9f) / 1.2f));
        return Vec3{std::sin(a) * 0.44f * std::max(size, 0.05f), 1.97f + std::pow(std::max(0.0f, std::cos(a)), 0.6f) * 0.44f * size - 0.22f * smooth01((z - 1.2f) / 0.9f), z};
    });
    for (float s : {-1.0f, 1.0f}) press.flat(CarPart::Black, {s * 0.452f, 2.06f, s > 0 ? 0.75f : 0.25f}, {0, 0, s > 0 ? -0.5f : 0.5f}, {0, 0.20f, 0}, 4, 2);  // air intakes
    // Boom, fin and tailplane.
    press.sheet(CarPart::Body, 12, 30, [&](float u, float v) {
        const float z = mixf(1.9f, 5.72f, v), a = -u * 2 * kPi, rr = boomR(z) * 1.06f;
        return Vec3{std::cos(a) * rr, boomY(z) + std::sin(a) * rr, z};
    });
    for (float s : {-1.0f, 1.0f})
        press.sheet(CarPart::Dark, 4, 12, [&](float u, float v) {
            const float y = mixf(1.34f, 2.44f, v), back = std::fabs(y - 1.84f) * 0.45f;
            return Vec3{s * 0.028f, y, mixf(5.38f, 5.86f, s > 0 ? 1 - u : u) + back * 0.7f};
        });
    for (float y : {1.845f, 1.875f})
        press.flat(CarPart::Dark, {y > 1.86f ? -0.72f : 0.72f, y, 4.98f}, {y > 1.86f ? 1.44f : -1.44f, 0, 0}, {0, 0, -0.36f}, 12, 3);
    press.disc(CarPart::HeadlightLeft, {0, 0.84f, -2.142f}, 0.075f, -1);
    press.flat(CarPart::TailLights, {-0.03f, 2.43f, 6.16f}, {0.06f, 0, 0}, {0, 0.05f, 0}, 1, 1);
    press.finish();
    return m;
}

// -------------------------------------------------------------------- tank

// An open-topped medium tank. The turret is drawn by game/tank.cpp, because it turns.
CarModel makeTank() {
    using namespace tank;
    CarModel m;
    m.mass = kMass;
    m.centre = {0, 0.72f, 0.05f};
    m.coreLo = {-0.9f, 0.60f, -2.0f};
    m.coreHi = {0.9f, 1.20f, 2.0f};
    m.length = 2 * kHalfLong;
    m.crashSpeed = 1e9f;

    Grid g;  // only so that blasts can tell how close they are
    g.xs = {-kHalfWide, -0.7f, 0, 0.7f, kHalfWide};
    g.ys = {kBelly, 0.90f, kDeck, kDeck + kWall};
    g.zs = steps(-kHalfLong, kHalfLong, 8);
    g.kind = [](float x, float y, float z) { return y > kDeck + 0.1f && (std::fabs(x) > 1.2f || std::fabs(z - 0.2f) > 1.2f) ? Spot::Empty : Spot::Bolted; };
    g.shape = [](Vec3 p) { return p; };
    g.strength = [](Vec3) { return 0.0f; };
    m.cage = buildCage(g);

    const auto hull = [&](Vec3 lo, Vec3 hi) { m.hull.push_back({lo, hi, -1, {}}); };
    hull({-0.94f, kBelly, -2.20f}, {0.94f, 0.96f, 2.45f});
    hull({-0.94f, 0.66f, -2.55f}, {0.94f, 0.96f, -2.20f});
    hull({-kHalfWide, 0.96f, -1.95f}, {kHalfWide, kDeck, 2.55f});
    hull({-kHalfWide, 0.96f, -2.45f}, {kHalfWide, 1.12f, -1.95f});
    const float z0 = kTurret.z - kHalfTurret, z1 = kTurret.z + kHalfTurret, top = kDeck + kWall;
    for (float s : {-1.0f, 1.0f}) hull({s > 0 ? kHalfTurret - 0.10f : -kHalfTurret, kDeck, z0}, {s > 0 ? kHalfTurret : 0.10f - kHalfTurret, top, z1});
    hull({-kHalfTurret + 0.1f, kDeck, z0 - 0.1f}, {kHalfTurret - 0.1f, top, z0});
    hull({-kHalfTurret + 0.1f, kDeck, z1 - 0.1f}, {kHalfTurret - 0.1f, top, z1});

    Press press(m, 1);
    // Nose: lower plate, glacis, then the deck with the driver's hatch in it.
    const auto across = [&](CarPart part, float half, float z0, float y0, float z1, float y1, int nu, int nv) {
        press.sheet(part, nu, nv, [&](float u, float v) { return Vec3{mixf(-half, half, u), mixf(y0, y1, v), mixf(z0, z1, v)}; });
    };
    across(CarPart::Body, 0.94f, -2.05f, kBelly, -2.60f, 0.78f, 6, 2);
    across(CarPart::Body, 0.94f, -2.60f, 0.78f, -2.42f, 1.02f, 6, 1);
    across(CarPart::Body, kHalfWide, -2.42f, 1.02f, -1.72f, kDeck, 10, 4);
    across(CarPart::Body, kHalfWide, kWellHi.z, kDeck, 1.45f, kDeck, 10, 8);
    press.flat(CarPart::Body, {-kHalfWide, kDeck, kWellLo.z}, {kHalfWide + kWellLo.x, 0, 0}, {0, 0, kWellHi.z - kWellLo.z}, 2, 2);
    press.flat(CarPart::Body, {kWellHi.x, kDeck, kWellLo.z}, {kHalfWide - kWellHi.x, 0, 0}, {0, 0, kWellHi.z - kWellLo.z}, 4, 2);
    const Vec3 deep{0, kWellHi.y - kWellLo.y, 0}, wide{kWellHi.x - kWellLo.x, 0, 0}, along{0, 0, kWellHi.z - kWellLo.z};
    press.flat(CarPart::Dark, kWellLo, wide, along, 2, 2);     // the driver's floor
    press.flat(CarPart::Dark, kWellLo + along, wide, deep, 2, 2);
    press.flat(CarPart::Dark, kWellLo + wide, wide * -1.0f, deep, 2, 2);
    press.flat(CarPart::Dark, kWellLo, along, deep, 2, 2);
    press.flat(CarPart::Dark, kWellLo + wide + along, along * -1.0f, deep, 2, 2);
    across(CarPart::Dark, kHalfWide, 1.45f, kDeck, 2.52f, kDeck - 0.06f, 10, 4);          // engine deck
    across(CarPart::Body, kHalfWide, 2.52f, kDeck - 0.06f, 2.62f, 0.98f, 10, 1);
    across(CarPart::Body, 0.94f, 2.62f, 0.98f, 2.40f, kBelly, 6, 2);
    press.flat(CarPart::Black, {0.94f, kBelly, 2.40f}, {-1.88f, 0, 0}, {0, 0, -4.45f}, 4, 6);  // belly
    for (float s : {-1.0f, 1.0f}) {
        // Side of the hull behind the wheels, and the box over the track with its skirt.
        const auto wall = [&](CarPart part, float x, float z0, float z1, float y0, float y1, int nu, int nv) {
            press.sheet(part, nu, nv, [&](float u, float v) { return Vec3{s * x, mixf(y0, y1, v), mixf(z0, z1, s > 0 ? 1 - u : u)}; });
        };
        wall(CarPart::Dark, 0.94f, -2.30f, 2.45f, kBelly, 1.00f, 8, 2);
        press.sheet(CarPart::Body, 12, 2, [&](float u, float v) {
            const float z = mixf(-2.42f, 2.60f, s > 0 ? 1 - u : u), top = z < -1.72f ? mixf(1.02f, kDeck, (z + 2.42f) / 0.70f) : z > 1.45f ? kDeck - 0.06f * (z - 1.45f) / 1.07f : kDeck;
            return Vec3{s * kHalfWide, mixf(0.94f, top, v), z};
        });
        press.flat(CarPart::Dark, {s > 0 ? 0.94f : -kHalfWide, 0.945f, -2.42f}, {kHalfWide - 0.94f, 0, 0}, {0, 0, 5.02f}, 1, 8);  // underside of it
        for (int k = 0; k < 5; ++k) {  // skirt plates, with gaps
            const float a = -2.10f + 0.86f * float(k);
            press.box(CarPart::Body, {s > 0 ? kHalfWide : -kHalfWide - 0.025f, 0.70f, a}, {s > 0 ? kHalfWide + 0.025f : -kHalfWide, 1.00f, a + 0.82f}, 1, 1, 2);
        }
        press.box(CarPart::Body, {s * 1.16f - 0.20f, kDeck - 0.02f, 1.55f}, {s * 1.16f + 0.20f, kDeck + 0.16f, 2.35f}, 1, 1, 2);  // stowage
        press.disc(s < 0 ? CarPart::HeadlightLeft : CarPart::HeadlightRight, {s * 1.18f, 1.10f, -2.42f}, 0.075f, -1);
        press.box(CarPart::Black, {s * 1.18f - 0.10f, 1.02f, -2.41f}, {s * 1.18f + 0.10f, 1.20f, -2.28f}, 1, 1, 1);
        press.box(CarPart::Steel, {s * 0.55f - 0.05f, 0.62f, -2.72f}, {s * 0.55f + 0.05f, 0.76f, -2.50f}, 1, 1, 1);  // tow eyes
        press.flat(CarPart::TailLights, {s * 1.15f - 0.06f, 1.08f, 2.63f}, {0.12f, 0, 0}, {0, 0.05f, 0}, 1, 1);
        press.box(CarPart::Steel, {s * 0.55f - 0.10f, 0.96f, 2.52f}, {s * 0.55f + 0.10f, 1.10f, 2.80f}, 1, 1, 1);    // exhausts
    }
    for (int i = 0; i < 9; ++i) press.box(CarPart::Black, {-0.85f, kDeck - 0.03f, 1.56f + 0.10f * float(i)}, {0.85f, kDeck + 0.015f, 1.60f + 0.10f * float(i)}, 2, 1, 1);  // grille
    press.finish();
    return m;
}

}  // namespace

const CarModel& tankModel() { static const CarModel m = makeTank(); return m; }
const CarModel& heliModel() { static const CarModel m = makeHelicopter(); return m; }
const CarModel& jeepModel() { static const CarModel m = makeJeep(); return m; }
const CarModel& sedanModel() { static const CarModel m = makeSedan(1); return m; }
CarModel simpleSedan() { return makeSedan(0.34f); }

Binding CarModel::bind(Vec3 p) const {
    std::array<std::pair<float, uint16_t>, 4> best;
    best.fill({1e9f, 0});
    for (size_t i = 0; i < cage.nodes.size(); ++i) {
        const Vec3 d = cage.nodes[i].rest - p;
        const float far = dot(d, d);
        if (far >= best[3].first) continue;
        best[3] = {far, uint16_t(i)};
        std::sort(best.begin(), best.end());
    }
    Binding b;
    float sum = 0;
    // The fourth nearest fades to nothing, so that neighbouring vertices with different nodes still agree.
    const float edge = best[3].first * 1.05f + 1e-4f;
    for (size_t k = 0; k < 4; ++k) {
        b.node[k] = best[k].second;
        b.weight[k] = (1 / (best[k].first + 0.0008f) - 1 / (edge + 0.0008f));
        sum += b.weight[k];
    }
    for (float& w : b.weight) w /= sum;
    return b;
}

Vec3 movedAt(const SoftBody& metal, const Binding& b) {
    Vec3 m;
    for (size_t k = 0; k < 4; ++k) m = m + metal.moved(b.node[k]) * b.weight[k];
    return m;
}

float CarModel::wheelRadius(const SoftBody& metal, Vec3 c) const {
    if (!metal.isDented()) return c.y;
    const float drop = movedAt(metal, bind({c.x, 0.75f, c.z})).y;
    return drop < -0.25f ? clampf(c.y + drop * 0.6f, 0.10f, c.y) : c.y;
}

std::vector<CarModel::HullBox> CarModel::fittedHull(const SoftBody& metal) const {
    std::vector<HullBox> out = hull;
    if (!metal.isDented()) return out;
    for (HullBox& h : out) {
        if (h.face < 0) {  // the cabin is rigid, until it has been under a tank
            float drop = 0;
            int n = 0;
            for (size_t i = 0; i < cage.nodes.size(); ++i) {
                const Vec3 p = cage.nodes[i].rest;
                if (p.x < h.lo.x - 0.1f || p.x > h.hi.x + 0.1f || p.z < h.lo.z - 0.1f || p.z > h.hi.z + 0.1f || p.y < h.hi.y - 0.10f) continue;
                drop += metal.moved(i).y;
                ++n;
            }
            if (n && drop / float(n) < -0.25f) h.hi.y = std::max(h.lo.y + 0.04f, h.hi.y + drop / float(n));
            continue;
        }
        if (h.nodes.empty()) continue;
        if (h.face == 6) {
            Vec3 mean;
            for (uint16_t i : h.nodes) mean = mean + metal.moved(i) * (1.0f / float(h.nodes.size()));
            h.lo = h.lo + mean;
            h.hi = h.hi + mean;
            continue;
        }
        const int axis = h.face / 2;
        const float sign = h.face & 1 ? -1.0f : 1.0f;
        const auto get = [&](Vec3& v) -> float& { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; };
        float mean = 0, most = -1e9f;
        for (uint16_t i : h.nodes) {
            Vec3 m = metal.moved(i);
            mean += get(m) * sign / float(h.nodes.size());
            most = std::max(most, get(m) * sign);
        }
        const float change = std::min(0.0f, (mean + most) * 0.5f);
        float &inner = sign > 0 ? get(h.lo) : get(h.hi), &outer = sign > 0 ? get(h.hi) : get(h.lo);
        outer += sign * change;
        if ((outer - inner) * sign < 0.05f) outer = inner + sign * 0.05f;
    }
    return out;
}

CarDamage assessDamage(const CarModel& model, const SoftBody& metal) {
    CarDamage d;
    if (!metal.isDented()) return d;
    if (model.helicopter) {
        float engine = 0, tail = 0, roof = 0;
        int ne = 0, nt = 0;
        for (size_t i = 0; i < model.cage.nodes.size(); ++i) {
            const Vec3 p = model.cage.nodes[i].rest;
            const float far = length(metal.moved(i));
            d.worst = std::max(d.worst, far);
            if (p.y > 1.8f && p.z < 1.7f) roof = std::max(roof, far);
            if (p.y > 1.8f && p.z > 0.2f && p.z < 1.7f) { engine += far; ++ne; }
            if (p.z > 5.2f) { tail += far; ++nt; }
            if (p.z < -1.8f) d.front = std::max(d.front, metal.moved(i).z);
        }
        d.roof = roof;
        d.tail = tail / float(std::max(nt, 1));
        d.engine = 1 - clampf((engine / float(std::max(ne, 1)) - 0.05f) / 0.30f, 0, 1) - 0.5f * clampf((d.worst - 0.35f) / 0.6f, 0, 1);
        d.engine = std::max(d.engine, 0.0f);
        return d;
    }
    const float end = model.length * 0.5f - 0.15f;
    float left = 0, right = 0, front = 0, rear = 0;
    int nl = 0, nr = 0, nb = 0;
    const auto& nodes = model.cage.nodes;
    float wheel[4] = {};
    for (size_t i = 0; i < nodes.size(); ++i) {
        const Vec3 p = nodes[i].rest, m = metal.moved(i);
        const float far = length(m);
        d.worst = std::max(d.worst, far);
        if (p.z < -end) { front = m.z; (p.x < 0 ? left : right) += front; ++(p.x < 0 ? nl : nr); }
        if (p.z > end) { rear -= m.z; ++nb; }
        for (int k = 0; k < 4; ++k)
            if (length(p - model.wheels[k]) < 0.48f) wheel[k] = std::max(wheel[k], far);
    }
    left /= float(std::max(nl, 1));
    right /= float(std::max(nr, 1));
    d.front = std::max(0.0f, (left + right) * 0.5f);
    d.rear = std::max(0.0f, rear / float(std::max(nb, 1)));
    d.engine = 1 - clampf((d.front - 0.10f) / 0.55f, 0, 1);
    d.pull = clampf((right - left) * 0.16f, -0.09f, 0.09f);
    for (int k = 0; k < 4; ++k) d.flat[k] = wheel[k] > 0.34f;
    // Brittle things break where the metal under them has moved unevenly.
    for (size_t p = 0; p < kCarParts; ++p) {
        const CarPart part = CarPart(p);
        float limit = 1e9f;
        if (part >= CarPart::GlassFront) limit = 0.055f;
        else if (part == CarPart::HeadlightLeft || part == CarPart::HeadlightRight || part == CarPart::TailLights) limit = 0.06f;
        else if (part == CarPart::FrontBumper || part == CarPart::RearBumper) limit = 0.48f;
        else continue;
        const CarModel::Range r = model.parts[p];
        float most = 0, least = 1e9f;
        for (uint32_t i = r.first; i < r.first + r.count; i += 3) {
            const float far = length(movedAt(metal, model.bindings[model.triangles[i]]));
            most = std::max(most, far);
            least = std::min(least, far);
        }
        d.gone[p] = r.count && (part >= CarPart::GlassFront ? most - least * 0.5f > limit : most > limit);
    }
    return d;
}

}  // namespace vern
