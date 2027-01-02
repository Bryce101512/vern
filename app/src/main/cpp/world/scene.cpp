#include "scene.h"

#include "buildings.h"
#include "city.h"
#include "furniture.h"
#include "terrain.h"

namespace vern {
namespace {

// ------------------------------------------------- where players start
// Main Street with a checkpoint, seen from above (player at the origin looking toward -Z):
//   road        |x| < 4.5, running along Z
//   pavements   4.5 < |x| < 8
//   buildings   |x| > 8

void addCheckpoint(Builder& b) {
    addBarrier(b, -3.3f, -17.0f, true);  // the lane between them is wide enough for the jeep
    addBarrier(b, 3.4f, -20.5f, true);
    Random rng{77};
    addSandbags(b, {2.25f, 0, -15.4f}, true, 4, 7, rng);
    // Guard mast with a slowly blinking warning lamp.
    b.cylinder({-4.3f, 0, -16.0f}, {-4.3f, 3.0f, -16.0f}, 0.05f, 0.05f, 8, kSteel);
    b.box({-4.38f, 3.0f, -16.08f}, {-4.22f, 3.2f, -15.92f}, glowing({1.0f, 0.16f, 0.03f}, Material::Emissive));
    addTable(b, kTableLo, kTableHi);
    addTable(b, {-4.44f, 0, 1.10f}, {-3.56f, 0.90f, 4.62f});  // guns
    addTable(b, {-4.44f, 0, 4.75f}, {-3.56f, 0.90f, 6.40f});  // parts for them
    // Stand for the keypad, which the game draws.
    b.cylinder({kKeypad.x, 0, kKeypad.z - 0.05f}, {kKeypad.x, kKeypad.y - 0.03f, kKeypad.z - 0.05f}, 0.035f, 0.030f, 10, kSteel);
    b.cylinder({kKeypad.x, 0, kKeypad.z - 0.05f}, {kKeypad.x, 0.03f, kKeypad.z - 0.05f}, 0.20f, 0.18f, 16, kSteel);
    // Status board: the game writes on it.
    b.box({kBoard.x - 0.80f, kBoard.y - 0.42f, kBoard.z - 0.08f}, {kBoard.x + 0.80f, kBoard.y + 0.42f, kBoard.z}, painted({0.030f, 0.034f, 0.036f}), 0.4f);
    for (int s = -1; s <= 1; s += 2)
        b.cylinder({kBoard.x + s * 0.6f, 0, kBoard.z - 0.04f}, {kBoard.x + s * 0.6f, kBoard.y - 0.42f, kBoard.z - 0.04f}, 0.03f, 0.03f, 8, kSteel, false);
    addLadder(b, -9.6f, -31.0f + 6 * kBayWidth, 4 * kStorey + 0.9f);  // up the red building
}

void addStartStreet(Builder& b) {
    for (int side = -1; side <= 1; side += 2) {
        const float w0 = side < 0 ? -8.0f : 4.5f;
        for (const auto& [z0, z1] : {std::pair{-35.5f, 55.5f}, std::pair{64.5f, 70.0f}, std::pair{-70.0f, -46.5f}})
            b.box({w0, 0, z0}, {w0 + 3.5f, 0.14f, z1}, kKerb, kPavement, 1.1f, false);
    }
    Random rng{2026};
    struct Plot { float z0; int baysDeep, baysWide, storeys, wall; bool open; };
    const Plot left[] = {{34, 6, 6, 4, 3, false}, {13, 7, 5, 3, 7, true}, {-9, 7, 5, 6, 1, false}, {-31, 6, 5, 4, 0, false}, {-66, 6, 6, 9, 100, false}};
    const Plot right[] = {{31, 7, 5, 3, 4, false}, {7, 7, 6, 3, 3, true}, {-33, 7, 5, 8, 101, false}, {-67, 6, 6, 5, 6, false}};  // from 100 on: offices
    for (int side = -1; side <= 1; side += 2) {
        for (const Plot& p : side < 0 ? std::vector<Plot>(std::begin(left), std::end(left)) : std::vector<Plot>(std::begin(right), std::end(right))) {
            const Vec3 size{float(p.baysWide) * kBayWidth, float(p.storeys) * kStorey, float(p.baysDeep) * kBayWidth};
            const Vec3 lo{side < 0 ? -8.0f - size.x : 8.0f, 0, p.z0};
            if (!p.open) { addBuilding(b, lo, size, p.wall >= 100 ? officeOf(p.wall - 100) : styleOf(p.wall), rng, side < 0 ? 1 : 2); continue; }
            OpenBuilding o;
            o.lo = lo;
            o.baysX = p.baysWide; o.baysZ = p.baysDeep; o.storeys = p.storeys;
            o.style = styleOf(p.wall);
            o.doors = {{side < 0 ? kEast : kWest, p.baysDeep / 2}, {side < 0 ? kWest : kEast, p.baysDeep - 2}};
            o.roofAccess = true;
            addOpenBuilding(b, o, rng);
        }
    }
    for (float z = 24; z > -70; z -= 18) {
        if (z < -34 && z > -48) continue;
        addStreetLamp(b, -5.1f, z, 1);
        addStreetLamp(b, 5.1f, z - 9, -1);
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
}

}  // namespace

SceneMesh buildRavenCity(bool bakeLight) {
    Builder b;
    b.mesh.vertices.reserve(900000);
    b.mesh.indices.reserve(3000000);
    addTerrain(b);
    addRoads(b);
    addStartStreet(b);
    b.quad({kHelipad.x - 11.5f, 0.012f, kHelipad.z + 11.5f}, {23, 0, 0}, {0, 0, -23}, stuff(Skin::Apron, 0.85f), 3.0f);
    addHelipad(b, kHelipad);
    addDowntown(b);
    addStrongpoints(b);
    addSuburbs(b);
    addIndustry(b);
    addMilitaryBase(b);
    addCountryside(b);
    furnish(b);
    if (bakeLight) b.bakeLight();
    for (const Vec3& l : b.lamps) b.mesh.lamps.push_back({l, 6});
    for (const Vec3& l : b.streetLamps) b.mesh.lamps.push_back({l, 15});
    b.makeChunks();
    return std::move(b.mesh);
}

}  // namespace vern
