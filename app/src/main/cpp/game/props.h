// The loose objects in the map. Shared by the game and the server, which must
// agree on how many there are, in what order, and where they start.
#pragma once

#include "gun_spec.h"
#include <vector>

#include "../core/math.h"
#include "../physics/physics_world.h"

namespace vern {

enum class PropKind : uint8_t { Crate, AmmoBox, Can, Ball, Bottle, Jeep, Wrench, Sedan, Helicopter, Pistol, Rifle, Shotgun };
inline bool isCar(PropKind k) { return k == PropKind::Jeep || k == PropKind::Sedan || k == PropKind::Helicopter; }  // has metal that crumples

struct PropSpec {
    PropKind kind;
    Pose home;
};

const std::vector<PropSpec>& ravenCityProps();
inline constexpr size_t kJeep = 10;  // its place in that list
inline constexpr size_t kHeli = 28;
inline constexpr size_t kMostProps = 64;
inline bool isGun(PropKind k) { return k >= PropKind::Pistol; }
inline GunKind gunOf(PropKind k) { return GunKind(int(k) - int(PropKind::Pistol)); }
Vec3 propHalfSize(PropKind kind);
BodyId addPropBody(PhysicsWorld& physics, const PropSpec& spec);

// Has it left the playable area?
bool propIsLost(Vec3 position);

}  // namespace vern
