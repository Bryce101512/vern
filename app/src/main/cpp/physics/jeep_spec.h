// Measurements of the jeep, shared by physics, controls and drawing. Metres,
// in the car's own space: origin on the ground between the axles, -Z forward.
#pragma once

#include "../core/math.h"

namespace vern::jeep {

inline constexpr float kWheelRadius = 0.38f, kWheelWidth = 0.23f;
inline constexpr float kFrontAxle = -1.20f, kRearAxle = 1.15f;
inline constexpr float kWheelBase = kRearAxle - kFrontAxle;
inline constexpr float kHalfTrack = 0.73f;
inline constexpr float kSpringTop = 0.68f;                       // height where the suspension is attached
inline constexpr float kSpringMin = 0.12f, kSpringMax = 0.40f;   // distance from there to the wheel's centre
inline constexpr float kMaxRoadAngle = 0.61f;                    // front wheels turn up to 35 degrees
inline constexpr float kMaxWheelTurn = 7.854f;                   // the steering wheel turns 450 degrees each way
inline constexpr float kMass = 1250.0f;

// Front left, front right, rear left, rear right.
inline constexpr Vec3 wheelTop(int i) {
    return {i & 1 ? kHalfTrack : -kHalfTrack, kSpringTop, i < 2 ? kFrontAxle : kRearAxle};
}

// The inner front wheel follows a tighter circle than the outer one (Ackermann
// steering), or the tyres would scrub in every corner. `steer` is -1 (full
// left) to 1 (full right); the result is the wheel's angle, left positive.
inline float roadAngle(int wheel, float steer) {
    if (wheel > 1) return 0;
    const float middle = steer * kMaxRoadAngle;
    if (std::fabs(middle) < 1e-4f) return -middle;
    const float radius = kWheelBase / std::tan(middle);          // signed: positive is a right turn
    const float side = wheel == 1 ? kHalfTrack : -kHalfTrack;
    return -std::atan(kWheelBase / (radius - side));
}

}  // namespace vern::jeep
