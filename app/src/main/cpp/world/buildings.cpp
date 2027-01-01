#include "buildings.h"

#include <map>

#include "../physics/car_model.h"

namespace vern {
namespace {

constexpr float kWall = 0.22f;          // thickness of outer walls
constexpr Color kPlaster{0.42f, 0.40f, 0.36f};
constexpr Color kFloor{0.20f, 0.155f, 0.105f};
constexpr Color kFrame{0.10f, 0.10f, 0.10f};
constexpr Color kWood{0.20f, 0.14f, 0.08f};

Color shade(Color c, float k) { return {c.r * k, c.g * k, c.b * k}; }

// Flat rectangle facing `n`, whichever way round its edges are given.
void face(Builder& b, Vec3 corner, Vec3 u, Vec3 v, Vec3 n, Color c, Material m, float cell) {
    if (dot(cross(u, v), n) < 0) b.quad(corner, v, u, c, m, cell);
    else b.quad(corner, u, v, c, m, cell);
}

// One outer wall of an open building. Positions are given as distance along the
// wall, height, and depth inward from its outer face.
struct WallPlane {
    Vec3 origin, along, in;
    Vec3 at(float u, float y, float d) const { return origin + along * u + Vec3{0, y, 0} + in * d; }
};

// A solid piece of outer wall: brick outside, plaster inside, and its edges where openings show them.
void panel(Builder& b, const WallPlane& w, float u0, float u1, float y0, float y1, Color wall) {
    if (u1 - u0 < 0.01f) return;
    const Vec3 u = w.along * (u1 - u0), v{0, y1 - y0, 0}, d = w.in * kWall;
    face(b, w.at(u0, y0, 0), u, v, w.in * -1.0f, wall, Material::Brick, 1.5f);
    face(b, w.at(u0, y0, kWall), u, v, w.in, kPlaster, Material::Plain, 1.0f);
    const Color edge = shade(wall, 0.75f);
    face(b, w.at(u0, y0, 0), d, v, w.along * -1.0f, edge, Material::Concrete, 2.0f);
    face(b, w.at(u1, y0, 0), d, v, w.along, edge, Material::Concrete, 2.0f);
    face(b, w.at(u0, y1, 0), u, d, {0, 1, 0}, edge, Material::Concrete, 2.0f);
    face(b, w.at(u0, y0, 0), u, d, {0, -1, 0}, edge, Material::Concrete, 2.0f);
    const Vec3 p = w.at(u0, y0, 0), q = w.at(u1, y1, kWall);
    b.solid(lowest(p, q), highest(p, q));
    b.occluder(lowest(p, q), highest(p, q), false);
}

// A floor with a rectangular hole.
void floorWithHole(Builder& b, Vec3 lo, Vec3 hi, Vec3 holeLo, Vec3 holeHi, Color top, Material m, bool hole) {
    const auto slab = [&](float x0, float z0, float x1, float z1) {
        if (x1 - x0 > 0.02f && z1 - z0 > 0.02f) b.box({x0, lo.y, z0}, {x1, hi.y, z1}, kPlaster, Material::Plain, top, m, 1.3f);
    };
    if (!hole) { slab(lo.x, lo.z, hi.x, hi.z); return; }
    slab(lo.x, lo.z, hi.x, holeLo.z);
    slab(lo.x, holeHi.z, hi.x, hi.z);
    slab(lo.x, holeLo.z, holeLo.x, holeHi.z);
    slab(holeHi.x, holeLo.z, hi.x, holeHi.z);
}

void furnish(Builder& b, Vec3 lo, Vec3 hi, Random& rng, const std::vector<float>& eastDoors, float innerDoor) {
    // Along the east wall, under the windows, and in the middle of the room.
    for (float z = lo.z + 0.5f; z + 1.6f < hi.z; z += 2.8f) {
        const float r = rng.next();
        const float x = hi.x - 0.03f;
        bool doorway = false;
        for (float d : eastDoors) doorway |= z < d + 1.2f && z + 1.8f > d - 1.2f;
        if (doorway) continue;
        if (r < 0.35f) b.box({x - 0.5f, lo.y, z}, {x, lo.y + 0.85f, z + 1.4f}, shade(kWood, rng.range(0.7f, 1.3f)), Material::Plain, 0.8f);  // cupboard
        else if (r < 0.60f) {  // sofa
            const Color c{rng.range(0.05f, 0.25f), rng.range(0.05f, 0.20f), rng.range(0.05f, 0.22f)};
            b.box({x - 0.85f, lo.y, z}, {x - 0.2f, lo.y + 0.42f, z + 1.8f}, c, Material::Plain, 0.8f);
            b.box({x - 0.2f, lo.y, z}, {x, lo.y + 0.85f, z + 1.8f}, c, Material::Plain, 0.8f);
        }
    }
    // Against the inner wall: shelves, and a rug on the floor.
    for (float z = lo.z + 1.0f; z + 1.5f < hi.z; z += 3.1f)
        if (rng.next() < 0.4f && (z > innerDoor + 1.2f || z + 1.3f < innerDoor - 0.1f)) {
            const Color c = shade(kWood, rng.range(0.6f, 1.2f));
            const float h = lo.y + rng.range(1.1f, 2.0f);
            b.box({lo.x, lo.y, z}, {lo.x + 0.32f, h, z + 0.04f}, c, Material::Wood, 1.0f);
            b.box({lo.x, lo.y, z + 1.16f}, {lo.x + 0.32f, h, z + 1.2f}, c, Material::Wood, 1.0f);
            for (float y = lo.y + 0.05f; y < h; y += 0.42f) {
                b.box({lo.x, y, z + 0.04f}, {lo.x + 0.30f, y + 0.03f, z + 1.16f}, c, Material::Wood, 1.2f, true, false);
                for (float q = z + 0.08f; q < z + 1.05f && y + 0.35f < h; q += rng.range(0.05f, 0.16f)) {  // books
                    if (rng.next() < 0.25f) { q += 0.15f; continue; }
                    b.box({lo.x + 0.03f, y + 0.03f, q}, {lo.x + 0.22f, y + rng.range(0.20f, 0.32f), q + 0.04f}, {rng.range(0.04f, 0.3f), rng.range(0.04f, 0.2f), rng.range(0.04f, 0.2f)}, Material::Plain, 1.0f, false, false);
                }
            }
            b.solid({lo.x, lo.y, z}, {lo.x + 0.30f, h, z + 1.2f});
        }
    if (const float w = hi.x - lo.x; w > 3 && rng.next() < 0.7f) {
        const Color c{rng.range(0.12f, 0.3f), rng.range(0.05f, 0.12f), rng.range(0.05f, 0.14f)};
        const float z = mixf(lo.z, hi.z, 0.6f);
        b.box({lo.x + w * 0.25f, lo.y, z - 1.1f}, {lo.x + w * 0.75f, lo.y + 0.012f, z + 1.1f}, c, Material::Plain, c, Material::Plain, 1.2f, false, false);
    }
    const Vec3 mid{(lo.x + hi.x) * 0.5f, 0, mixf(lo.z, hi.z, 0.25f)};
    if (hi.x - lo.x > 4.0f && rng.next() < 0.7f) addTable(b, {mid.x - 0.2f, lo.y, mid.z - 0.45f}, {mid.x + 1.2f, lo.y + 0.76f, mid.z + 0.45f});
}

void openBuildingNear(Builder& b, const OpenBuilding& o, Random& rng) {
    const Vec3 lo = o.lo, hi = lo + Vec3{float(o.baysX) * kBayWidth, float(o.storeys) * kStorey, float(o.baysZ) * kBayWidth};
    const float ground = lo.y + 0.14f;
    const auto floorOf = [&](int s) { return s == 0 ? ground : lo.y + float(s) * kStorey; };

    // Outer walls, one storey and one side at a time.
    const WallPlane planes[4] = {{{hi.x, lo.y, lo.z}, {0, 0, 1}, {-1, 0, 0}}, {{lo.x, lo.y, lo.z}, {0, 0, 1}, {1, 0, 0}},
                                 {{lo.x, lo.y, hi.z}, {1, 0, 0}, {0, 0, -1}}, {{lo.x, lo.y, lo.z}, {1, 0, 0}, {0, 0, 1}}};
    for (int side = 0; side < 4; ++side) {
        const WallPlane& w = planes[side];
        const int bays = side < 2 ? o.baysZ : o.baysX;
        const float end = float(bays) * kBayWidth, first = side < 2 ? 0 : kWall, last = side < 2 ? end : end - kWall;
        for (int s = 0; s < o.storeys; ++s) {
            const float y = float(s) * kStorey;
            const auto isDoor = [&](int bay) {
                for (const Door& d : o.doors) if (s == 0 && d.side == side && d.bay == bay) return true;
                return false;
            };
            panel(b, w, first, last, y + 2.5f, y + kStorey, o.wall);  // above the windows
            float from = first, pier = first;
            for (int bay = 0; bay < bays; ++bay) {
                const float u = float(bay) * kBayWidth;
                if (isDoor(bay)) {  // opening down to the floor
                    panel(b, w, from, u + 0.75f, y, y + 1.0f, o.wall);
                    from = u + 2.05f;
                    panel(b, w, pier, u + 0.75f, y + 1.0f, y + 2.5f, o.wall);
                    pier = u + 2.05f;
                    continue;
                }
                panel(b, w, pier, u + 0.70f, y + 1.0f, y + 2.5f, o.wall);
                pier = u + 2.10f;
                // Window sill.
                const Vec3 p = w.at(u + 0.62f, y + 0.94f, -0.07f), q = w.at(u + 2.18f, y + 1.0f, kWall + 0.05f);
                b.box(lowest(p, q), highest(p, q), {0.34f, 0.33f, 0.30f}, Material::Concrete, {0.34f, 0.33f, 0.30f}, Material::Concrete, 2.0f, false, false);
            }
            panel(b, w, from, last, y, y + 1.0f, o.wall);
            panel(b, w, pier, last, y + 1.0f, y + 2.5f, o.wall);
        }
    }

    // Floors and stairs.
    const Vec3 inLo = lo + Vec3{kWall, 0, kWall}, inHi = hi - Vec3{kWall, 0, kWall};
    constexpr int kSteps = 16;
    constexpr float kTread = 0.29f, kStairWidth = 1.30f;
    const float stairZ = inLo.z + 1.2f, stairEnd = stairZ + kSteps * kTread;
    const Vec3 holeLo{inLo.x, 0, stairZ + 0.9f}, holeHi{inLo.x + kStairWidth + 0.06f, 0, stairEnd};
    b.box({inLo.x, lo.y, inLo.z}, {inHi.x, ground, inHi.z}, kFloor, Material::Plain, kFloor, Material::Wood, 1.1f);
    for (const Door& d : o.doors) {  // the floor carries on through the doorway
        const WallPlane& w = planes[d.side];
        const Vec3 p = w.at(float(d.bay) * kBayWidth + 0.75f, 0, -0.02f), q = w.at(float(d.bay) * kBayWidth + 2.05f, 0.14f, kWall);
        b.box(lowest(p, q), highest(p, q), kFloor, Material::Concrete, 1.0f);
    }
    for (int s = 0; s < o.storeys; ++s) {
        const bool up = o.stairs && (s + 1 < o.storeys || o.roofAccess);
        const float y = floorOf(s), next = lo.y + float(s + 1) * kStorey;
        const bool top = s + 1 == o.storeys;
        floorWithHole(b, {inLo.x, next - 0.2f, inLo.z}, {inHi.x, next, inHi.z}, holeLo, holeHi, top ? o.roof : kFloor, top ? Material::Concrete : Material::Wood, up);
        if (up) {
            const float rise = (next - y) / kSteps;
            for (int k = 0; k < kSteps; ++k) {
                const float z = stairZ + float(k) * kTread, t = y + rise * float(k + 1);
                b.box({inLo.x + 0.02f, std::max(y, t - 0.34f), z}, {inLo.x + kStairWidth, t, z + kTread}, shade(kFloor, 1.25f), Material::Wood, 1.0f);
            }
            // Railings around the opening above.
            const auto rail = [&](Vec3 a, Vec3 c) { b.box(a, c, kSteel, Material::Metal, 2.0f, false); };
            rail({holeHi.x, next, holeLo.z}, {holeHi.x + 0.05f, next + 0.95f, holeHi.z});
            rail({holeLo.x, next, holeLo.z - 0.05f}, {holeHi.x + 0.05f, next + 0.95f, holeLo.z});
        }
        for (float x = lo.x + kBayWidth; x < hi.x - 1; x += 2 * kBayWidth)  // ceiling lights
            for (float z = lo.z + kBayWidth * 1.5f; z < hi.z - 1; z += 2 * kBayWidth) {
                if (up && x < holeHi.x + 0.4f && z > holeLo.z - 0.4f && z < holeHi.z + 0.4f) continue;
                const Color glow{0.85f, 0.78f, 0.62f};
                b.box({x - 0.35f, next - 0.25f, z - 0.07f}, {x + 0.35f, next - 0.2f, z + 0.07f}, glow, Material::Glow, glow, Material::Glow, 2.0f, false, false);
                b.lamps.push_back({x, next - 0.3f, z});
            }
        std::vector<float> eastDoors;
        for (const Door& d : o.doors) if (s == 0 && d.side == kEast) eastDoors.push_back(lo.z + (float(d.bay) + 0.5f) * kBayWidth);
        // A wall down the middle with a doorway.
        if (o.baysX >= 4) {
            const float x = lo.x + float((o.baysX + 1) / 2) * kBayWidth, gap = mixf(inLo.z + 1.0f, inHi.z - 2.0f, rng.next()), ceiling = next - 0.2f;
            b.box({x - 0.06f, y, inLo.z}, {x + 0.06f, ceiling, gap}, kPlaster, Material::Plain, 1.1f);
            b.box({x - 0.06f, y, gap + 1.05f}, {x + 0.06f, ceiling, inHi.z}, kPlaster, Material::Plain, 1.1f);
            b.box({x - 0.06f, y + 2.15f, gap}, {x + 0.06f, ceiling, gap + 1.05f}, kPlaster, Material::Plain, 1.1f);
            furnish(b, {x + 0.1f, y, inLo.z}, {inHi.x, ceiling, inHi.z}, rng, eastDoors, gap);
        } else {
            furnish(b, {inLo.x + 1.6f, y, inLo.z}, {inHi.x, next - 0.2f, inHi.z}, rng, eastDoors, 1e9f);
        }
    }
}

void parapet(Builder& b, Vec3 lo, Vec3 hi, Color trim, float cell) {
    constexpr float t = 0.3f, h = 0.9f;
    b.box({lo.x, hi.y, lo.z}, {hi.x, hi.y + h, lo.z + t}, trim, Material::Concrete, cell);
    b.box({lo.x, hi.y, hi.z - t}, {hi.x, hi.y + h, hi.z}, trim, Material::Concrete, cell);
    b.box({lo.x, hi.y, lo.z + t}, {lo.x + t, hi.y + h, hi.z - t}, trim, Material::Concrete, cell);
    b.box({hi.x - t, hi.y, lo.z + t}, {hi.x, hi.y + h, hi.z - t}, trim, Material::Concrete, cell);
}

}  // namespace

void addBuilding(Builder& b, Vec3 lo, Vec3 size, Color wall, Random& rng, float cell) {
    const Vec3 hi = lo + size;
    const Anchor whole(b, (lo + hi) * 0.5f);
    const Color roof{0.10f, 0.10f, 0.10f}, trim = shade(wall, 0.7f);
    b.detail = Detail::Far;
    b.box(lo, hi, wall, Material::Facade, roof, Material::Concrete, 14.0f);
    parapet(b, lo, hi, trim, 30.0f);
    b.detail = Detail::Near;
    b.box(lo, hi, wall, Material::Facade, roof, Material::Concrete, cell);
    parapet(b, lo, hi, trim, cell);
    // Roof machinery.
    for (int i = 0; i < 2; ++i) {
        const float x = rng.range(lo.x + 1.5f, hi.x - 4.0f), z = rng.range(lo.z + 1.5f, hi.z - 4.0f);
        b.box({x, hi.y, z}, {x + rng.range(1.2f, 2.4f), hi.y + rng.range(1.0f, 2.2f), z + rng.range(1.2f, 2.4f)},
              {0.35f, 0.36f, 0.36f}, Material::Metal);
    }
    // Door and canopy on the side that faces the main road.
    const bool right = lo.x > 0;
    const float side = right ? lo.x : hi.x, dir = right ? -1.0f : 1.0f;
    const float zc = (lo.z + hi.z) * 0.5f;
    const auto slab = [&](float out0, float out1, float y0, float y1, float halfZ, Color c, Material m) {
        const float a = side + dir * out0, e = side + dir * out1;
        b.box({std::min(a, e), y0, zc - halfZ}, {std::max(a, e), y1, zc + halfZ}, c, m);
    };
    slab(0.0f, 0.06f, 0.14f, 2.45f, 0.85f, {0.07f, 0.09f, 0.10f}, Material::Metal);
    slab(0.0f, 1.30f, 2.70f, 2.85f, 1.50f, trim, Material::Metal);
}

void addOpenBuilding(Builder& b, const OpenBuilding& o, Random& rng) {
    const Vec3 hi = o.lo + Vec3{float(o.baysX) * kBayWidth, float(o.storeys) * kStorey, float(o.baysZ) * kBayWidth};
    const Anchor whole(b, (o.lo + hi) * 0.5f);
    const Color trim = shade(o.wall, 0.7f);
    const auto roof = [&](float cell) {
        if (o.gable) addGable(b, {o.lo.x, hi.y, o.lo.z}, hi, std::min(hi.x - o.lo.x, hi.z - o.lo.z) * 0.32f, o.roof, o.wall);
        else parapet(b, o.lo, hi, trim, cell);
    };
    b.detail = Detail::Far;
    b.box(o.lo, hi, o.wall, Material::Facade, o.roof, Material::Concrete, 14.0f);
    roof(30.0f);
    b.detail = Detail::Near;
    openBuildingNear(b, o, rng);
    roof(2.0f);
}

void addGable(Builder& b, Vec3 lo, Vec3 hi, float rise, Color roof, Color wall) {
    const bool alongX = hi.x - lo.x > hi.z - lo.z;
    const float y = lo.y, over = 0.45f, cell = b.detail == Detail::Far ? 20.0f : 1.6f;
    // Work with "a" along the ridge and "c" across it.
    const float a0 = alongX ? lo.x : lo.z, a1 = alongX ? hi.x : hi.z, c0 = alongX ? lo.z : lo.x, c1 = alongX ? hi.z : hi.x, mid = (c0 + c1) * 0.5f;
    const auto at = [&](float a, float h, float c) { return alongX ? Vec3{a, h, c} : Vec3{c, h, a}; };
    const float drop = rise * over / (mid - c0);  // the eaves hang lower than the walls
    for (float side : {-1.0f, 1.0f}) {
        const float eave = side < 0 ? c0 - over : c1 + over;
        const Vec3 foot = at(a0 - over, y - drop, eave), ridge = at(a0 - over, y + rise, mid), along = at(a1 + over, 0, 0) - at(a0 - over, 0, 0);
        const Vec3 up = normalize(cross(along, ridge - foot)), n = up.y < 0 ? up * -1.0f : up;
        face(b, foot + Vec3{0, 0.08f, 0}, along, ridge - foot, n, roof, Material::Brick, cell);
        face(b, foot, along, ridge - foot, n * -1.0f, shade(roof, 0.8f), Material::Plain, cell * 2);
        face(b, foot, along, {0, 0.08f, 0}, at(0, 0, side), shade(roof, 0.7f), Material::Plain, cell * 2);
        for (float end : {a0 - over, a1 + over})  // barge boards
            face(b, at(end, y - drop, eave), ridge - foot, {0, 0.08f, 0}, at(end < a0 ? -1.0f : 1.0f, 0, 0), shade(roof, 0.7f), Material::Plain, cell * 2);
    }
    for (float end : {a0, a1}) {  // the triangular tops of the end walls
        const Vec3 n = at(end == a0 ? -1.0f : 1.0f, 0, 0);
        const uint32_t i = b.vertex(at(end, y, c0), n, wall, Material::Brick), j = b.vertex(at(end, y, c1), n, wall, Material::Brick), k = b.vertex(at(end, y + rise, mid), n, wall, Material::Brick);
        if (dot(cross(at(0, 0, c1 - c0), at(0, rise, mid - c0)), n) > 0) b.triangle(i, j, k); else b.triangle(i, k, j);
    }
    constexpr int kLayers = 6;  // solid steps standing in for the slope
    for (int i = 0; i < kLayers; ++i) {
        const float k0 = float(i) / kLayers, k1 = float(i + 1) / kLayers, in = (mid - c0) * (k0 + k1) * 0.5f;
        const Vec3 p = at(a0, y + rise * k0, c0 + in), q = at(a1, y + rise * k1, c1 - in);
        b.solid(lowest(p, q), highest(p, q));
        b.occluder(lowest(p, q), highest(p, q) - Vec3{0, 0.15f, 0}, false);
    }
}

void addHall(Builder& b, Vec3 lo, Vec3 size, Color wall, bool shelves, Random& rng, bool openSouth, bool openNorth) {
    const Vec3 hi = lo + size;
    const Anchor whole(b, (lo + hi) * 0.5f);
    const float mid = (lo.x + hi.x) * 0.5f, half = std::min(3.2f, size.x * 0.25f), lintel = std::min(5.0f, size.y - 0.8f);
    const Color roof = shade(wall, 0.6f);
    for (Detail d : {Detail::Near, Detail::Far}) {
        b.detail = d;
        const float cell = d == Detail::Near ? 2.0f : 20.0f, t = 0.25f;
        const auto wallBox = [&](Vec3 p, Vec3 q) { b.box(p, q, wall, Material::Metal, cell); };
        wallBox({lo.x, lo.y, lo.z}, {lo.x + t, hi.y, hi.z});
        wallBox({hi.x - t, lo.y, lo.z}, {hi.x, hi.y, hi.z});
        for (int end = 0; end < 2; ++end) {
            const float z0 = end ? hi.z - t : lo.z, z1 = z0 + t;
            const bool open = end ? openSouth : openNorth;
            if (!open) { wallBox({lo.x + t, lo.y, z0}, {hi.x - t, hi.y, z1}); continue; }
            wallBox({lo.x + t, lo.y, z0}, {mid - half, hi.y, z1});
            wallBox({mid + half, lo.y, z0}, {hi.x - t, hi.y, z1});
            wallBox({mid - half, lo.y + lintel, z0}, {mid + half, hi.y, z1});
        }
        addGable(b, {lo.x, hi.y, lo.z}, hi, size.x * 0.12f, roof, wall);
        if (d == Detail::Far) continue;
        b.box({lo.x + t, hi.y - 0.15f, lo.z + t}, {hi.x - t, hi.y - 0.02f, hi.z - t}, shade(wall, 0.5f), Material::Metal, 3.0f);  // ceiling
        b.quad({lo.x, 0.022f, hi.z}, {size.x, 0, 0}, {0, 0, -size.z}, {0.17f, 0.17f, 0.165f}, Material::Concrete, 1.8f);
        for (float z = lo.z + 5; z < hi.z - 3; z += 6)  // steel frames
            for (float x : {lo.x + 0.4f, hi.x - 0.4f}) b.box({x - 0.12f, 0, z - 0.12f}, {x + 0.12f, hi.y - 0.15f, z + 0.12f}, kSteel, Material::Metal, 3.0f);
        if (!shelves) continue;
        for (float side : {-1.0f, 1.0f}) {
            const float x = side < 0 ? lo.x + 1.4f : hi.x - 2.6f;
            for (float z = lo.z + 3; z + 5 < hi.z - 2; z += 6.5f) {
                for (float y : {0.15f, 1.55f, 2.95f}) {
                    b.box({x, y - 0.05f, z}, {x + 1.2f, y, z + 5}, {0.30f, 0.14f, 0.03f}, Material::Metal, 2.5f);
                    for (float q = z + 0.1f; q + 1.1f < z + 5; q += 1.25f)
                        if (rng.next() < 0.62f) {
                            const float k = rng.range(0.7f, 1.2f);
                            b.box({x + 0.1f, y, q}, {x + 1.1f, y + rng.range(0.5f, 1.1f), q + 1.0f}, {0.24f * k, 0.17f * k, 0.09f * k}, Material::Plain, 1.5f);
                        }
                }
                for (float px : {x, x + 1.12f}) for (float pz : {z, z + 4.92f}) b.box({px, 0, pz}, {px + 0.08f, 3.6f, pz + 0.08f}, {0.05f, 0.09f, 0.20f}, Material::Metal, 4.0f, false);
            }
        }
    }
}

void addTree(Builder& b, float x, float z, float height, uint32_t seed) {
    const Anchor whole(b, {x, 0, z});
    const Color bark{0.07f, 0.05f, 0.035f}, leaf{0.075f, 0.12f, 0.032f};
    const auto grow = [&](int trunkSides) {
        Random rng{seed};
        b.cylinder({x, 0, z}, {x, height * 0.55f, z}, 0.20f, 0.12f, trunkSides, bark, Material::Plain, false);
        const float r = height * 0.24f;
        b.leafBall({x, height * 0.72f, z}, {r * 1.25f, r * 1.05f, r * 1.25f}, leaf, seed);
        for (int i = 0; i < 3; ++i) {
            const float a = rng.range(0, 2 * kPi), d = r * 0.75f;
            b.leafBall({x + std::cos(a) * d, height * rng.range(0.56f, 0.70f), z + std::sin(a) * d},
                       {r * 0.8f, r * 0.7f, r * 0.8f}, leaf, seed * 31u + uint32_t(i));
        }
    };
    b.detail = Detail::Near;
    grow(8);
    b.detail = Detail::Far;
    grow(4);
}

void addStreetLamp(Builder& b, float x, float z, float towardX) {
    const Anchor whole(b, {x, 0, z});
    const float head = x + 1.8f * towardX;
    for (Detail d : {Detail::Near, Detail::Far}) {
        b.detail = d;
        const int sides = d == Detail::Near ? 8 : 3;
        b.cylinder({x, 0.0f, z}, {x, 6.2f, z}, 0.09f, 0.06f, sides, kSteel, Material::Metal, false);
        b.cylinder({x, 6.1f, z}, {head, 6.35f, z}, 0.045f, 0.045f, sides, kSteel, Material::Metal, false);
        b.box({head - 0.3f, 6.28f, z - 0.13f}, {head + 0.3f, 6.42f, z + 0.13f}, kSteel, Material::Metal);
    }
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

void addParkedCar(Builder& b, float x, float z, bool alongX, Color paint) {
    const Anchor whole(b, {x, 0, z});
    static const CarModel model = simpleSedan();
    const Color glass{0.03f, 0.035f, 0.04f}, black{0.025f, 0.025f, 0.027f};
    const Quat turn = yawRotation(alongX ? 1.5708f : 0);
    b.detail = Detail::Near;
    std::vector<Vec3> normals(model.skin.size());
    for (size_t i = 0; i < model.triangles.size(); i += 3) {
        const uint16_t* t = &model.triangles[i];
        const Vec3 n = cross(model.skin[t[1]] - model.skin[t[0]], model.skin[t[2]] - model.skin[t[0]]);
        for (int k = 0; k < 3; ++k) normals[t[k]] = normals[t[k]] + n;
    }
    for (size_t p = 0; p < kCarParts; ++p) {
        const CarPart part = CarPart(p);
        const Color c = part >= CarPart::GlassFront ? glass : part == CarPart::Body ? paint : part == CarPart::HeadlightLeft || part == CarPart::HeadlightRight || part == CarPart::Steel ? Color{0.5f, 0.5f, 0.47f}
                        : part == CarPart::TailLights ? Color{0.30f, 0.02f, 0.02f} : black;
        const Material m = part >= CarPart::GlassFront ? Material::Metal : Material::Plain;
        std::map<uint16_t, uint32_t> placed;
        const auto corner = [&](uint16_t i) {
            const auto found = placed.find(i);
            if (found != placed.end()) return found->second;
            return placed[i] = b.vertex(Vec3{x, 0, z} + rotate(turn, model.skin[i]), rotate(turn, normalize(normals[i])), c, m);
        };
        for (uint32_t i = model.parts[p].first; i < model.parts[p].first + model.parts[p].count; i += 3)
            b.triangle(corner(model.triangles[i]), corner(model.triangles[i + 1]), corner(model.triangles[i + 2]));
    }
    for (const Vec3& w : model.wheels) {
        const Vec3 c = Vec3{x, 0, z} + rotate(turn, w), axle = rotate(turn, {std::copysign(0.10f, w.x), 0, 0});
        b.cylinder(c - axle, c + axle, 0.32f, 0.32f, 12, black, Material::Plain);
        b.cylinder(c + axle, c + axle * 1.1f, 0.18f, 0.17f, 8, {0.30f, 0.31f, 0.32f}, Material::Metal);
    }
    const auto part = [&](float a0, float a1, float y0, float y1, float w, Color c, Material m, bool seen) {
        const Vec3 half = alongX ? Vec3{0, 0, w} : Vec3{w, 0, 0};
        const Vec3 p = (alongX ? Vec3{x + a0, y0, z} : Vec3{x, y0, z + a0}) - half, q = (alongX ? Vec3{x + a1, y1, z} : Vec3{x, y1, z + a1}) + half;
        if (seen) b.box(p, q, c, m, 20.0f, false, false);
        else { b.solid(p, q); b.occluder(p, q, false); }
    };
    part(-2.15f, 2.15f, 0.25f, 0.86f, 0.84f, paint, Material::Plain, false);
    part(-0.60f, 1.10f, 0.86f, 1.38f, 0.60f, paint, Material::Plain, false);
    b.detail = Detail::Far;
    part(-2.1f, 2.1f, 0.3f, 0.85f, 0.84f, paint, Material::Plain, true);
    part(-0.7f, 1.1f, 0.85f, 1.38f, 0.66f, glass, Material::Metal, true);
}

void addContainer(Builder& b, Vec3 lo, bool alongX, Color paint) {
    const Vec3 hi = lo + (alongX ? Vec3{6.1f, 2.6f, 2.45f} : Vec3{2.45f, 2.6f, 6.1f});
    b.box(lo, hi, paint, Material::Metal, 1.6f);
    b.detail = Detail::Near;  // corner posts
    for (float x : {lo.x, hi.x}) for (float z : {lo.z, hi.z}) b.box({x - 0.06f, lo.y, z - 0.06f}, {x + 0.06f, hi.y + 0.02f, z + 0.06f}, shade(paint, 0.6f), Material::Metal, 3.0f, false, false);
    b.detail = Detail::Always;
}

void addFence(Builder& b, Vec3 from, Vec3 to, float height, Color c) {
    const bool alongX = std::fabs(to.x - from.x) > std::fabs(to.z - from.z);
    const Vec3 lo = lowest(from, to), hi = highest(from, to), thin = alongX ? Vec3{0, 0, 0.025f} : Vec3{0.025f, 0, 0};
    const float length = alongX ? hi.x - lo.x : hi.z - lo.z;
    for (float y = 0.3f; y < height; y += 0.45f) b.box(lo + Vec3{0, y - 0.05f, 0} - thin, hi + Vec3{0, y + 0.05f, 0} + thin, c, Material::Plain, 6.0f, false, false);
    const int posts = std::max(1, int(length / 2.5f));
    for (int i = 0; i <= posts; ++i) {
        const Vec3 p = mix(lo, hi, float(i) / float(posts));
        b.box(p - Vec3{0.05f, 0, 0.05f}, p + Vec3{0.05f, height, 0.05f}, c, Material::Plain, 3.0f, false, false);
    }
    b.solid(lo - thin, hi + Vec3{0, height, 0} + thin);
}

}  // namespace vern
