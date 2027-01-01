#include "city.h"

#include "buildings.h"
#include "terrain.h"
#include "../game/match_spec.h"

namespace vern {
namespace {

constexpr Color kTowerWalls[] = {{0.32f, 0.27f, 0.21f}, {0.23f, 0.235f, 0.24f}, {0.27f, 0.105f, 0.07f}, {0.36f, 0.34f, 0.30f},
                                 {0.19f, 0.085f, 0.06f}, {0.155f, 0.17f, 0.19f}, {0.30f, 0.20f, 0.13f}, {0.20f, 0.22f, 0.21f}};
constexpr Color kCars[] = {{0.35f, 0.36f, 0.37f}, {0.03f, 0.03f, 0.035f}, {0.28f, 0.03f, 0.025f}, {0.04f, 0.08f, 0.20f},
                           {0.45f, 0.44f, 0.41f}, {0.10f, 0.14f, 0.11f}, {0.30f, 0.22f, 0.05f}};
constexpr Color kOlive{0.115f, 0.125f, 0.075f};

void tree(Builder& b, Random& rng, float x, float z, float lo = 6, float hi = 10) { addTree(b, x, z, rng.range(lo, hi), rng.state); }

}  // namespace

void addHelipad(Builder& b, Vec3 pad) {
    for (int k = 0; k < 40; ++k) {
        const float a = 2 * kPi * float(k) / 40, e = 2 * kPi * float(k + 1) / 40;
        const auto at = [&](float angle, float r) { return pad + Vec3{std::cos(angle) * r, 0.022f, std::sin(angle) * r}; };
        const uint32_t i = b.vertex(at(a, 10.5f), {0, 1, 0}, kPaint, Material::Asphalt), j = b.vertex(at(e, 10.5f), {0, 1, 0}, kPaint, Material::Asphalt);
        const uint32_t m = b.vertex(at(e, 10.0f), {0, 1, 0}, kPaint, Material::Asphalt), n = b.vertex(at(a, 10.0f), {0, 1, 0}, kPaint, Material::Asphalt);
        b.triangle(i, n, m);
        b.triangle(i, m, j);
    }
    for (float side : {-1.0f, 1.0f}) b.quad({pad.x + side * 2.4f - 0.45f, 0.022f, pad.z + 4}, {0.9f, 0, 0}, {0, 0, -8}, kPaint, Material::Asphalt, 2);
    b.quad({pad.x - 1.95f, 0.022f, pad.z + 0.45f}, {3.9f, 0, 0}, {0, 0, -0.9f}, kPaint, Material::Asphalt, 2);
}

// A flagpole, a painted ring, and something to hide behind on every side. The
// lanes stay open for cars.
void addStrongpoints(Builder& b) {
    for (const Strongpoint& p : kStrongpoints) {
        b.cylinder(p.flag, p.flag + Vec3{0, 6.4f, 0}, 0.055f, 0.045f, 8, kSteel, Material::Metal);
        b.box(p.flag - Vec3{0.35f, 0, 0.35f}, p.flag + Vec3{0.35f, 0.25f, 0.35f}, kPavement, Material::Concrete);
        for (int k = 0; k < 48; k += 2) {  // dashes round the edge
            const float a = 2 * kPi * float(k) / 48, e = 2 * kPi * float(k + 1) / 48;
            const auto at = [&](float angle, float r) { const Vec3 v = p.middle + Vec3{std::cos(angle) * r, 0, std::sin(angle) * r}; return Vec3{v.x, std::fabs(v.x) > 4.5f && std::fabs(v.z - p.middle.z) > 4.5f ? 0.152f : 0.014f, v.z}; };
            const uint32_t i = b.vertex(at(a, kPointRadius), {0, 1, 0}, kPaint, Material::Asphalt), j = b.vertex(at(e, kPointRadius), {0, 1, 0}, kPaint, Material::Asphalt);
            const uint32_t m = b.vertex(at(e, kPointRadius - 0.25f), {0, 1, 0}, kPaint, Material::Asphalt), n = b.vertex(at(a, kPointRadius - 0.25f), {0, 1, 0}, kPaint, Material::Asphalt);
            b.triangle(i, n, m);
            b.triangle(i, m, j);
        }
        for (float s : {-1.0f, 1.0f}) {
            addBarrier(b, p.middle.x + s * 3.5f, p.middle.z - s * 6.6f, true);
            addBarrier(b, p.middle.x - s * 7.2f, p.middle.z + s * 3.4f, false);
            b.box(p.middle + Vec3{s * 5.4f - 0.9f, 0, s * 5.6f - 0.45f}, p.middle + Vec3{s * 5.4f + 0.9f, 1.05f, s * 5.6f + 0.45f}, {0.16f, 0.14f, 0.10f}, Material::Plain);  // sandbags
        }
    }
}

// ---------------------------------------------------------------- downtown

void addDowntown(Builder& b) {
    Random rng{501};
    const struct { float z0, z1; } rows[] = {{-126.5f, -46.5f}, {-216.5f, -135.5f}, {-321.5f, -225.5f}};
    for (int row = 0; row < 3; ++row) {
        const float z0 = rows[row].z0, z1 = rows[row].z1;
        for (float side : {-1.0f, 1.0f}) {
            const auto mirror = [&](float x0, float x1) { return side > 0 ? std::pair{x0, x1} : std::pair{-x1, -x0}; };
            // Each block is one paved slab; the starting street already has its own pavement.
            const float front = row == 0 ? 8.0f : 4.5f;
            const auto [p0, p1] = mirror(front, 85.5f);
            b.box({p0, 0, z0}, {p1, 0.14f, z1}, kPavement, Material::Concrete, kPavement, Material::Concrete, 3.2f, false);
            if (row == 0) {
                const auto [q0, q1] = mirror(4.5f, 8.0f);
                b.box({q0, 0, z0}, {q1, 0.14f, -70}, kPavement, Material::Concrete, kPavement, Material::Concrete, 2.0f, false);
            }
            const auto lot = [&](float inner, bool fromStreet, float z, int deep, bool open) {
                const int wide = 5 + int(rng.next() * 3);
                const float w = float(wide) * kBayWidth;
                const auto [x0, x1] = fromStreet ? mirror(inner, inner + w) : mirror(inner - w, inner);
                const Color wall = kTowerWalls[size_t(rng.next() * 7.99f)];
                const float centre = 1.0f - std::fabs(z + 190.0f) / 160.0f;  // tallest around the second row
                const int storeys = open ? 3 + int(rng.next() * 2) : std::max(4, int(rng.range(5, 9) + centre * rng.range(2, 10)));
                if (open) {
                    OpenBuilding o;
                    o.lo = {x0, 0, z};
                    o.baysX = wide; o.baysZ = deep; o.storeys = storeys;
                    o.wall = wall;
                    o.roofAccess = true;
                    const bool streetIsEast = (side > 0) != fromStreet;
                    o.doors = {{streetIsEast ? kEast : kWest, deep / 2}, {streetIsEast ? kWest : kEast, deep - 2}, {kSouth, wide - 2}};
                    addOpenBuilding(b, o, rng);
                } else {
                    addBuilding(b, {x0, 0, z}, {x1 - x0, float(storeys) * kStorey, float(deep) * kBayWidth}, wall, rng);
                }
            };
            for (bool fromStreet : {true, false}) {
                float z = z0 + 3.5f;
                int n = 0;
                const float end = row == 0 && fromStreet ? -71.0f : z1 - 3.0f;
                for (;;) {
                    const int deep = 5 + int(rng.next() * 3);
                    if (z + float(deep) * kBayWidth > end) break;
                    lot(fromStreet ? 8.0f : 82.0f, fromStreet, z, deep, n == (fromStreet ? 1 : 2) && (fromStreet || side > 0));
                    z += float(deep) * kBayWidth + rng.range(2.5f, 5.0f);
                    ++n;
                }
            }
            // The middle of the block: trees and parked cars.
            for (float z = z0 + 8; z < z1 - 8; z += 9) {
                if (row == 0 && z > -76) break;
                if (rng.next() < 0.7f) tree(b, rng, side * rng.range(36, 54), z);
                if (rng.next() < 0.6f) addParkedCar(b, side * 33.0f, z + 3, true, kCars[size_t(rng.next() * 6.99f)]);
            }
            // Street lamps and kerbside cars along Main Street and the avenues.
            for (float z = z1 - 8; z > z0 + 4; z -= 27) {
                if (row > 0 || z < -72) addStreetLamp(b, side * 5.1f, z, -side);
                addStreetLamp(b, side * 84.9f, z - 12, side);
            }
            if (row > 0)
                for (float z = z0 + 12; z < z1 - 10; z += 7.5f)
                    if (rng.next() < 0.35f) addParkedCar(b, side * 84.4f, z, false, kCars[size_t(rng.next() * 6.99f)]);
            // Outer blocks: lower buildings with space around them.
            const auto [o0, o1] = mirror(94.5f, 158.0f);
            b.box({o0, 0, z0}, {o1, 0.14f, z1 - (row == 0 ? 2.0f : 0.0f)}, kPavement, Material::Concrete, kPavement, Material::Concrete, 4.5f, false);
            for (float x = 99; x < 140; x += 29)
                for (float z = z0 + 6; z + 22 < z1 - 6; z += 31) {
                    const int wide = 6 + int(rng.next() * 2), deep = 6 + int(rng.next() * 2), storeys = 3 + int(rng.next() * 5);
                    const auto [x0, x1] = mirror(x, x + float(wide) * kBayWidth);
                    addBuilding(b, {x0, 0, z}, {x1 - x0, float(storeys) * kStorey, float(deep) * kBayWidth}, kTowerWalls[size_t(rng.next() * 7.99f)], rng);
                }
        }
    }
    // Skyline beyond the streets: cheap boxes that fade into the haze.
    for (int i = 0; i < 44; ++i) {
        const float x = rng.range(-210, 190), z = rng.range(-440, -350);
        const float w = kBayWidth * std::floor(rng.range(5, 10)), d = kBayWidth * std::floor(rng.range(5, 8));
        const float h = kStorey * std::floor(rng.range(5, 22));
        b.box({x, 0, z - d}, {x + w, h, z}, kTowerWalls[i % 8], Material::Facade, {0.1f, 0.1f, 0.1f}, Material::Concrete, 50.0f);
    }
}

// ----------------------------------------------------------------- suburbs

void addSuburbs(Builder& b) {
    Random rng{77001};
    const Color walls[] = {{0.42f, 0.40f, 0.35f}, {0.34f, 0.36f, 0.34f}, {0.40f, 0.33f, 0.24f}, {0.26f, 0.12f, 0.08f}, {0.30f, 0.34f, 0.38f}};
    const Color roofs[] = {{0.10f, 0.095f, 0.09f}, {0.17f, 0.07f, 0.045f}, {0.13f, 0.10f, 0.075f}};
    const float lots[] = {-27, -6, 15, 36, 72, 93, 110};
    for (int i = 0; i < 14; ++i) {
        const bool west = i & 1;
        const float z = lots[i / 2];
        if (i / 2 == 6 && west) continue;
        OpenBuilding o;
        o.baysX = 4; o.baysZ = i % 3 == 0 ? 4 : 3; o.storeys = i % 4 == 3 ? 1 : 2;
        o.lo = {west ? -87.0f : -54.5f, 0, z - float(o.baysZ) * kBayWidth * 0.5f};
        o.wall = walls[size_t(rng.next() * 4.99f)];
        o.roof = roofs[size_t(rng.next() * 2.99f)];
        o.gable = true;
        o.doors = {{west ? kEast : kWest, 1}, {west ? kWest : kEast, 2}};
        addOpenBuilding(b, o, rng);
        // Path, garden fence, tree and a car on the drive.
        const float gate = west ? -69.0f : -61.0f, door = west ? -87.0f + 4 * kBayWidth : -54.5f;
        const float path = o.lo.z + 1.5f * kBayWidth;
        b.quad({std::min(gate, door), 0.012f, path + 0.6f}, {std::fabs(door - gate), 0, 0}, {0, 0, -1.2f}, kPavement, Material::Concrete, 1.5f);
        const float back = west ? -101.0f : -31.0f, z0 = z - 9.5f, z1 = z + 9.5f, near = west ? -76.5f : -53.0f;
        const Color white{0.42f, 0.41f, 0.38f};
        addFence(b, {near, 0, z0}, {back, 0, z0}, 1.1f, white);
        addFence(b, {back, 0, z0}, {back, 0, z1}, 1.1f, white);
        tree(b, rng, west ? -95.0f : -36.5f, z + rng.range(-6, 6), 5, 9);
        if (rng.next() < 0.7f) addParkedCar(b, west ? -72.5f : -57.6f, z1 - 2.0f, true, kCars[size_t(rng.next() * 6.99f)]);
    }
    for (float z = 120; z > -34; z -= 28) addStreetLamp(b, -69.2f, z, 1);
}

// ---------------------------------------------------------------- industry

void addIndustry(Builder& b) {
    Random rng{9090};
    addHall(b, {31, 0, -28}, {24, 8.0f, 26}, {0.20f, 0.23f, 0.26f}, true, rng);
    addHall(b, {75, 0, -27}, {26, 9.0f, 34}, {0.28f, 0.26f, 0.22f}, true, rng);
    addHall(b, {75, 0, 72}, {28, 9.0f, 46}, {0.17f, 0.20f, 0.18f}, true, rng);
    addHall(b, {36, 0, 74}, {18, 6.0f, 22}, {0.33f, 0.13f, 0.06f}, false, rng, true, false);  // garage
    addTable(b, {38, 0, 76}, {40.4f, 0.88f, 76.8f});
    // Factory with a chimney.
    addBuilding(b, {31, 0, 10}, {9 * kBayWidth, 3 * kStorey, 12 * kBayWidth}, {0.22f, 0.095f, 0.065f}, rng);
    b.cylinder({52, 9.6f, 18}, {52, 34, 18}, 1.5f, 1.1f, 18, {0.24f, 0.11f, 0.08f}, Material::Brick);
    for (float z : {24.0f, 30.0f}) b.cylinder({46, 9.6f, z}, {46, 13.5f, z}, 1.6f, 1.6f, 14, kSteel, Material::Metal);
    // Storage tanks.
    for (float z : {16.0f, 30.0f}) {
        b.cylinder({110, 0, z}, {110, 8.5f, z}, 5.0f, 5.0f, 28, {0.40f, 0.40f, 0.38f}, Material::Metal);
        b.solid({105.2f, 0, z - 2.2f}, {114.8f, 8.5f, z + 2.2f});
        b.solid({107.8f, 0, z - 4.8f}, {112.2f, 8.5f, z + 4.8f});
    }
    // Container yard, with room to drive between the rows.
    const Color paints[] = {{0.25f, 0.07f, 0.03f}, {0.04f, 0.10f, 0.22f}, {0.05f, 0.16f, 0.09f}, {0.33f, 0.25f, 0.06f}, {0.28f, 0.28f, 0.27f}};
    for (float x : {75.0f, 84.0f, 93.0f})
        for (float z = 12; z < 48; z += 7.0f) {
            if (rng.next() < 0.15f) continue;
            const Vec3 lo{x, 0, z};
            addContainer(b, lo, false, paints[size_t(rng.next() * 4.99f)]);
            if (rng.next() < 0.45f) addContainer(b, lo + Vec3{rng.range(-0.2f, 0.2f), 2.6f, 0}, false, paints[size_t(rng.next() * 4.99f)]);
        }
    b.quad({70, 0.011f, 52}, {48, 0, 0}, {0, 0, -42}, {0.20f, 0.195f, 0.185f}, Material::Concrete, 3.0f);
    b.quad({56, 0.011f, 10}, {5, 0, 0}, {0, 0, -40}, {0.20f, 0.195f, 0.185f}, Material::Concrete, 3.0f);
    b.quad({36, 0.011f, 108}, {25, 0, 0}, {0, 0, -12}, {0.20f, 0.195f, 0.185f}, Material::Concrete, 3.0f);
    for (float z = 118; z > -30; z -= 30) addStreetLamp(b, 60.2f, z, 1);
    for (int i = 0; i < 6; ++i) tree(b, rng, rng.range(112, 120), 60 + 11.0f * float(i));
}

// ----------------------------------------------------------- military base

void addMilitaryBase(Builder& b) {
    Random rng{4711};
    const float x0 = 176, x1 = 325, z0 = -28, z1 = 148;
    const Color wall{0.27f, 0.265f, 0.24f};
    const auto run = [&](Vec3 p, Vec3 q) { b.box(p, q, wall, Material::Concrete, 2.5f); };
    run({x0, 0, z0}, {x0 + 0.3f, 2.8f, 39});  // west wall, with the gate in it
    run({x0, 0, 51}, {x0 + 0.3f, 2.8f, z1});
    run({x1 - 0.3f, 0, z0}, {x1, 2.8f, z1});
    run({x0 + 0.3f, 0, z0}, {x1 - 0.3f, 2.8f, z0 + 0.3f});
    run({x0 + 0.3f, 0, z1 - 0.3f}, {x1 - 0.3f, 2.8f, z1});
    for (float z : {38.2f, 51.0f}) b.box({x0 - 0.5f, 0, z}, {x0 + 0.8f, 3.6f, z + 0.8f}, wall, Material::Concrete, 1.0f);
    addBarrier(b, 168, 42.6f, false);  // drive around them
    addBarrier(b, 160, 47.6f, false);
    OpenBuilding hut;
    hut.lo = {180, 0, 52.5f};
    hut.baysX = 2; hut.baysZ = 3; hut.storeys = 1; hut.stairs = false;
    hut.wall = wall;
    hut.doors = {{kNorth, 1}};
    addOpenBuilding(b, hut, rng);

    // The square and the airfield apron.
    b.quad({216, 0.010f, 92}, {100, 0, 0}, {0, 0, -94}, {0.19f, 0.19f, 0.185f}, Material::Concrete, 3.5f);
    addHall(b, {262, 0, -20}, {36, 12.0f, 44}, kOlive, false, rng, true, false);   // hangar
    addHall(b, {226, 0, -20}, {20, 7.0f, 28}, {0.16f, 0.17f, 0.12f}, true, rng, true, false);  // motor pool
    for (int i = 0; i < 3; ++i) {  // barracks
        OpenBuilding o;
        o.lo = {190, 0, 74 + 24.0f * float(i)};
        o.baysX = 8; o.baysZ = 4; o.storeys = i == 1 ? 2 : 1;
        o.wall = {0.22f, 0.225f, 0.17f};
        o.roof = {0.09f, 0.10f, 0.075f};
        o.gable = true;
        o.doors = {{kNorth, 3}, {kSouth, 5}, {kEast, 1}};
        addOpenBuilding(b, o, rng);
    }
    addHelipad(b, {288, 0, 66});
    addTable(b, {235.96f, 0, -2.12f}, {236.84f, 0.90f, 0.35f});

    // Watchtowers: climb the ladder on the south side.
    for (const auto& [tx, tz] : {std::pair{181.0f, -23.0f}, std::pair{320.0f, 143.0f}, std::pair{181.0f, 143.0f}, std::pair{320.0f, -23.0f}}) {
        const float h = 7.0f;
        for (float dx : {-1.5f, 1.5f}) for (float dz : {-1.5f, 1.5f}) b.box({tx + dx - 0.12f, 0, tz + dz - 0.12f}, {tx + dx + 0.12f, h + 2.5f, tz + dz + 0.12f}, kOlive, Material::Metal, 2.5f);
        b.box({tx - 1.8f, h - 0.15f, tz - 1.8f}, {tx + 1.8f, h, tz + 1.8f}, kOlive, Material::Metal, 1.2f);
        b.box({tx - 2.1f, h + 2.5f, tz - 2.1f}, {tx + 2.1f, h + 2.65f, tz + 2.1f}, kOlive, Material::Metal, 1.2f);
        b.box({tx - 1.8f, h, tz - 1.8f}, {tx + 1.8f, h + 0.95f, tz - 1.7f}, kOlive, Material::Metal, 1.2f);
        for (float side : {-1.0f, 1.0f}) b.box({tx + side * 1.75f - 0.05f, h, tz - 1.7f}, {tx + side * 1.75f + 0.05f, h + 0.95f, tz + 1.8f}, kOlive, Material::Metal, 1.2f);
        addLadder(b, tx, tz + 1.8f, h);
    }
    // Sandbags, containers and tents' worth of stores around the square.
    for (int i = 0; i < 5; ++i) addContainer(b, {300, 0, 30 + 7.0f * float(i)}, false, i % 2 ? kOlive : Color{0.20f, 0.17f, 0.10f});
    for (const auto& [sx, sz] : {std::pair{205.0f, 40.0f}, std::pair{205.0f, 51.0f}, std::pair{250.0f, 95.0f}, std::pair{270.0f, 95.0f}})
        for (int row = 0; row < 5; ++row)
            for (int i = 0; i < 7 - (row & 1); ++i) {
                const float bx = sx + 0.58f * float(i) + (row & 1 ? 0.29f : 0), y = 0.19f * float(row), k = rng.range(0.85f, 1.1f);
                b.box({bx, y, sz}, {bx + 0.55f, y + 0.18f, sz + 0.35f}, {0.27f * k, 0.22f * k, 0.13f * k}, Material::Concrete, 0.6f);
            }
    b.cylinder({312, 0, 100}, {312, 24, 100}, 0.35f, 0.15f, 10, kSteel, Material::Metal);  // radio mast
    b.box({311.85f, 24, 99.85f}, {312.15f, 24.3f, 100.15f}, {1.0f, 0.16f, 0.03f}, Material::Emissive);
    for (float z = 135; z > -25; z -= 32) { addStreetLamp(b, 214, z, 1); addStreetLamp(b, 318, z, -1); }
}

// -------------------------------------------------------------- countryside

void addCountryside(Builder& b) {
    Random rng{31337};
    const auto onRoad = [](float x, float z) {
        return std::fabs(fromLoop(x, z)) < 9 || (x < -126 && std::fabs(z - 20) < 5) || (std::fabs(x + 230) < 5 && z > 15 && z < 114);
    };
    // The forest in the west.
    for (int placed = 0, tries = 0; placed < 300 && tries < 2000; ++tries) {
        const float x = rng.range(-340, -142), z = rng.range(-36, 148);
        if (onRoad(x, z) || (std::hypot(x + 230, z - 118) < 15)) continue;  // and a clearing at the end of the track
        tree(b, rng, x, z, 7, 13);
        if (placed++ % 12 == 0) b.mesh.trees.push_back({x, 7, z});
    }
    OpenBuilding cabin;
    cabin.lo = {-234, 0, 119};
    cabin.baysX = 3; cabin.baysZ = 3; cabin.storeys = 1; cabin.stairs = false;
    cabin.wall = {0.17f, 0.11f, 0.06f};
    cabin.roof = {0.08f, 0.07f, 0.06f};
    cabin.gable = true;
    cabin.doors = {{kNorth, 1}};
    addOpenBuilding(b, cabin, rng);
    // Trees along the loop road and the river.
    for (int i = 0; i < 26; ++i) {
        const float x = rng.range(-125, 125);
        if (std::fabs(x) > 12) tree(b, rng, x, rng.range(140, 172));
        if (const float u = rng.range(-125, 125); std::fabs(u) > 14) tree(b, rng, u, rng.range(224, 232), 5, 9);
    }
    // The farm: fields in strips, a house, a barn, hay and fences.
    const Color crops[] = {{0.20f, 0.17f, 0.055f}, {0.085f, 0.11f, 0.030f}, {0.13f, 0.095f, 0.055f}, {0.16f, 0.16f, 0.045f}};
    for (int i = 0; i < 4; ++i) b.quad({12 + 27.0f * float(i), 0.012f, 300}, {25, 0, 0}, {0, 0, -62}, crops[i], Material::Grass, 6.0f);
    for (int i = 0; i < 3; ++i) b.quad({-118 + 38.0f * float(i), 0.012f, 352}, {36, 0, 0}, {0, 0, -32}, crops[3 - i], Material::Grass, 8.0f);
    OpenBuilding house;
    house.lo = {-50, 0, 264};
    house.baysX = 5; house.baysZ = 4; house.storeys = 2;
    house.wall = {0.40f, 0.38f, 0.33f};
    house.roof = {0.16f, 0.07f, 0.05f};
    house.gable = true;
    house.doors = {{kWest, 2}, {kSouth, 3}};
    addOpenBuilding(b, house, rng);
    addHall(b, {-88, 0, 246}, {16, 6.5f, 24}, {0.28f, 0.055f, 0.035f}, false, rng);
    for (int i = 0; i < 9; ++i) {
        const float x = -100 + 5.0f * float(i % 3), z = 284 + 4.0f * float(i / 3);
        b.cylinder({x - 0.7f, 0.75f, z}, {x + 0.7f, 0.75f, z}, 0.75f, 0.75f, 14, {0.30f, 0.23f, 0.08f}, Material::Plain);
        b.solid({x - 0.7f, 0, z - 0.65f}, {x + 0.7f, 1.4f, z + 0.65f});
    }
    const Color rail{0.22f, 0.16f, 0.10f};
    addFence(b, {9, 0, 236}, {120, 0, 236}, 1.2f, rail);
    addFence(b, {120, 0, 236}, {120, 0, 302}, 1.2f, rail);
    addFence(b, {-120, 0, 318}, {-4, 0, 318}, 1.2f, rail);
}

}  // namespace vern
