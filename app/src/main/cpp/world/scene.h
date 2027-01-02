// The world geometry: Raven City, built in code when the game starts.
//
// This file knows nothing about Vulkan or OpenXR, so it also builds and runs
// on a normal computer (see /tests).
#pragma once

#include <cstdint>
#include <vector>

#include "../core/math.h"

namespace vern {

// How a surface behaves. Must match the constants in shaders/surface.glsl.
enum class Material : uint8_t {
    Plain = 0,     // one of the photographed skins (moving things: a plain colour)
    Paint = 1,     // white paint on a road
    Inside = 2,    // rooms: out of the rain, so cleaner
    Facade = 4,    // wall with windows painted on, for far away
    Road = 5,      // with puddles
    Metal = 7,
    Emissive = 8,  // blinks
    Glow = 9,      // steady light
    Water = 10,
    Window = 11,   // glass with a room behind it
    Lamp = 12,     // the glass of a street lamp, lit when it gets dark
    Ground = 13,   // grass and earth
};

// 28 bytes. The layout is mirrored in render/renderer.cpp.
struct Vertex {
    float position[3];
    int8_t normal[4];     // w = light from ceiling lamps (bodywork: how worn the paint is)
    uint8_t color[4];     // tint, linear: 128 leaves the photograph as it is; a = light from street lamps
    uint8_t surface[4];   // x = skin, y = how much of the sky it sees, z = material,
                          // w = where this wall's window grid starts, as a fraction of one kBayWidth
    int16_t place[2];     // where on the skin, in 1/1024 of a repeat
};
static_assert(sizeof(Vertex) == 28);

// Width of one window bay on a wall. Mirrored in shaders/world.frag.
inline constexpr float kBayWidth = 2.8f;

// A solid axis-aligned box that bodies collide with.
struct Solid {
    Vec3 lo, hi;
    bool ladder = false;  // can be climbed anywhere, not only at its top edge
};

// How a piece of the map depends on distance: near or far, or else very close or beyond that.
enum class Detail : uint8_t { Always = 0, Near = 1, Far = 2, Close = 3, Beyond = 4 };
inline constexpr int kDetails = 5;

// One square of the map. Its triangles lie together in the index list, in one
// run for each Detail.
struct Chunk {
    Vec3 lo, hi;
    uint32_t first[kDetails] = {}, count[kDetails] = {};
};
inline constexpr float kNearDetail = 75.0f, kCloseDetail = 34.0f;  // metres to the edge of a chunk

struct SceneMesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Chunk> chunks;
    std::vector<Solid> solids;  // the ground itself (y = 0) is not listed
    struct LampSpot { Vec3 at; float reach; };
    std::vector<LampSpot> lamps;  // street lamps and ceiling lights, for what moves under them at night
    std::vector<Vec3> trees;    // middle of each crown, for the sound of leaves
    // Trees and things that stand about: copies of the models in render/gear_names.h.
    struct Furniture { uint8_t model; Vec3 at; float yaw = 0, scale = 1; Vec3 paint{1, 1, 1}; float sky = 1, lamp = 0, reach = 400; bool lying = false; };
    std::vector<Furniture> furniture;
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

// The bench with parts for guns, beside the gun table. They lie along +Z from here.
inline constexpr Vec3 kPartsBench{-3.95f, 0.90f, 4.85f};

// Middle of the front of the status board. It faces +Z, toward the players.
inline constexpr Vec3 kBoard{1.95f, 1.55f, -3.4f};

// Middle of the keypad's face, in front of the board at elbow height.
inline constexpr Vec3 kKeypad{1.95f, 1.06f, -2.95f};

// Landing pad by the start, down the street behind you. There is another at the base.
inline constexpr Vec3 kHelipad{18.0f, 0.0f, 72.0f};

// The player starts at the origin, standing in the road, looking down -Z.
// The server needs only the solids, so it skips the slow light baking.
SceneMesh buildRavenCity(bool bakeLight = true);

}  // namespace vern
