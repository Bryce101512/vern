#include "car_model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

#include "jeep_spec.h"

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

}  // namespace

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

std::vector<CarModel::HullBox> CarModel::fittedHull(const SoftBody& metal) const {
    std::vector<HullBox> out = hull;
    if (!metal.isDented()) return out;
    for (HullBox& h : out) {
        if (h.face < 0 || h.nodes.empty()) continue;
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
