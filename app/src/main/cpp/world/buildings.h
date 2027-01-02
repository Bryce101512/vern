// Houses, towers, halls and street furniture.
#pragma once

#include "builder.h"

namespace vern {

// One window to a bay, upright or wide, or glass from side to side. Mirrored in shaders/world.frag.
enum class Windows : uint8_t { Upright, Wide, Glass };

// What a building is made of, and how it is trimmed.
struct Style {
    Stuff wall = stuff(Skin::RedBrick);
    Stuff trim = stuff(Skin::Concrete, 0.95f);   // sills, bands and the top edge
    Stuff frame = painted({0.45f, 0.44f, 0.41f});  // window frames
    bool balconies = false;
    Windows windows = Windows::Upright;
    Color glass{0.5f, 0.5f, 0.5f};
};
inline constexpr int kStyles = 10;
Style styleOf(int which);
Style officeOf(int which);  // an office tower

// A block of flats or offices you cannot enter. `streets` says which sides have shops and doors: bit 0 +X, 1 -X, 2 +Z, 3 -Z.
void addBuilding(Builder& b, Vec3 lo, Vec3 size, const Style& style, Random& rng, int streets = 0);

enum Side { kEast, kWest, kSouth, kNorth };  // +X, -X, +Z, -Z
struct Door { Side side; int bay; };
struct OpenBuilding {
    Vec3 lo;                 // corner on the ground
    int baysX = 5, baysZ = 5, storeys = 2;
    Style style;
    std::vector<Door> doors;
    bool stairs = true;      // between all floors, in the north-west corner
    bool roofAccess = false; // stairs go on up to a flat roof
    bool gable = false;      // sloping roof instead of a flat one
    Stuff roof = stuff(Skin::Roofing);
};
// A building with real rooms, windows, stairs and doorways.
void addOpenBuilding(Builder& b, const OpenBuilding& o, Random& rng);

// A tall metal hall with vehicle doors at both ends (along Z).
void addHall(Builder& b, Vec3 lo, Vec3 size, const Stuff& wall, bool shelves, Random& rng, bool openSouth = true, bool openNorth = true);

void addTree(Builder& b, float x, float z, float height, uint32_t seed);
void addStreetLamp(Builder& b, float x, float z, float towardX);
void addBarrier(Builder& b, float x, float z, bool alongX);
void addLadder(Builder& b, float x, float z, float top);
void addTable(Builder& b, Vec3 lo, Vec3 hi);
void addParkedCar(Builder& b, float x, float z, bool alongX, Color paint);
void addContainer(Builder& b, Vec3 lo, bool alongX, Color paint);
void addFence(Builder& b, Vec3 from, Vec3 to, float height, const Stuff& s);  // along X or Z
// A wall of sandbags, laid like bricks: `count` bags long and `rows` high.
void addSandbags(Builder& b, Vec3 from, bool alongX, int count, int rows, Random& rng);
// Sloping roof over the rectangle lo..hi (at height lo.y), ridge along the longer side.
void addGable(Builder& b, Vec3 lo, Vec3 hi, float rise, const Stuff& roof, const Stuff& wall);

}  // namespace vern
