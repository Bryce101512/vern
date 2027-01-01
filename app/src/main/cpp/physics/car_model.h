// What a car is made of: the cage that crumples, the sheet metal that follows
// it, and the boxes other things bump into.
#pragma once

#include <cstdint>
#include <vector>

#include "soft_body.h"

namespace vern {

enum class CarPart : uint8_t {
    Body, Dark, Black, Steel, FrontBumper, RearBumper, HeadlightLeft, HeadlightRight, TailLights,
    GlassFront, GlassRear, GlassLeft, GlassRight, Count
};
inline constexpr size_t kCarParts = size_t(CarPart::Count);

// Four nodes that a point on the body hangs from.
struct Binding {
    uint16_t node[4] = {};
    float weight[4] = {};
};

struct CarModel {
    Cage cage;

    // Sheet metal.
    std::vector<Vec3> skin;           // vertices of the undamaged body
    std::vector<Binding> bindings;    // one per vertex
    std::vector<uint16_t> triangles;
    struct Range { uint32_t first = 0, count = 0; };
    Range parts[kCarParts];

    // Solid boxes. A soft one shrinks as the metal behind its outer face is pushed in.
    struct HullBox {
        Vec3 lo, hi;
        int face = -1;                // 0 +x, 1 -x, 2 +y, 3 -y, 4 +z, 5 -z; -1 is the rigid cabin; 6 moves as a whole
        std::vector<uint16_t> nodes;  // those behind the outer face
    };
    std::vector<HullBox> hull;
    Vec3 coreLo, coreHi;              // the middle of the cabin, where probes for walls start
    Vec3 centre;                      // balance point
    float mass = 1200;
    float length = 4;                 // nose to tail
    Vec3 wheels[4];                   // centres of the road wheels at rest
    bool helicopter = false;          // stands on skids instead
    float crashSpeed = 1.4f;          // anything gentler than this is no crash

    Binding bind(Vec3 p) const;       // the nodes nearest to a point
    std::vector<HullBox> fittedHull(const SoftBody& metal) const;
    float wheelRadius(const SoftBody& metal, Vec3 wheel) const;  // less once something has driven over it
};

const CarModel& jeepModel();
const CarModel& sedanModel();
const CarModel& heliModel();
const CarModel& tankModel();      // armour: nothing bends it
// The sedan with fewer, larger pieces of metal, for parked cars that are part of the scenery.
CarModel simpleSedan();

Vec3 movedAt(const SoftBody& metal, const Binding& b);

// What the damage means, worked out from the shape of the metal.
struct CarDamage {
    float front = 0, rear = 0;        // metres crushed, on average
    float engine = 1;                 // health
    float pull = 0;                   // steering, right positive
    bool flat[4] = {};
    bool gone[kCarParts] = {};        // broken glass and lamps, lost bumpers
    float worst = 0;                  // furthest any part has moved
    float tail = 0, roof = 0;         // helicopter: how far the end of the boom, and the roof, have moved
};
CarDamage assessDamage(const CarModel& model, const SoftBody& metal);

}  // namespace vern
