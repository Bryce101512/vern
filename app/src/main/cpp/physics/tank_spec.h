// Measurements of the tank, shared by physics, controls and drawing. Metres, in its
// own space: origin on the ground in the middle, -Z forward. The turret turns about a
// point of its own; everything in it is measured from there, in the turret's space.
#pragma once

#include "../core/math.h"

namespace vern::tank {

inline constexpr int kRoadWheels = 6, kWheels = 8;               // on each side; the first and last are raised
inline constexpr float kWheelRadius = 0.32f, kEndRadius = 0.30f;
inline constexpr float kHalfTrack = 1.20f, kTrackWidth = 0.46f;
inline constexpr float kSpringTop = 0.80f, kSpringMin = 0.28f, kSpringMax = 0.62f;
inline constexpr float kEndZ = 2.34f, kEndHeight = 0.58f;        // front idler and rear sprocket
inline constexpr float kBelly = 0.44f, kDeck = 1.30f;            // heights of the hull
inline constexpr float kHalfWide = 1.43f, kHalfLong = 2.62f;
inline constexpr Vec3 kWellLo{-0.86f, 0.50f, -1.72f}, kWellHi{-0.14f, kDeck, -0.90f};  // where the driver sits, open above
inline constexpr float kMass = 6500.0f;                          // a real one weighs more, but physics prefers this
inline constexpr float kTopSpeed = 11.5f;                        // metres per second

inline constexpr Vec3 kTurret{0, kDeck, 0.20f};                  // middle of the ring
inline constexpr float kWall = 0.80f;                            // height of the turret's sides, which are open above
inline constexpr float kHalfTurret = 1.02f;
inline constexpr Vec3 kTrunnion{0, 0.66f, -0.80f};               // where the gun tips, in the turret's space
inline constexpr float kBarrel = 3.30f;                          // from there to the muzzle
inline constexpr float kBreech = 0.62f;                          // and back to the breech
inline constexpr float kLowest = -0.14f, kHighest = 0.42f;       // radians
inline constexpr float kTurnRate = 0.62f, kRaiseRate = 0.30f;    // radians per second

// Wheel on a side (0 left, 1 right): the end of its spring at the top.
inline constexpr Vec3 wheelTop(int side, int i) {
    const float x = side ? kHalfTrack : -kHalfTrack;
    if (i == 0) return {x, kEndHeight + kSpringMin, -kEndZ};
    if (i == kWheels - 1) return {x, kEndHeight + kSpringMin, kEndZ};
    return {x, kSpringTop, -1.75f + 0.70f * float(i - 1)};
}

inline Pose turretPose(float yaw) { return {kTurret, yawRotation(yaw)}; }
inline Pose gunPose(float yaw, float pitch) { return turretPose(yaw) * Pose{kTrunnion, {std::sin(pitch * 0.5f), 0, 0, std::cos(pitch * 0.5f)}}; }  // -Z along the barrel

}  // namespace vern::tank
