// Bookkeeping for game_guns.cpp: what this headset knows about every gun,
// bullet, bullet hole and practice target.
#pragma once

#include "gun_spec.h"

namespace vern {

struct Gun {
    size_t prop = 0;
    GunKind kind = GunKind::Pistol;
    int hand = -1;            // ours that fires it
    int support = -1;         // the other one, when it steadies the gun
    int boltHand = -1;        // or works the bolt
    float pulledFrom = 0;     // where along the gun that hand started
    float cool = 0;           // seconds until it can fire again
    float bolt = 0;           // 0 closed, 1 right back
    bool open = false;        // empty: the bolt stays back
    float heat = 0;           // of the barrel
    bool racked = false;      // it has been all the way back
    bool pulled = false;      // trigger
    float climb = 0, aside = 0, shove = 0;  // recoil still to settle
    Pose pose;
};

struct Bullet {
    Vec3 position, velocity;
    float age = 0;            // below zero: has yet to leave the barrel
    GunKind gun = GunKind::Pistol;
    int shooter = -1;         // -1 is us
    size_t ignore = size_t(-1);  // the vehicle it was fired from
    bool heard = false;
    bool tracer = true;
};

// In flight. The one who fired it decides what it hits.
struct Rocket {
    Vec3 position, velocity;
    float age = 0, trail = 0;
    int shooter = -1;         // -1 is us
    size_t ignore = size_t(-1);
    bool shell = false;       // from the tank: faster, without a motor
    bool ended = false;       // it hit something here, and we wait to hear where
};

// Does a stretch of flight, a to b, meet this person? part: 0 body, 1 head, 2 legs.
class Avatar;
bool meets(Vec3 a, Vec3 b, Pose space, Pose headPose, const Avatar& body, bool seated, float* share, int* part);

struct BulletHole {
    size_t prop = size_t(-1);  // stuck to this, or to the map
    Pose place;
    float size = 0.01f;
};

struct Target {
    Vec3 base;
    float down = 0;            // seconds until it stands up again
    float lean = 0;            // 0 upright, 1 flat
};
inline constexpr float kPlateHeight = 1.45f, kPlateRadius = 0.27f;
inline constexpr Vec3 kTargets[] = {{6.3f, 0.14f, -9}, {-6.3f, 0.14f, -14.5f}, {6.3f, 0.14f, -20}, {-6.3f, 0.14f, -27}, {6.3f, 0.14f, -34}, {-6.3f, 0.14f, -50}, {6.3f, 0.14f, -59}, {-6.3f, 0.14f, -68}};

}  // namespace vern
