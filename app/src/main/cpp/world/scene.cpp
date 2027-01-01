#include "scene.h"

#include "buildings.h"
#include "city.h"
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
    addTable(b, {-4.44f, 0, 1.10f}, {-3.56f, 0.90f, 4.62f});  // guns
    // Stand for the keypad, which the game draws.
    b.cylinder({kKeypad.x, 0, kKeypad.z - 0.05f}, {kKeypad.x, kKeypad.y - 0.03f, kKeypad.z - 0.05f}, 0.035f, 0.030f, 10, kSteel, Material::Metal);
    b.cylinder({kKeypad.x, 0, kKeypad.z - 0.05f}, {kKeypad.x, 0.03f, kKeypad.z - 0.05f}, 0.20f, 0.18f, 16, kSteel, Material::Metal);
    // Status board: the game writes on it.
    b.box({kBoard.x - 0.80f, kBoard.y - 0.42f, kBoard.z - 0.08f}, {kBoard.x + 0.80f, kBoard.y + 0.42f, kBoard.z}, {0.030f, 0.034f, 0.036f}, Material::Plain, 0.4f);
    for (int s = -1; s <= 1; s += 2)
        b.cylinder({kBoard.x + s * 0.6f, 0, kBoard.z - 0.04f}, {kBoard.x + s * 0.6f, kBoard.y - 0.42f, kBoard.z - 0.04f}, 0.03f, 0.03f, 8, kSteel, Material::Metal, false);
    addLadder(b, -9.6f, -31.0f + 6 * kBayWidth, 4 * kStorey + 0.9f);  // up the red building
}

void addStartStreet(Builder& b) {
    for (int side = -1; side <= 1; side += 2) {
        const float w0 = side < 0 ? -8.0f : 4.5f;
        for (const auto& [z0, z1] : {std::pair{-35.5f, 55.5f}, std::pair{64.5f, 70.0f}, std::pair{-70.0f, -46.5f}})
            b.box({w0, 0, z0}, {w0 + 3.5f, 0.14f, z1}, kPavement, Material::Concrete, kPavement, Material::Concrete, 0.9f, false);
    }
    Random rng{2026};
    const Color walls[] = {{0.32f, 0.27f, 0.21f}, {0.23f, 0.235f, 0.24f}, {0.27f, 0.105f, 0.07f},
                           {0.36f, 0.34f, 0.30f}, {0.19f, 0.085f, 0.06f}, {0.155f, 0.17f, 0.19f}};
    struct Plot { float z0; int baysDeep, baysWide, storeys, wall; bool open; };
    const Plot left[] = {{34, 6, 6, 4, 0, false}, {13, 7, 5, 3, 2, true}, {-9, 7, 5, 6, 1, false}, {-31, 6, 5, 4, 4, false}, {-66, 6, 6, 8, 5, false}};
    const Plot right[] = {{31, 7, 5, 3, 4, false}, {7, 7, 6, 3, 3, true}, {-33, 7, 5, 7, 0, false}, {-67, 6, 6, 5, 2, false}};
    for (int side = -1; side <= 1; side += 2) {
        for (const Plot& p : side < 0 ? std::vector<Plot>(std::begin(left), std::end(left)) : std::vector<Plot>(std::begin(right), std::end(right))) {
            const Vec3 size{float(p.baysWide) * kBayWidth, float(p.storeys) * kStorey, float(p.baysDeep) * kBayWidth};
            const Vec3 lo{side < 0 ? -8.0f - size.x : 8.0f, 0, p.z0};
            if (!p.open) { addBuilding(b, lo, size, walls[p.wall], rng, 1.5f); continue; }
            OpenBuilding o;
            o.lo = lo;
            o.baysX = p.baysWide; o.baysZ = p.baysDeep; o.storeys = p.storeys;
            o.wall = walls[p.wall];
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

Vec3 sunDirection() { return normalize(Vec3{0.52f, 0.60f, 0.42f}); }

SceneMesh buildRavenCity(bool bakeLight) {
    Builder b;
    b.mesh.vertices.reserve(900000);
    b.mesh.indices.reserve(3000000);
    addTerrain(b);
    addRoads(b);
    addStartStreet(b);
    b.quad({kHelipad.x - 11.5f, 0.012f, kHelipad.z + 11.5f}, {23, 0, 0}, {0, 0, -23}, {0.19f, 0.19f, 0.185f}, Material::Concrete, 3.0f);
    addHelipad(b, kHelipad);
    addDowntown(b);
    addStrongpoints(b);
    addSuburbs(b);
    addIndustry(b);
    addMilitaryBase(b);
    addCountryside(b);
    if (bakeLight) b.bakeLight();
    b.makeChunks();
    return std::move(b.mesh);
}

}  // namespace vern
