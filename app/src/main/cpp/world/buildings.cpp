#include "buildings.h"

#include "furniture.h"

#include <map>
#include <tuple>

#include "../physics/car_model.h"

namespace vern {
namespace {

constexpr float kWall = 0.22f;          // thickness of outer walls
constexpr Stuff kInside = toned(Skin::Plaster, {0.52f, 0.49f, 0.43f}, Material::Inside);
constexpr Stuff kFloor = stuff(Skin::WoodFloor, 1, {1, 1, 1}, Material::Inside);
constexpr Stuff kTimber = stuff(Skin::WoodFloor, 0.75f, {1, 1, 1}, Material::Inside);

// One outer wall. Positions are given as distance along the wall, height, and
// depth inward from its outer face.
struct WallPlane {
    Vec3 origin, along, in;
    Vec3 at(float u, float y, float d) const { return origin + along * u + Vec3{0, y, 0} + in * d; }
    Vec3 out() const { return in * -1.0f; }
};

// The four walls around a box, in the order of Side.
struct Walls { WallPlane side[4]; };
Walls wallsOf(Vec3 lo, Vec3 hi) {
    return {{{{hi.x, lo.y, lo.z}, {0, 0, 1}, {-1, 0, 0}}, {{lo.x, lo.y, lo.z}, {0, 0, 1}, {1, 0, 0}},
             {{lo.x, lo.y, hi.z}, {1, 0, 0}, {0, 0, -1}}, {{lo.x, lo.y, lo.z}, {1, 0, 0}, {0, 0, 1}}}};
}

void flatPiece(Builder& b, const WallPlane& w, float u0, float u1, float y0, float y1, float depth, const Stuff& s, float cell = 2.8f) {
    if (u1 - u0 < 0.005f || y1 - y0 < 0.005f) return;
    b.face(w.at(u0, y0, depth), w.along * (u1 - u0), {0, y1 - y0, 0}, w.out(), s, cell);
}

// The four inner sides of a hole in a wall.
void reveal(Builder& b, const WallPlane& w, float u0, float u1, float y0, float y1, float d0, float d1, const Stuff& s, bool floor = true) {
    const Vec3 in = w.in * (d1 - d0), up{0, y1 - y0, 0}, along = w.along * (u1 - u0);
    b.face(w.at(u0, y0, d0), in, up, w.along, shade(s, 0.82f), 3);
    b.face(w.at(u1, y0, d0), in, up, w.along * -1.0f, shade(s, 0.82f), 3);
    b.face(w.at(u0, y1, d0), along, in, {0, -1, 0}, shade(s, 0.55f), 3);
    if (floor) b.face(w.at(u0, y0, d0), along, in, {0, 1, 0}, s, 3);
}

// A strip of window frame: its front, and the edges that show. `edges`: 1 toward +u, 2 toward -u, 4 up, 8 down.
void bar(Builder& b, const WallPlane& w, float u0, float u1, float y0, float y1, float front, float back, int edges, const Stuff& s) {
    flatPiece(b, w, u0, u1, y0, y1, front, s, 4);
    const Vec3 in = w.in * (back - front), up{0, y1 - y0, 0}, along = w.along * (u1 - u0);
    if (edges & 1) b.face(w.at(u1, y0, front), in, up, w.along, shade(s, 0.8f), 4);
    if (edges & 2) b.face(w.at(u0, y0, front), in, up, w.along * -1.0f, shade(s, 0.8f), 4);
    if (edges & 4) b.face(w.at(u0, y1, front), along, in, {0, 1, 0}, s, 4);
    if (edges & 8) b.face(w.at(u0, y0, front), along, in, {0, -1, 0}, shade(s, 0.6f), 4);
}

// A pane with a room behind it. `bay` is where the window's bay starts along the wall, `floor` the height of its floor.
void pane(Builder& b, const WallPlane& w, float u0, float u1, float y0, float y1, float depth, float bay, float floor, Color tint = {0.5f, 0.5f, 0.5f}) {
    const Vec3 n = w.out(), a = acrossOf(n);
    const bool same = dot(a, w.along) > 0;
    const float start = dot(b.origin, a) / kBayWidth;
    const float us[4] = {same ? u0 : u1, same ? u1 : u0, same ? u1 : u0, same ? u0 : u1}, ys[4] = {y0, y0, y1, y1};
    uint32_t i[4];
    for (int k = 0; k < 4; ++k) {
        const float along = same ? us[k] - bay : bay + kBayWidth - us[k];  // from the left edge of the bay, as you look at it
        i[k] = b.vertex(w.at(us[k], ys[k], depth), n, {Skin::Plaster, tint, Material::Window}, {along, ys[k] - floor});
        b.mesh.vertices[i[k]].surface[3] = toUnorm(start - std::floor(start));
    }
    b.triangle(i[0], i[1], i[2]);
    b.triangle(i[0], i[2], i[3]);
}

// A window set into a wall: hole, frame, glass, sill.
void window(Builder& b, const WallPlane& w, float bay, float floor, float u0, float u1, float y0, float y1, const Style& s, int panes, bool transom) {
    constexpr float kDeep = 0.17f, kThick = 0.055f, kFront = kDeep - 0.05f;
    reveal(b, w, u0, u1, y0, y1, 0, kDeep, s.wall);
    bar(b, w, u0, u0 + kThick, y0, y1, kFront, kDeep, 1, s.frame);
    bar(b, w, u1 - kThick, u1, y0, y1, kFront, kDeep, 2, s.frame);
    bar(b, w, u0 + kThick, u1 - kThick, y0, y0 + kThick, kFront, kDeep, 4, s.frame);
    bar(b, w, u0 + kThick, u1 - kThick, y1 - kThick, y1, kFront, kDeep, 8, s.frame);
    const float wide = u1 - u0 - 2 * kThick;
    for (int k = 1; k < panes; ++k) {
        const float u = u0 + kThick + wide * float(k) / float(panes);
        bar(b, w, u - 0.03f, u + 0.03f, y0 + kThick, y1 - kThick, kFront, kDeep, 3, s.frame);
    }
    if (transom) bar(b, w, u0 + kThick, u1 - kThick, mixf(y0, y1, 0.68f) - 0.025f, mixf(y0, y1, 0.68f) + 0.025f, kFront, kDeep, 12, s.frame);
    pane(b, w, u0 + kThick, u1 - kThick, y0 + kThick, y1 - kThick, kDeep - 0.005f, bay, floor);
}

void ledge(Builder& b, const WallPlane& w, float u0, float u1, float y0, float y1, float out, const Stuff& s, float cell = 3) {
    const Vec3 p = w.at(u0, y0, -out), q = w.at(u1, y1, 0.02f);
    b.box(lowest(p, q), highest(p, q), s, cell, false, false);
}

// A solid piece of outer wall: the style's skin outside, plaster inside, and its edges where openings show them.
void panel(Builder& b, const WallPlane& w, float u0, float u1, float y0, float y1, const Stuff& wall) {
    if (u1 - u0 < 0.01f) return;
    const Vec3 u = w.along * (u1 - u0), v{0, y1 - y0, 0}, d = w.in * kWall;
    b.face(w.at(u0, y0, 0), u, v, w.out(), wall, 1.5f);
    b.face(w.at(u0, y0, kWall), u, v, w.in, kInside, 1.0f);
    const Stuff edge = shade(wall, 0.9f);
    b.face(w.at(u0, y0, 0), d, v, w.along * -1.0f, edge, 2.0f);
    b.face(w.at(u1, y0, 0), d, v, w.along, edge, 2.0f);
    b.face(w.at(u0, y1, 0), u, d, {0, 1, 0}, edge, 2.0f);
    b.face(w.at(u0, y0, 0), u, d, {0, -1, 0}, edge, 2.0f);
    const Vec3 p = w.at(u0, y0, 0), q = w.at(u1, y1, kWall);
    b.solid(lowest(p, q), highest(p, q));
    b.occluder(lowest(p, q), highest(p, q), false);
}

// A floor with a rectangular hole.
void floorWithHole(Builder& b, Vec3 lo, Vec3 hi, Vec3 holeLo, Vec3 holeHi, const Stuff& top, bool hole) {
    const auto slab = [&](float x0, float z0, float x1, float z1) {
        if (x1 - x0 > 0.02f && z1 - z0 > 0.02f) b.box({x0, lo.y, z0}, {x1, hi.y, z1}, kInside, top, 1.3f);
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
        if (r < 0.35f) b.box({x - 0.5f, lo.y, z}, {x, lo.y + 0.85f, z + 1.4f}, shade(kTimber, rng.range(0.7f, 1.3f)), 0.8f);  // cupboard
        else if (r < 0.60f) {  // sofa
            const Stuff c = toned(Skin::Cloth, {rng.range(0.05f, 0.25f), rng.range(0.05f, 0.20f), rng.range(0.05f, 0.22f)});
            b.box({x - 0.85f, lo.y, z}, {x - 0.2f, lo.y + 0.42f, z + 1.8f}, c, 0.8f);
            b.box({x - 0.2f, lo.y, z}, {x, lo.y + 0.85f, z + 1.8f}, c, 0.8f);
        }
    }
    // Against the inner wall: shelves, and a rug on the floor.
    for (float z = lo.z + 1.0f; z + 1.5f < hi.z; z += 3.1f)
        if (rng.next() < 0.4f && (z > innerDoor + 1.2f || z + 1.3f < innerDoor - 0.1f)) {
            const Stuff c = shade(kTimber, rng.range(0.6f, 1.2f));
            const float h = lo.y + rng.range(1.1f, 2.0f);
            b.box({lo.x, lo.y, z}, {lo.x + 0.32f, h, z + 0.04f}, c, 1.0f);
            b.box({lo.x, lo.y, z + 1.16f}, {lo.x + 0.32f, h, z + 1.2f}, c, 1.0f);
            for (float y = lo.y + 0.05f; y < h; y += 0.42f) {
                b.box({lo.x, y, z + 0.04f}, {lo.x + 0.30f, y + 0.03f, z + 1.16f}, c, 1.2f, true, false);
                for (float q = z + 0.08f; q < z + 1.05f && y + 0.35f < h; q += rng.range(0.05f, 0.16f)) {  // books
                    if (rng.next() < 0.25f) { q += 0.15f; continue; }
                    b.box({lo.x + 0.03f, y + 0.03f, q}, {lo.x + 0.22f, y + rng.range(0.20f, 0.32f), q + 0.04f}, toned(Skin::Cloth, {rng.range(0.04f, 0.3f), rng.range(0.04f, 0.2f), rng.range(0.04f, 0.2f)}), 1.0f, false, false);
                }
            }
            b.solid({lo.x, lo.y, z}, {lo.x + 0.30f, h, z + 1.2f});
        }
    if (const float w = hi.x - lo.x; w > 3 && rng.next() < 0.7f) {
        const Stuff c = toned(Skin::Canvas, {rng.range(0.12f, 0.3f), rng.range(0.05f, 0.12f), rng.range(0.05f, 0.14f)});
        const float z = mixf(lo.z, hi.z, 0.6f);
        b.box({lo.x + w * 0.25f, lo.y, z - 1.1f}, {lo.x + w * 0.75f, lo.y + 0.012f, z + 1.1f}, c, 1.2f, false, false);
    }
    const Vec3 mid{(lo.x + hi.x) * 0.5f, 0, mixf(lo.z, hi.z, 0.25f)};
    if (hi.x - lo.x > 4.0f && rng.next() < 0.7f) addTable(b, {mid.x - 0.2f, lo.y, mid.z - 0.45f}, {mid.x + 1.2f, lo.y + 0.76f, mid.z + 0.45f});
}

void openBuildingNear(Builder& b, const OpenBuilding& o, Random& rng) {
    const Vec3 lo = o.lo, hi = lo + Vec3{float(o.baysX) * kBayWidth, float(o.storeys) * kStorey, float(o.baysZ) * kBayWidth};
    const float ground = lo.y + 0.14f;
    const auto floorOf = [&](int s) { return s == 0 ? ground : lo.y + float(s) * kStorey; };
    const Style& style = o.style;

    // Outer walls, one storey and one side at a time.
    const Walls walls = wallsOf(lo, hi);
    for (int side = 0; side < 4; ++side) {
        const WallPlane& w = walls.side[side];
        const int bays = side < 2 ? o.baysZ : o.baysX;
        const float end = float(bays) * kBayWidth, first = side < 2 ? 0 : kWall, last = side < 2 ? end : end - kWall;
        for (int s = 0; s < o.storeys; ++s) {
            const float y = float(s) * kStorey;
            const auto isDoor = [&](int bay) {
                for (const Door& d : o.doors) if (s == 0 && d.side == side && d.bay == bay) return true;
                return false;
            };
            panel(b, w, first, last, y + 2.5f, y + kStorey, style.wall);  // above the windows
            float from = first, pier = first;
            for (int bay = 0; bay < bays; ++bay) {
                const float u = float(bay) * kBayWidth;
                if (isDoor(bay)) {  // opening down to the floor
                    panel(b, w, from, u + 0.75f, y, y + 1.0f, style.wall);
                    from = u + 2.05f;
                    panel(b, w, pier, u + 0.75f, y + 1.0f, y + 2.5f, style.wall);
                    pier = u + 2.05f;
                    bar(b, w, u + 0.75f, u + 0.82f, y + 0.14f, y + 2.5f, 0.04f, 0.18f, 1, style.frame);
                    bar(b, w, u + 1.98f, u + 2.05f, y + 0.14f, y + 2.5f, 0.04f, 0.18f, 2, style.frame);
                    bar(b, w, u + 0.82f, u + 1.98f, y + 2.43f, y + 2.5f, 0.04f, 0.18f, 8, style.frame);
                    continue;
                }
                panel(b, w, pier, u + 0.70f, y + 1.0f, y + 2.5f, style.wall);
                pier = u + 2.10f;
                // The sill, and what is left of the frame.
                const Vec3 p = w.at(u + 0.62f, y + 0.92f, -0.08f), q = w.at(u + 2.18f, y + 1.0f, kWall + 0.05f);
                b.box(lowest(p, q), highest(p, q), style.trim, 2.0f, false, false);
                constexpr float t = 0.055f, f = 0.10f, k = 0.16f;
                bar(b, w, u + 0.70f, u + 0.70f + t, y + 1, y + 2.5f, f, k, 1, style.frame);
                bar(b, w, u + 2.10f - t, u + 2.10f, y + 1, y + 2.5f, f, k, 2, style.frame);
                bar(b, w, u + 0.70f + t, u + 2.10f - t, y + 2.5f - t, y + 2.5f, f, k, 8, style.frame);
                bar(b, w, u + 0.70f + t, u + 2.10f - t, y + 1, y + 1 + t, f, k, 4, style.frame);
                ledge(b, w, u + 0.55f, u + 2.25f, y + 2.5f, y + 2.68f, 0.03f, style.trim);
            }
            panel(b, w, from, last, y, y + 1.0f, style.wall);
            panel(b, w, pier, last, y + 1.0f, y + 2.5f, style.wall);
        }
    }

    // Floors and stairs.
    const Vec3 inLo = lo + Vec3{kWall, 0, kWall}, inHi = hi - Vec3{kWall, 0, kWall};
    constexpr int kSteps = 16;
    constexpr float kTread = 0.29f, kStairWidth = 1.30f;
    const float stairZ = inLo.z + 1.2f, stairEnd = stairZ + kSteps * kTread;
    const Vec3 holeLo{inLo.x, 0, stairZ + 0.9f}, holeHi{inLo.x + kStairWidth + 0.06f, 0, stairEnd};
    b.box({inLo.x, lo.y, inLo.z}, {inHi.x, ground, inHi.z}, kFloor, 1.1f);
    for (const Door& d : o.doors) {  // the floor carries on through the doorway
        const WallPlane& w = walls.side[d.side];
        const Vec3 p = w.at(float(d.bay) * kBayWidth + 0.75f, 0, -0.02f), q = w.at(float(d.bay) * kBayWidth + 2.05f, 0.14f, kWall);
        b.box(lowest(p, q), highest(p, q), style.trim, 1.0f);
    }
    for (int s = 0; s < o.storeys; ++s) {
        const bool up = o.stairs && (s + 1 < o.storeys || o.roofAccess);
        const float y = floorOf(s), next = lo.y + float(s + 1) * kStorey;
        const bool top = s + 1 == o.storeys;
        floorWithHole(b, {inLo.x, next - 0.2f, inLo.z}, {inHi.x, next, inHi.z}, holeLo, holeHi, top ? o.roof : kFloor, up);
        if (up) {
            const float rise = (next - y) / kSteps;
            for (int k = 0; k < kSteps; ++k) {
                const float z = stairZ + float(k) * kTread, t = y + rise * float(k + 1);
                b.box({inLo.x + 0.02f, std::max(y, t - 0.34f), z}, {inLo.x + kStairWidth, t, z + kTread}, stuff(Skin::WoodFloor, 1.15f), 1.0f);
            }
            // Railings around the opening above.
            const auto rail = [&](Vec3 a, Vec3 c) { b.box(a, c, kSteel, 2.0f, false); };
            rail({holeHi.x, next, holeLo.z}, {holeHi.x + 0.05f, next + 0.95f, holeHi.z});
            rail({holeLo.x, next, holeLo.z - 0.05f}, {holeHi.x + 0.05f, next + 0.95f, holeLo.z});
        }
        for (float x = lo.x + kBayWidth; x < hi.x - 1; x += 2 * kBayWidth)  // ceiling lights
            for (float z = lo.z + kBayWidth * 1.5f; z < hi.z - 1; z += 2 * kBayWidth) {
                if (up && x < holeHi.x + 0.4f && z > holeLo.z - 0.4f && z < holeHi.z + 0.4f) continue;
                b.box({x - 0.35f, next - 0.25f, z - 0.07f}, {x + 0.35f, next - 0.2f, z + 0.07f}, glowing({0.85f, 0.78f, 0.62f}), 2.0f, false, false);
                b.lamps.push_back({x, next - 0.3f, z});
            }
        std::vector<float> eastDoors;
        for (const Door& d : o.doors) if (s == 0 && d.side == kEast) eastDoors.push_back(lo.z + (float(d.bay) + 0.5f) * kBayWidth);
        // A wall down the middle with a doorway.
        if (o.baysX >= 4) {
            const float x = lo.x + float((o.baysX + 1) / 2) * kBayWidth, gap = mixf(inLo.z + 1.0f, inHi.z - 2.0f, rng.next()), ceiling = next - 0.2f;
            b.box({x - 0.06f, y, inLo.z}, {x + 0.06f, ceiling, gap}, kInside, 1.1f);
            b.box({x - 0.06f, y, gap + 1.05f}, {x + 0.06f, ceiling, inHi.z}, kInside, 1.1f);
            b.box({x - 0.06f, y + 2.15f, gap}, {x + 0.06f, ceiling, gap + 1.05f}, kInside, 1.1f);
            for (const float e : {gap, gap + 1.05f - 0.05f}) b.box({x - 0.08f, y, e}, {x + 0.08f, y + 2.15f, e + 0.05f}, kTimber, 2.5f, false, false);
            furnish(b, {x + 0.1f, y, inLo.z}, {inHi.x, ceiling, inHi.z}, rng, eastDoors, gap);
        } else {
            furnish(b, {inLo.x + 1.6f, y, inLo.z}, {inHi.x, next - 0.2f, inHi.z}, rng, eastDoors, 1e9f);
        }
    }
}

void parapet(Builder& b, Vec3 lo, Vec3 hi, const Stuff& wall, const Stuff& trim, float cell) {
    constexpr float t = 0.3f, h = 0.9f;
    const auto run = [&](Vec3 p, Vec3 q) {
        b.box(p, q, wall, trim, cell);
        b.box({p.x - 0.05f, q.y, p.z - 0.05f}, {q.x + 0.05f, q.y + 0.07f, q.z + 0.05f}, trim, cell * 1.5f, false, false);  // the coping
    };
    run({lo.x, hi.y, lo.z}, {hi.x, hi.y + h, lo.z + t});
    run({lo.x, hi.y, hi.z - t}, {hi.x, hi.y + h, hi.z});
    run({lo.x, hi.y, lo.z + t}, {lo.x + t, hi.y + h, hi.z - t});
    run({hi.x - t, hi.y, lo.z + t}, {hi.x, hi.y + h, hi.z - t});
}

// One side of a block, with everything you see when you stand in front of it.
// Glass from floor to floor in a grid of thin metal. The bottom of it is a wall like any other.
void curtainWall(Builder& b, const WallPlane& w, int bays, int storeys, const Style& s, int from) {
    const float end = float(bays) * kBayWidth, top = float(storeys) * kStorey, bottom = float(from) * kStorey;
    flatPiece(b, w, 0, end, bottom, bottom + 0.45f, 0, s.wall, 6);
    for (int k = from; k < storeys; ++k) {
        const float y = float(k) * kStorey;
        for (int bay = 0; bay < bays; ++bay) {
            const float u = float(bay) * kBayWidth;
            pane(b, w, u, u + kBayWidth, y + 0.45f, y + 3.05f, 0.03f, u, y, s.glass);
        }
        flatPiece(b, w, 0, end, y + 3.05f, std::min(y + kStorey + 0.45f, top), 0, s.wall, 6);
        for (float e : {0.45f, 3.05f}) ledge(b, w, 0, end, y + e - 0.025f, y + e + 0.025f, 0.035f, s.frame, 20);
    }
    for (int i = 0; i <= 2 * bays; ++i) {  // upright fins, deeper between the bays
        const float u = std::clamp(float(i) * kBayWidth * 0.5f, 0.03f, end - 0.03f);
        const Vec3 p = w.at(u - 0.028f, bottom, i % 2 ? -0.05f : -0.12f), q = w.at(u + 0.028f, top, 0.03f);
        b.box(lowest(p, q), highest(p, q), s.frame, 40, false, false);
    }
}

void detailedWall(Builder& b, const WallPlane& w, int bays, int storeys, const Style& s, Random& rng, bool street) {
    const float end = float(bays) * kBayWidth, top = float(storeys) * kStorey;
    const bool upright = s.windows == Windows::Upright, office = s.windows == Windows::Glass;
    const int panes = rng.next() < 0.6f || !upright ? 2 : 1, door = street ? rng.pick(bays) : -1;
    const bool transom = rng.next() < 0.5f && upright, shops = street && (rng.next() < 0.75f || office);
    const float half = !upright ? 1.12f : panes == 2 ? 0.70f : 0.56f, sill = upright ? 1.0f : 0.70f, head = upright ? 2.5f : 2.62f;
    const Stuff dark = shade(s.trim, 0.8f);
    if (office) curtainWall(b, w, bays, storeys, s, street ? 1 : 0);
    // From the ground up: plinth, bands, and the piers between the windows.
    for (int k = 0; k < (office ? int(street) : storeys); ++k) {
        const float y = float(k) * kStorey;
        const bool low = k == 0 && street;
        if (!low) {
            flatPiece(b, w, 0, end, y, y + sill, 0, s.wall);
            flatPiece(b, w, 0, end, y + head, y + kStorey, 0, s.wall);
            float pier = 0;
            for (int bay = 0; bay < bays; ++bay) {
                const float u = (float(bay) + 0.5f) * kBayWidth;
                flatPiece(b, w, pier, u - half, y + sill, y + head, 0, s.wall);
                pier = u + half;
                window(b, w, float(bay) * kBayWidth, y, u - half, u + half, y + sill, y + head, s, panes, transom);
                if (upright) {
                    ledge(b, w, u - half - 0.10f, u + half + 0.10f, y + 0.91f, y + 1.0f, 0.09f, s.trim);
                    ledge(b, w, u - half - 0.12f, u + half + 0.12f, y + 2.5f, y + 2.70f, 0.035f, s.trim);
                } else {
                    ledge(b, w, u - half - 0.03f, u + half + 0.03f, y + sill - 0.03f, y + sill, 0.05f, s.frame);
                }
                if (const uint32_t die = uint32_t(bay * 7 + k * 13 + bays * 5) * 2654435761u >> 24; die < 20 && k > 0 && k < 6 && !(s.balconies && (bay * 7 + bays) % 3 == 1))
                    place(b, Gear::AirConditioner, w.at(u + 0.1f, y + 0.42f, -0.20f), {std::atan2(w.out().x, w.out().z), 0.95f, 70, {}, 1, 0.8f});
                if (s.balconies && k > 0 && (bay * 7 + bays) % 3 == 1) {
                    const float out = 1.15f;
                    const Vec3 p = w.at(u - 1.3f, y - 0.16f, -out), q = w.at(u + 1.3f, y, 0);
                    b.box(lowest(p, q), highest(p, q), dark, 2, false, false);
                    const auto fence = [&](float u0, float u1, float d0, float d1) {
                        const Vec3 m = w.at(u0, y, d0), n = w.at(u1, y + 1.0f, d1);
                        b.box(lowest(m, n), highest(m, n), shade(s.trim, 1.05f), 2, false, false);
                    };
                    fence(u - 1.3f, u + 1.3f, -out, -out + 0.07f);
                    fence(u - 1.3f, u - 1.23f, -out + 0.07f, 0);
                    fence(u + 1.23f, u + 1.3f, -out + 0.07f, 0);
                }
            }
            flatPiece(b, w, pier, end, y + sill, y + head, 0, s.wall);
            continue;
        }
        // The ground floor on a street: shop windows, shutters, a door.
        flatPiece(b, w, 0, end, y + 2.75f, y + kStorey, 0, s.trim);
        ledge(b, w, 0, end, kStorey - 0.14f, kStorey, 0.12f, s.trim);
        float pier = 0;
        for (int bay = 0; bay < bays; ++bay) {
            const float at = float(bay) * kBayWidth, u = at + 0.5f * kBayWidth, r = rng.next();
            const bool entrance = bay == door;
            const float h = entrance ? 0.62f : shops ? 1.15f : half, y0 = entrance ? 0.14f : shops ? (r < 0.25f ? 0.16f : 0.34f) : sill, y1 = entrance ? 2.45f : shops ? 2.75f : head;
            flatPiece(b, w, pier, u - h, y, y + 2.75f, 0, shops ? s.trim : s.wall);
            pier = u + h;
            flatPiece(b, w, u - h, u + h, y, y0, 0, shops ? s.trim : s.wall);
            flatPiece(b, w, u - h, u + h, y1, 2.75f, 0, shops ? s.trim : s.wall);
            if (entrance) {
                reveal(b, w, u - h, u + h, y0, y1, 0, 0.32f, s.trim);
                const Stuff leaf = rng.next() < 0.5f ? painted({0.045f, 0.048f, 0.052f}) : painted({rng.range(0.10f, 0.20f), rng.range(0.11f, 0.20f), rng.range(0.12f, 0.22f)});
                flatPiece(b, w, u - h, u + h, y0, 2.15f, 0.32f, leaf, 2);
                for (float e : {-0.48f, 0.04f}) for (float f : {0.30f, 1.25f}) {  // panels on the door
                    const Vec3 p = w.at(u + e, y0 + f, 0.30f), q = w.at(u + e + 0.44f, y0 + f + 0.72f, 0.33f);
                    b.box(lowest(p, q), highest(p, q), shade(leaf, 1.2f), 2, false, false);
                }
                bar(b, w, u - h, u + h, 2.15f, 2.22f, 0.27f, 0.32f, 12, s.frame);
                pane(b, w, u - h, u + h, 2.22f, y1, 0.315f, at, 0);
                const Vec3 p = w.at(u - h - 0.15f, 0, -0.32f), q = w.at(u + h + 0.15f, 0.14f, 0.05f);
                b.box(lowest(p, q), highest(p, q), s.trim, 2, false, false);
                ledge(b, w, u - h - 0.3f, u + h + 0.3f, y1 + 0.05f, y1 + 0.17f, 0.75f, painted({0.10f, 0.11f, 0.11f}));
            } else if (shops && r < 0.25f) {  // let down for the night
                reveal(b, w, u - h, u + h, y0, y1, 0, 0.14f, s.trim);
                flatPiece(b, w, u - h, u + h, y0, y1 - 0.25f, 0.14f, toned(Skin::Shutter, r < 0.15f ? Color{0.30f, 0.30f, 0.28f} : r < 0.3f ? Color{0.16f, 0.20f, 0.24f} : Color{0.24f, 0.13f, 0.09f}), 2);
                ledge(b, w, u - h, u + h, y1 - 0.25f, y1, 0.04f, painted({0.25f, 0.25f, 0.24f}));
            } else {
                window(b, w, at, 0, u - h, u + h, y0, y1, {shops ? s.trim : s.wall, s.trim, shops ? painted({0.07f, 0.075f, 0.08f}) : s.frame, false}, shops ? 2 : panes, shops || transom);
                ledge(b, w, u - h - 0.08f, u + h + 0.08f, y0 - 0.08f, y0, 0.07f, s.trim);
                if (shops && r > 0.62f) {  // an awning
                    const Color cloth[] = {{0.05f, 0.11f, 0.07f}, {0.22f, 0.04f, 0.035f}, {0.06f, 0.08f, 0.16f}, {0.30f, 0.27f, 0.20f}};
                    const Stuff c = toned(Skin::Canvas, cloth[rng.pick(4)]);
                    const Vec3 a = w.at(u - h - 0.1f, 2.80f, 0), d = w.along * (2 * h + 0.2f), e = w.in * -1.05f + Vec3{0, -0.42f, 0};
                    const Vec3 up = normalize(cross(d, e)), n = up.y < 0 ? up * -1.0f : up;
                    b.face(a, d, e, n, c, 1.4f);
                    b.face(a - n * 0.02f, d, e, n * -1.0f, shade(c, 0.6f), 1.4f);
                    b.face(a + e, d, {0, -0.20f, 0}, w.out(), c, 1.4f);
                }
            }
        }
        flatPiece(b, w, pier, end, y, y + 2.75f, 0, shops ? s.trim : s.wall);
        flatPiece(b, w, 0, end, y + 2.75f, y + 2.751f, 0, s.trim);
    }
    if (office) return;
    if (!street) ledge(b, w, 0, end, 0, 0.45f, 0.05f, dark);  // plinth
    if (!upright) { ledge(b, w, -0.06f, end + 0.06f, top - 0.14f, top + 0.02f, 0.08f, s.trim); return; }
    ledge(b, w, -0.18f, end + 0.18f, top - 0.34f, top - 0.10f, 0.20f, s.trim);  // cornice
    ledge(b, w, -0.28f, end + 0.28f, top - 0.10f, top + 0.02f, 0.30f, s.trim);
    // A rainwater pipe near one corner.
    const Vec3 pipe = w.at(0.28f, 0.1f, -0.08f);
    b.cylinder(pipe, pipe + Vec3{0, top - 0.4f, 0}, 0.055f, 0.055f, 6, painted({0.16f, 0.165f, 0.16f}), false);
}

}  // namespace

// What is built these days: clean walls, dark frames, large panes.
Style styleOf(int which) {
    const Stuff dark = painted({0.030f, 0.032f, 0.035f}), pale = painted({0.62f, 0.62f, 0.60f}), bronze = painted({0.060f, 0.048f, 0.038f});
    const Stuff concrete = stuff(Skin::Concrete, 1.0f), metal = toned(Skin::PaintedMetal, {0.16f, 0.17f, 0.18f}, Material::Metal);
    switch (((which % kStyles) + kStyles) % kStyles) {
        case 0: return {stuff(Skin::RedBrick), concrete, dark, false, Windows::Upright};
        case 1: return {stuff(Skin::ConcretePanels), concrete, dark, true, Windows::Wide};
        case 2: return {stuff(Skin::GreyPanels), metal, dark, false, Windows::Wide};
        case 3: return {stuff(Skin::Plaster, 1.0f, {1.0f, 0.985f, 0.95f}), stuff(Skin::Plaster, 0.72f), dark, true, Windows::Wide};
        case 4: return {stuff(Skin::Limestone), stuff(Skin::Limestone, 0.85f), bronze, false, Windows::Wide};
        case 5: return {stuff(Skin::Concrete), stuff(Skin::Concrete, 0.8f), dark, true, Windows::Wide};
        case 6: return {stuff(Skin::WhitePanels), metal, dark, false, Windows::Wide};
        case 7: return {stuff(Skin::WhiteBrick), concrete, dark, false, Windows::Upright};
        case 8: return {stuff(Skin::DarkBrick, 1.25f), metal, dark, true, Windows::Wide};
        default: return {stuff(Skin::Plaster, 0.80f, {0.93f, 1.0f, 1.05f}), stuff(Skin::Plaster, 1.0f), pale, false, Windows::Wide};
    }
}

Style officeOf(int which) {
    constexpr Color tints[] = {{0.17f, 0.25f, 0.33f}, {0.20f, 0.28f, 0.29f}, {0.12f, 0.15f, 0.18f}, {0.26f, 0.32f, 0.36f}};
    const Color g = tints[((which % 4) + 4) % 4];
    Style s;
    s.wall = toned(Skin::Curtain, {g.r * 0.30f, g.g * 0.30f, g.b * 0.30f});
    s.trim = toned(Skin::PaintedMetal, {0.20f, 0.21f, 0.22f}, Material::Metal);
    s.frame = which % 3 == 1 ? painted({0.50f, 0.51f, 0.52f}) : painted({0.045f, 0.048f, 0.052f});
    s.windows = Windows::Glass;
    s.glass = g;
    return s;
}

void addBuilding(Builder& b, Vec3 lo, Vec3 size, const Style& style, Random& rng, int streets) {
    const Vec3 hi = lo + size;
    const Anchor whole(b, (lo + hi) * 0.5f, lo);
    const Stuff roof = stuff(Skin::Roofing);
    const int storeys = int(std::lround(size.y / kStorey)), baysX = int(std::lround(size.x / kBayWidth)), baysZ = int(std::lround(size.z / kBayWidth));
    const WallPlane* side = nullptr;
    const Walls walls = wallsOf(lo, hi);
    // From afar: a box with its windows painted on.
    b.detail = Detail::Beyond;
    Stuff facade = style.wall;
    facade.material = Material::Facade;
    facade.windows = uint8_t(style.windows);
    if (style.windows == Windows::Glass) facade.tint = style.glass;
    b.box(lo, hi, facade, roof, 7.0f, false, false);
    parapet(b, lo, hi, style.wall, style.trim, 30.0f);
    for (int k = 0; k < 4; ++k) {
        side = &walls.side[k];
        const float out = style.windows == Windows::Upright ? 0.28f : 0.08f;
        ledge(b, *side, -out, float(k < 2 ? baysZ : baysX) * kBayWidth + out, size.y - (out > 0.1f ? 0.34f : 0.14f), size.y + 0.02f, out, style.trim, 30);
    }
    // Close by: everything set into the walls and standing out of them.
    b.detail = Detail::Close;
    b.solid(lo, hi);
    b.occluder(lo + Vec3{0.2f, 0, 0.2f}, hi - Vec3{0.2f, 0, 0.2f}, false);  // leaves the window niches free
    for (int k = 0; k < 4; ++k) detailedWall(b, walls.side[k], k < 2 ? baysZ : baysX, storeys, style, rng, streets >> k & 1);
    b.quad({lo.x, hi.y, hi.z}, {size.x, 0, 0}, {0, 0, -size.z}, roof, 2.4f);
    parapet(b, lo, hi, style.wall, style.trim, 2.4f);
    // What stands on the roof shows from afar as well.
    b.detail = Detail::Always;
    for (int i = 0; i < 2; ++i) {
        const float x = rng.range(lo.x + 1.5f, hi.x - 4.0f), z = rng.range(lo.z + 1.5f, hi.z - 4.0f);
        const Vec3 p{x, hi.y, z}, q{x + rng.range(1.2f, 2.4f), hi.y + rng.range(1.0f, 2.2f), z + rng.range(1.2f, 2.4f)};
        if (i == 0) b.box(p, q, toned(Skin::Corrugated, {0.34f, 0.345f, 0.34f}, Material::Metal), painted({0.30f, 0.30f, 0.29f}), 1.5f);
        else {  // the head of the stairs
            b.box(p, {q.x + 0.8f, hi.y + 2.3f, q.z + 0.8f}, style.wall, roof, 1.5f);
            b.box({p.x - 0.1f, hi.y + 2.3f, p.z - 0.1f}, {q.x + 0.9f, hi.y + 2.42f, q.z + 0.9f}, style.trim, 3, false, false);
            b.box({p.x - 0.03f, hi.y, p.z + 0.35f}, {p.x + 0.02f, hi.y + 2.0f, p.z + 1.25f}, painted({0.13f, 0.14f, 0.14f}), 2, false, false);
        }
    }
    const float ax = rng.range(lo.x + 1, hi.x - 1), az = rng.range(lo.z + 1, hi.z - 1);
    b.cylinder({ax, hi.y, az}, {ax, hi.y + rng.range(2.5f, 4.5f), az}, 0.025f, 0.015f, 4, kSteel, false);
}

void addOpenBuilding(Builder& b, const OpenBuilding& o, Random& rng) {
    const Vec3 hi = o.lo + Vec3{float(o.baysX) * kBayWidth, float(o.storeys) * kStorey, float(o.baysZ) * kBayWidth};
    const Anchor whole(b, (o.lo + hi) * 0.5f, o.lo);
    const auto roof = [&](float cell) {
        if (o.gable) addGable(b, {o.lo.x, hi.y, o.lo.z}, hi, std::min(hi.x - o.lo.x, hi.z - o.lo.z) * 0.32f, o.roof, o.style.wall);
        else parapet(b, o.lo, hi, o.style.wall, o.style.trim, cell);
    };
    b.detail = Detail::Far;
    Stuff facade = o.style.wall;
    facade.material = Material::Facade;
    b.box(o.lo, hi, facade, o.roof, 14.0f);
    roof(30.0f);
    b.detail = Detail::Near;
    openBuildingNear(b, o, rng);
    roof(2.0f);
}

void addGable(Builder& b, Vec3 lo, Vec3 hi, float rise, const Stuff& roof, const Stuff& wall) {
    const bool alongX = hi.x - lo.x > hi.z - lo.z;
    const float y = lo.y, over = 0.45f, cell = b.detail == Detail::Far ? 20.0f : 1.6f;
    // Work with "a" along the ridge and "c" across it.
    const float a0 = alongX ? lo.x : lo.z, a1 = alongX ? hi.x : hi.z, c0 = alongX ? lo.z : lo.x, c1 = alongX ? hi.z : hi.x, mid = (c0 + c1) * 0.5f;
    const auto at = [&](float a, float h, float c) { return alongX ? Vec3{a, h, c} : Vec3{c, h, a}; };
    const float drop = rise * over / (mid - c0);  // the eaves hang lower than the walls
    const Stuff board = painted({0.12f, 0.125f, 0.13f});
    for (float side : {-1.0f, 1.0f}) {
        const float eave = side < 0 ? c0 - over : c1 + over;
        const Vec3 foot = at(a0 - over, y - drop, eave), ridge = at(a0 - over, y + rise, mid), along = at(a1 + over, 0, 0) - at(a0 - over, 0, 0);
        const Vec3 up = normalize(cross(along, ridge - foot)), n = up.y < 0 ? up * -1.0f : up;
        b.face(foot + Vec3{0, 0.10f, 0}, along, ridge - foot, n, roof, cell);
        b.face(foot, along, ridge - foot, n * -1.0f, shade(board, 0.8f), cell * 2);
        b.face(foot, along, {0, 0.10f, 0}, at(0, 0, side), board, cell * 2);
        for (float end : {a0 - over, a1 + over})  // barge boards
            b.face(at(end, y - drop, eave), ridge - foot, {0, 0.10f, 0}, at(end < a0 ? -1.0f : 1.0f, 0, 0), board, cell * 2);
        // A gutter along the eaves.
        if (b.detail != Detail::Far) b.cylinder(foot + at(0, 0.02f, side * 0.07f), foot + along + at(0, 0.02f, side * 0.07f), 0.07f, 0.07f, 6, painted({0.20f, 0.20f, 0.19f}), false);
    }
    for (float end : {a0, a1}) {  // the triangular tops of the end walls
        const Vec3 n = at(end == a0 ? -1.0f : 1.0f, 0, 0), p = at(end, y, c0), q = at(end, y, c1), r = at(end, y + rise, mid);
        const uint32_t i = b.vertex(p, n, wall, b.placeOf(p, n, wall.skin)), j = b.vertex(q, n, wall, b.placeOf(q, n, wall.skin)), k = b.vertex(r, n, wall, b.placeOf(r, n, wall.skin));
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

void addHall(Builder& b, Vec3 lo, Vec3 size, const Stuff& wall, bool shelves, Random& rng, bool openSouth, bool openNorth) {
    const Vec3 hi = lo + size;
    const Anchor whole(b, (lo + hi) * 0.5f, lo);
    const float mid = (lo.x + hi.x) * 0.5f, half = std::min(3.2f, size.x * 0.25f), lintel = std::min(5.0f, size.y - 0.8f);
    const Stuff roof{Skin::Corrugated, {wall.tint.r * 0.9f, wall.tint.g * 0.9f, wall.tint.b * 0.9f}, Material::Metal};
    for (Detail d : {Detail::Near, Detail::Far}) {
        b.detail = d;
        const float cell = d == Detail::Near ? 2.0f : 20.0f, t = 0.25f;
        const auto wallBox = [&](Vec3 p, Vec3 q) { b.box(p, q, wall, cell); };
        wallBox({lo.x, lo.y, lo.z}, {lo.x + t, hi.y, hi.z});
        wallBox({hi.x - t, lo.y, lo.z}, {hi.x, hi.y, hi.z});
        for (int end = 0; end < 2; ++end) {
            const float z0 = end ? hi.z - t : lo.z, z1 = z0 + t;
            const bool open = end ? openSouth : openNorth;
            if (!open) { wallBox({lo.x + t, lo.y, z0}, {hi.x - t, hi.y, z1}); continue; }
            wallBox({lo.x + t, lo.y, z0}, {mid - half, hi.y, z1});
            wallBox({mid + half, lo.y, z0}, {hi.x - t, hi.y, z1});
            wallBox({mid - half, lo.y + lintel, z0}, {mid + half, hi.y, z1});
            for (float e : {mid - half - 0.18f, mid + half}) b.box({e, lo.y, z0 - 0.08f}, {e + 0.18f, lo.y + lintel + 0.18f, z1 + 0.08f}, painted({0.34f, 0.25f, 0.05f}), 4, false, false);
            b.box({mid - half, lo.y + lintel, z0 - 0.08f}, {mid + half, lo.y + lintel + 0.18f, z1 + 0.08f}, painted({0.34f, 0.25f, 0.05f}), 4, false, false);
        }
        b.box({lo.x - 0.06f, lo.y, lo.z + 0.3f}, {lo.x + 0.01f, lo.y + 1.0f, hi.z - 0.3f}, stuff(Skin::Concrete, 0.9f), cell * 2, false, false);  // the footing
        b.box({hi.x - 0.01f, lo.y, lo.z + 0.3f}, {hi.x + 0.06f, lo.y + 1.0f, hi.z - 0.3f}, stuff(Skin::Concrete, 0.9f), cell * 2, false, false);
        addGable(b, {lo.x, hi.y, lo.z}, hi, size.x * 0.12f, roof, wall);
        if (d == Detail::Far) continue;
        b.box({lo.x + t, hi.y - 0.15f, lo.z + t}, {hi.x - t, hi.y - 0.02f, hi.z - t}, shade(wall, 0.6f), 3.0f);  // ceiling
        b.quad({lo.x, 0.022f, hi.z}, {size.x, 0, 0}, {0, 0, -size.z}, stuff(Skin::Apron, 0.85f), 1.8f);
        for (float z = lo.z + 5; z < hi.z - 3; z += 6) {  // steel frames, and lights between them
            for (float x : {lo.x + 0.4f, hi.x - 0.4f}) b.box({x - 0.12f, 0, z - 0.12f}, {x + 0.12f, hi.y - 0.15f, z + 0.12f}, toned(Skin::PaintedMetal, {0.30f, 0.31f, 0.32f}, Material::Metal), 3.0f);
            b.box({lo.x + 0.5f, hi.y - 0.5f, z - 0.08f}, {hi.x - 0.5f, hi.y - 0.15f, z + 0.08f}, toned(Skin::PaintedMetal, {0.30f, 0.31f, 0.32f}, Material::Metal), 4.0f, false, false);
        }
        if (!shelves) continue;
        for (float side : {-1.0f, 1.0f}) {
            const float x = side < 0 ? lo.x + 1.4f : hi.x - 2.6f;
            for (float z = lo.z + 3; z + 5 < hi.z - 2; z += 6.5f) {
                for (float y : {0.15f, 1.55f, 2.95f}) {
                    b.box({x, y - 0.05f, z}, {x + 1.2f, y, z + 5}, painted({0.40f, 0.17f, 0.03f}), 2.5f);
                    for (float q = z + 0.1f; q + 1.1f < z + 5; q += 1.25f)
                        if (rng.next() < 0.62f) b.box({x + 0.1f, y, q}, {x + 1.1f, y + rng.range(0.5f, 1.1f), q + 1.0f}, rng.next() < 0.5f ? toned(Skin::Cloth, {0.34f, 0.25f, 0.15f}) : toned(Skin::PaintedMetal, {0.10f, 0.12f, 0.14f}), 1.5f);
                }
                for (float px : {x, x + 1.12f}) for (float pz : {z, z + 4.92f}) b.box({px, 0, pz}, {px + 0.08f, 3.6f, pz + 0.08f}, painted({0.04f, 0.09f, 0.22f}), 4.0f, false);
            }
        }
    }
}

void addStreetLamp(Builder& b, float x, float z, float towardX) {
    const Anchor whole(b, {x, 0, z}, {x, 0, z});
    const float head = x + 1.8f * towardX;
    const Stuff pole = toned(Skin::PaintedMetal, {0.20f, 0.21f, 0.21f}, Material::Metal);
    for (Detail d : {Detail::Near, Detail::Far}) {
        b.detail = d;
        const int sides = d == Detail::Near ? 10 : 4;
        b.cylinder({x, 0.0f, z}, {x, 0.9f, z}, 0.12f, 0.105f, sides, pole, false);
        b.cylinder({x, 0.9f, z}, {x, 6.0f, z}, 0.085f, 0.055f, sides, pole, false);
        // The arm bends over the road.
        Vec3 from{x, 6.0f, z};
        for (int k = 1; k <= (d == Detail::Near ? 5 : 1); ++k) {
            const float t = float(k) / (d == Detail::Near ? 5.0f : 1.0f);
            const Vec3 to{mixf(x, head - 0.35f * towardX, t), 6.0f + 0.42f * std::sin(t * 1.5f), z};
            b.cylinder(from, to, 0.05f, 0.045f, sides, pole, false);
            from = to;
        }
        b.box({head - 0.42f, 6.36f, z - 0.14f}, {head + 0.42f, 6.46f, z + 0.14f}, pole, 2, false, false);
        b.box({head - 0.30f, 6.325f, z - 0.10f}, {head + 0.34f, 6.362f, z + 0.10f}, glowing({0.85f, 0.80f, 0.68f}, Material::Lamp), 2.0f, false, false);
        if (d == Detail::Near) b.box({x - 0.07f, 0.9f, z - 0.13f}, {x + 0.07f, 1.25f, z - 0.05f}, painted({0.24f, 0.24f, 0.23f}), 2, false, false);
    }
    b.streetLamps.push_back({head, 6.2f, z});
}

// Concrete road barrier, running along X or Z.
void addBarrier(Builder& b, float x, float z, bool alongX) {
    const auto at = [&](float along, float h, float out) { return alongX ? Vec3{x + along, h, z + out} : Vec3{x + out, h, z + along}; };
    for (float k : {-0.77f, 0.77f})  // two together; one stands the other way round, so that they do not look the same
        b.mesh.furniture.push_back({uint8_t(Gear::RoadBarrier), at(k, -0.01f, 0), (alongX ? 0.0f : kPi * 0.5f) + (k > 0 ? kPi : 0.0f), 1.06f, 1, 0.95f, 0, 160});
    for (const auto& [half, y0, y1] : {std::tuple{0.30f, 0.0f, 0.18f}, std::tuple{0.20f, 0.18f, 0.42f}, std::tuple{0.11f, 0.42f, 0.95f}}) {
        const Vec3 p = at(-1.5f, y0, -half), q = at(1.5f, y1, half);
        b.solid(lowest(p, q), highest(p, q));
        b.occluder(lowest(p, q), highest(p, q), false);
    }
}

// A wall ladder that leads to a roof. `z` is the wall's face; rungs stick out toward +Z.
void addLadder(Builder& b, float x, float z, float top) {
    constexpr float kOut = 0.16f, kHalf = 0.24f;
    for (int s = -1; s <= 1; s += 2)
        b.box({x + s * kHalf - 0.02f, 0.0f, z + kOut - 0.03f}, {x + s * kHalf + 0.02f, top, z + kOut + 0.03f}, kSteel, 1.5f, true, false);
    for (float y = 0.3f; y < top - 0.05f; y += 0.3f)
        b.cylinder({x - kHalf, y, z + kOut}, {x + kHalf, y, z + kOut}, 0.014f, 0.014f, 6, toned(Skin::PaintedMetal, {0.30f, 0.30f, 0.29f}, Material::Metal), false);
    b.mesh.solids.push_back({{x - kHalf, 0.0f, z}, {x + kHalf, top, z + kOut + 0.03f}, true});
}

// Folding table that holds the loose objects near the starting point.
void addTable(Builder& b, Vec3 lo, Vec3 hi) {
    b.box({lo.x, hi.y - 0.035f, lo.z}, hi, stuff(Skin::Planks, 1.5f), 0.3f);
    b.box({lo.x + 0.05f, hi.y - 0.09f, lo.z + 0.05f}, {hi.x - 0.05f, hi.y - 0.035f, hi.z - 0.05f}, stuff(Skin::Planks, 1.0f), 1.0f, false, false);
    for (int i = 0; i < 4; ++i) {
        const float x = i & 1 ? hi.x - 0.06f : lo.x + 0.06f, z = i & 2 ? hi.z - 0.06f : lo.z + 0.06f;
        b.cylinder({x, lo.y, z}, {x, hi.y - 0.045f, z}, 0.018f, 0.018f, 8, kSteel, false);
    }
}

void addParkedCar(Builder& b, float x, float z, bool alongX, Color paint) {
    const Anchor whole(b, {x, 0, z}, {x, 0, z});
    static const CarModel model = simpleSedan();
    const Stuff glass{Skin::Plaster, {0.03f, 0.035f, 0.04f}, Material::Metal}, black = toned(Skin::Leather, {0.028f, 0.028f, 0.03f}), body = toned(Skin::PaintedMetal, paint);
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
        const Stuff s = part >= CarPart::GlassFront ? glass : part == CarPart::Body ? body : part == CarPart::HeadlightLeft || part == CarPart::HeadlightRight || part == CarPart::Steel ? painted({0.5f, 0.5f, 0.47f})
                        : part == CarPart::TailLights ? painted({0.30f, 0.02f, 0.02f}) : black;
        std::map<uint16_t, uint32_t> placed;
        const auto corner = [&](uint16_t i) {
            const auto found = placed.find(i);
            if (found != placed.end()) return found->second;
            const Vec3 at = model.skin[i];
            return placed[i] = b.vertex(Vec3{x, 0, z} + rotate(turn, at), rotate(turn, normalize(normals[i])), s, {at.z * 0.7f, (at.y + at.x) * 0.7f});
        };
        for (uint32_t i = model.parts[p].first; i < model.parts[p].first + model.parts[p].count; i += 3)
            b.triangle(corner(model.triangles[i]), corner(model.triangles[i + 1]), corner(model.triangles[i + 2]));
    }
    for (const Vec3& w : model.wheels) {
        const Vec3 c = Vec3{x, 0, z} + rotate(turn, w), axle = rotate(turn, {std::copysign(0.10f, w.x), 0, 0});
        b.cylinder(c - axle, c + axle, 0.32f, 0.32f, 16, black);
        b.cylinder(c + axle, c + axle * 1.1f, 0.20f, 0.19f, 12, painted({0.30f, 0.31f, 0.32f}));
    }
    const auto part = [&](float a0, float a1, float y0, float y1, float w, const Stuff& s, bool seen) {
        const Vec3 half = alongX ? Vec3{0, 0, w} : Vec3{w, 0, 0};
        const Vec3 p = (alongX ? Vec3{x + a0, y0, z} : Vec3{x, y0, z + a0}) - half, q = (alongX ? Vec3{x + a1, y1, z} : Vec3{x, y1, z + a1}) + half;
        if (seen) b.box(p, q, s, 20.0f, false, false);
        else { b.solid(p, q); b.occluder(p, q, false); }
    };
    part(-2.15f, 2.15f, 0.25f, 0.86f, 0.84f, body, false);
    part(-0.60f, 1.10f, 0.86f, 1.38f, 0.60f, body, false);
    b.detail = Detail::Far;
    part(-2.1f, 2.1f, 0.3f, 0.85f, 0.84f, body, true);
    part(-0.7f, 1.1f, 0.85f, 1.38f, 0.66f, glass, true);
}

void addContainer(Builder& b, Vec3 lo, bool alongX, Color paint) {
    const Vec3 hi = lo + (alongX ? Vec3{6.1f, 2.6f, 2.45f} : Vec3{2.45f, 2.6f, 6.1f});
    const Vec3 was = b.origin;
    b.origin = lo;
    const Stuff side = toned(Skin::Container, paint), edge = painted({paint.r * 0.8f, paint.g * 0.8f, paint.b * 0.8f});
    b.box(lo, hi, side, 1.6f);
    b.detail = Detail::Near;  // frame, and the doors at one end
    const float t = 0.07f;
    for (float x : {lo.x, hi.x}) for (float z : {lo.z, hi.z}) b.box({x - t, lo.y, z - t}, {x + t, hi.y + 0.02f, z + t}, edge, 3.0f, false, false);
    for (float y : {lo.y + 0.06f, hi.y - 0.06f}) {
        for (float z : {lo.z, hi.z}) b.box({lo.x, y - 0.06f, z - 0.03f}, {hi.x, y + 0.06f, z + 0.03f}, edge, 4.0f, false, false);
        for (float x : {lo.x, hi.x}) b.box({x - 0.03f, y - 0.06f, lo.z}, {x + 0.03f, y + 0.06f, hi.z}, edge, 4.0f, false, false);
    }
    for (float k : {0.16f, 0.38f, 0.62f, 0.84f}) {
        const Vec3 p = alongX ? Vec3{hi.x + 0.05f, lo.y + 0.1f, mixf(lo.z, hi.z, k)} : Vec3{mixf(lo.x, hi.x, k), lo.y + 0.1f, hi.z + 0.05f};
        b.cylinder(p, p + Vec3{0, 2.4f, 0}, 0.02f, 0.02f, 6, painted({0.30f, 0.30f, 0.29f}), false);
    }
    b.detail = Detail::Always;
    b.origin = was;
}

void addFence(Builder& b, Vec3 from, Vec3 to, float height, const Stuff& s) {
    const bool alongX = std::fabs(to.x - from.x) > std::fabs(to.z - from.z);
    const Vec3 lo = lowest(from, to), hi = highest(from, to), thin = alongX ? Vec3{0, 0, 0.025f} : Vec3{0.025f, 0, 0};
    const float length = alongX ? hi.x - lo.x : hi.z - lo.z;
    for (float y = 0.3f; y < height; y += 0.45f) b.box(lo + Vec3{0, y - 0.05f, 0} - thin, hi + Vec3{0, y + 0.05f, 0} + thin, s, 6.0f, false, false);
    const int posts = std::max(1, int(length / 2.5f));
    for (int i = 0; i <= posts; ++i) {
        const Vec3 p = mix(lo, hi, float(i) / float(posts));
        b.box(p - Vec3{0.05f, 0, 0.05f}, p + Vec3{0.05f, height, 0.05f}, s, 3.0f, false, false);
    }
    b.solid(lo - thin, hi + Vec3{0, height, 0} + thin);
}

// One bag: a pillow that sags over what it lies on.
static void sandbag(Builder& b, Vec3 middle, Vec3 half, bool alongX, float turn, const Stuff& s) {
    const int around = b.detail == Detail::Far ? 5 : 10, along = b.detail == Detail::Far ? 2 : 6;
    const float c = std::cos(turn), e = std::sin(turn);
    const uint32_t base = uint32_t(b.mesh.vertices.size());
    for (int j = 0; j <= along; ++j)
        for (int i = 0; i <= around; ++i) {
            const float v = -1 + 2 * float(j) / float(along), a = 2 * kPi * float(i) / float(around);
            const float fat = std::pow(std::max(0.0f, 1 - std::pow(std::fabs(v), 3.2f)), 0.42f) * 0.94f + 0.06f;
            const float cy = std::copysign(std::pow(std::fabs(std::sin(a)), 0.72f), std::sin(a)), cz = std::copysign(std::pow(std::fabs(std::cos(a)), 0.80f), std::cos(a));
            const Vec3 p{v * half.x * (1 - 0.06f * std::fabs(cy)), cy * half.y * fat, cz * half.z * (0.82f + 0.18f * fat)};
            Vec3 n = normalize(Vec3{std::copysign(std::pow(std::fabs(v), 5.0f), v) * 1.4f, std::sin(a) * 1.4f, std::cos(a)});
            const auto world = [&](Vec3 q) { const Vec3 r{q.x * c - q.z * e, q.y, q.x * e + q.z * c}; return alongX ? r : Vec3{r.z, r.y, -r.x}; };
            b.vertex(middle + world(p), world(n), s, {v * half.x / kSkinSize[int(s.skin)], float(i) / float(around) * 3});
        }
    for (int j = 0; j < along; ++j)
        for (int i = 0; i < around; ++i) {
            const uint32_t p = base + uint32_t(j * (around + 1) + i), q = p + uint32_t(around) + 1;
            b.triangle(p, q, q + 1);
            b.triangle(p, q + 1, p + 1);
        }
}

void addSandbags(Builder& b, Vec3 from, bool alongX, int count, int rows, Random& rng) {
    const Anchor whole(b, from);
    const Random same = rng;
    for (Detail d : {Detail::Near, Detail::Far}) {
        b.detail = d;
        rng = same;
        for (int row = 0; row < rows; ++row)
            for (int i = 0; i < count - (row & 1); ++i) {
                const float a = 0.56f * (float(i) + 0.5f + (row & 1 ? 0.5f : 0.0f)) + rng.range(-0.02f, 0.02f), y = 0.075f + 0.142f * float(row), k = rng.range(0.85f, 1.15f), turn = rng.range(-0.06f, 0.06f);
                sandbag(b, from + (alongX ? Vec3{a, y, 0.17f} : Vec3{0.17f, y, a}), {0.30f, 0.088f, 0.175f}, alongX, turn, stuff(Skin::Burlap, k));
            }
    }
    const float length = 0.56f * float(count), high = 0.142f * float(rows) + 0.02f;
    const Vec3 hi = from + (alongX ? Vec3{length, high, 0.34f} : Vec3{0.34f, high, length});
    b.detail = Detail::Near;
    b.solid(from, hi);
    b.occluder(from, hi, false);
}

}  // namespace vern
