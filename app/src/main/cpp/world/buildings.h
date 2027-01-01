// Houses, towers, halls and street furniture.
#pragma once

#include "builder.h"

namespace vern {

// A tower you cannot enter, with painted windows. `cell` is how finely light is baked.
void addBuilding(Builder& b, Vec3 lo, Vec3 size, Color wall, Random& rng, float cell = 2.4f);

enum Side { kEast, kWest, kSouth, kNorth };  // +X, -X, +Z, -Z
struct Door { Side side; int bay; };
struct OpenBuilding {
    Vec3 lo;                 // corner on the ground
    int baysX = 5, baysZ = 5, storeys = 2;
    Color wall{0.3f, 0.27f, 0.22f};
    std::vector<Door> doors;
    bool stairs = true;      // between all floors, in the north-west corner
    bool roofAccess = false; // stairs go on up to a flat roof
    bool gable = false;      // sloping roof instead of a flat one
    Color roof{0.10f, 0.10f, 0.10f};
};
// A building with real rooms, windows, stairs and doorways.
void addOpenBuilding(Builder& b, const OpenBuilding& o, Random& rng);

// A tall metal hall with vehicle doors at both ends (along Z).
void addHall(Builder& b, Vec3 lo, Vec3 size, Color wall, bool shelves, Random& rng, bool openSouth = true, bool openNorth = true);

void addTree(Builder& b, float x, float z, float height, uint32_t seed);
void addStreetLamp(Builder& b, float x, float z, float towardX);
void addBarrier(Builder& b, float x, float z, bool alongX);
void addLadder(Builder& b, float x, float z, float top);
void addTable(Builder& b, Vec3 lo, Vec3 hi);
void addParkedCar(Builder& b, float x, float z, bool alongX, Color paint);
void addContainer(Builder& b, Vec3 lo, bool alongX, Color paint);
void addFence(Builder& b, Vec3 from, Vec3 to, float height, Color c);  // along X or Z
// Sloping roof over the rectangle lo..hi (at height lo.y), ridge along the longer side.
void addGable(Builder& b, Vec3 lo, Vec3 hi, float rise, Color roof, Color wall);

}  // namespace vern
