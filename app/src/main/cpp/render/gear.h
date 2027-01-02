// Models covered with pictures instead of plain colours: guns and what fits on them,
// trees, street furniture, and the soldiers. Made by tools/gear and built straight into the program.
// Each has three versions: near, middling and far.
#pragma once

#include <cstdint>

#include "gear_names.h"
#include "models.h"

namespace vern {

// 24 bytes, read directly by shaders/gear.vert.
struct GearVertex {
    float position[3];
    int8_t normal[4];    // w: whether the picture is mirrored here
    int8_t tangent[4];   // w: which picture
    int16_t uv[2];       // in 1/16383
};
static_assert(sizeof(GearVertex) == 24 && sizeof(GearVertex) == sizeof(ModelVertex));

enum class GearKind : uint8_t { Fine, Props, Leaves, CarFine, CarProps };  // cars take a colour where their picture says so
inline constexpr int kGearKinds = 5;

struct GearFile {
    const GearVertex* vertices = nullptr;
    const uint32_t* indices = nullptr;
    uint32_t vertexCount = 0, indexCount = 0;
    ModelRange range[kGears][kLods];
};
// False if the file does not belong to this program.
bool loadGear(GearFile* out);

// The soldier, whose corners also follow bones. 32 bytes, read by shaders/person.vert.
struct PersonVertex {
    GearVertex base;
    uint8_t bone[4];
    uint8_t weight[4];
};
static_assert(sizeof(PersonVertex) == 32);
enum class PersonPart : uint8_t { Body, Hands, Head, Count };
inline constexpr int kPersonParts = int(PersonPart::Count);

struct PersonFile {
    const PersonVertex* vertices = nullptr;
    const uint32_t* indices = nullptr;
    uint32_t vertexCount = 0, indexCount = 0;
    ModelRange range[kPersonParts][kLods];
};
bool loadPerson(PersonFile* out);

// Vehicles whose metal crumples: the corners are ordinary ones, in a few parts that can break or come off (CarPart in physics/car_model.h).
enum class Vehicle : uint8_t { Jeep, Hatch, Helicopter, Count };
inline constexpr int kVehicles = int(Vehicle::Count), kVehicleParts = 13;
// Which four points of the cage pull a corner along. 12 bytes, a stream of its own beside GearVertex, read by shaders/car.vert.
struct BendVertex {
    uint16_t node[4];
    uint8_t weight[4];
};
static_assert(sizeof(BendVertex) == 12);

struct VehicleFile {
    const GearVertex* vertices = nullptr;
    const uint32_t* indices = nullptr;
    uint32_t vertexCount = 0, indexCount = 0;
    struct Version {
        ModelRange all;                         // every part, one after the other
        ModelRange part[kVehicleParts];
    } version[kVehicles][kLods];
};
bool loadVehicles(VehicleFile* out);

}  // namespace vern
