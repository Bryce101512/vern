// What crashes do to a vehicle. Each hit leaves a dent where it landed, and
// everything else (bent panels, a failing engine, a flat tyre) follows from the
// dents. That keeps it small enough to send to every player.
#pragma once

#include <vector>

#include "../core/math.h"

namespace vern {

struct Dent {
    Vec3 at;    // in the car's own space, on the undamaged body
    Vec3 push;  // how far the metal has moved there, and which way
};
inline constexpr size_t kMaxDents = 8;
using Dents = std::vector<Dent>;

// `into` points the way the metal is pushed. Returns false if it was too soft to leave a mark.
bool addDent(Dents& dents, Vec3 at, Vec3 into, float speed);
void repairDents(Dents& dents, float amount);  // 1 fixes everything

Vec3 bend(const Dents& dents, Vec3 p);         // where a point of the body is now
float frontDamage(const Dents& dents);         // metres of crushed metal
float rearDamage(const Dents& dents);
float engineHealth(const Dents& dents);        // 1 good, 0 barely running
float steeringPull(const Dents& dents);        // bent front end: -1 to 1 of full steering, right positive
bool tyreFlat(const Dents& dents, int wheel);

}  // namespace vern
