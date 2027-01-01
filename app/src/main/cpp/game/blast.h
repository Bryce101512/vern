// Grenades, rockets and what an explosion does. Shared by the headsets and the
// server, which must agree.
//
// A grenade is a loose object like any other, so it is thrown, bounces, rolls and
// can be picked up by anyone. Everybody has a few of their own. While they are on
// your chest (or gone), the object itself waits high above a corner of the map.
#pragma once

#include <cstdint>

#include "../net/protocol.h"
#include "../physics/physics_world.h"
#include "props.h"

namespace vern {

// PropNet::state of a grenade.
enum GrenadeState : uint8_t {
    kRefilling = 0,  // used up
    kReady = 1,      // on its owner's chest
    kPinIn = 2,      // in a hand or lying about, harmless
    kPinOut = 3,     // in a hand: the lever still holds it back
    kLit = 4,
    kSmoking = 5,
};
inline bool isGrenade(PropKind k) { return k == PropKind::Frag || k == PropKind::SmokeGrenade; }
inline bool isStowed(uint8_t state) { return state <= kReady; }

inline constexpr int kGrenadesEach = 3;      // two that explode, one that smokes
inline constexpr float kFuse = 3.6f, kSmokeFuse = 1.4f;
inline constexpr float kSmokeSeconds = 22.0f;
inline constexpr float kRefillSeconds = 15.0f;
inline constexpr float kCloudRadius = 4.2f;  // once it has spread

// Whose grenade is it, and which of theirs?
inline int grenadeOwner(size_t prop) { return int((prop - kFirstGrenade) / size_t(kGrenadesEach)); }
inline size_t grenadeOf(int player, int which) { return kFirstGrenade + size_t(player * kGrenadesEach + which); }

enum class BlastKind : uint8_t { Grenade, Rocket, Shell, Count };
struct BlastSpec {
    float deadly;    // metres within which it does all its harm
    float reach;     // and beyond which it does none
    float damage;
    float shove;     // metres per second given to loose things right next to it
    float carShove;  // and to a car
    float dent;      // metres
    float wear;      // to the engine of a vehicle hit squarely, 1 is ruined
};
const BlastSpec& blastSpec(BlastKind kind);
inline constexpr float kShellSpeed = 230.0f;
inline constexpr float kRocketSpeed = 105.0f, kRocketSeconds = 6.0f;

// Share of the harm done at this distance.
float blastShare(const BlastSpec& spec, float distance);

// Throws one object about and bends it if it is a car. Returns false if it was too far away or behind a wall.
bool blastProp(PhysicsWorld& physics, BodyId body, PropKind kind, const BlastNet& blast);
// What it does to the engine of the jeep or the helicopter.
float blastWear(const PhysicsWorld& physics, BodyId body, const BlastNet& blast, bool struck);

// The same for the tank, by where it was hit: the front shrugs off almost anything, the back does not.
float tankWear(Pose tank, const BlastNet& blast, bool struck);
// Did it go off inside the open turret?
bool insideTurret(Pose tank, Vec3 at);

// How dense smoke is around a point, 0 to 1, for a cloud of this age with this long to go.
float cloudStrength(float age, float left);
// Is the view from one point to another lost in a cloud?
bool cloudHides(Vec3 from, Vec3 to, Vec3 cloud, float strength);

}  // namespace vern
