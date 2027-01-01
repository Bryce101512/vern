// The world geometry: Raven City, built in code when the game starts.
//
// This file knows nothing about Vulkan or OpenXR, so it also builds and runs
// on a normal computer (see /tests).
#pragma once

#include <cstdint>
#include <vector>

#include "../core/math.h"

namespace vern {

// Must match the constants in shaders/surface.glsl.
enum class Material : uint8_t {
    Plain = 0,
    Asphalt = 1,
    Concrete = 2,
    Brick = 3,
    Facade = 4,   // wall with a procedural window grid
    Grass = 5,
    Foliage = 6,  // sways in the wind
    Metal = 7,
    Emissive = 8,  // blinks
    Glow = 9,      // steady light
    Water = 10,
    Wood = 11,     // floorboards
};

// 24 bytes. The layout is mirrored in render/renderer.cpp.
struct Vertex {
    float position[3];
    int8_t normal[4];     // xyz, w unused
    uint8_t color[4];     // linear RGB, a unused
    uint8_t surface[4];   // x = baked sun visibility, y = baked ambient occlusion,
                          // z = material id, w = where this wall's window grid
                          // starts, as a fraction of one kBayWidth
};
static_assert(sizeof(Vertex) == 24);

// Width of one window bay on a Facade wall. Mirrored in shaders/surface.glsl.
inline constexpr float kBayWidth = 2.8f;

// A solid axis-aligned box that bodies collide with.
struct Solid {
    Vec3 lo, hi;
    bool ladder = false;  // can be climbed anywhere, not only at its top edge
};

// How a piece of the map depends on distance.
enum class Detail : uint8_t { Always = 0, Near = 1, Far = 2 };

// One square of the map. Its triangles lie together in the index list, in three
// runs: always drawn, drawn when near, drawn when far.
struct Chunk {
    Vec3 lo, hi;
    uint32_t first[3] = {}, count[3] = {};
};
inline constexpr float kNearDetail = 75.0f;  // metres to the edge of a chunk

struct SceneMesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Chunk> chunks;
    std::vector<Solid> solids;  // the ground itself (y = 0) is not listed
    std::vector<Vec3> trees;    // middle of each crown, for the sound of leaves
};

// Open country around the town, as triangles. Drawn and driven on.
struct CountryHills {
    std::vector<Vec3> points;
    std::vector<uint32_t> triangles;
};
const CountryHills& countryHills();

// The table near the starting point. Loose objects are placed on it by the game.
inline constexpr Vec3 kTableLo{-2.35f, 0.0f, -2.55f};
inline constexpr Vec3 kTableHi{-0.95f, 0.80f, -1.95f};

// Middle of the front of the status board. It faces +Z, toward the players.
inline constexpr Vec3 kBoard{1.95f, 1.55f, -3.4f};

// Middle of the keypad's face, in front of the board at elbow height.
inline constexpr Vec3 kKeypad{1.95f, 1.06f, -2.95f};

// Landing pad by the start, down the street behind you. There is another at the base.
inline constexpr Vec3 kHelipad{18.0f, 0.0f, 72.0f};

// Direction FROM the ground TOWARD the sun.
Vec3 sunDirection();

// The player starts at the origin, standing in the road, looking down -Z.
// The server needs only the solids, so it skips the slow light baking.
SceneMesh buildRavenCity(bool bakeLight = true);

}  // namespace vern
