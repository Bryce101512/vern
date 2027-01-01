// Measurements of the helicopter, shared by physics, controls and drawing. Metres,
// in its own space: origin on the ground under the mast, -Z forward.
#pragma once

#include "../core/math.h"

namespace vern::heli {

inline constexpr float kMass = 1450.0f;
inline constexpr Vec3 kHub{0, 2.66f, 0.10f};             // middle of the main rotor
inline constexpr float kRotorRadius = 4.5f;
inline constexpr Vec3 kTailHub{-0.24f, 1.90f, 5.62f};    // the tail rotor turns on the left side of the boom
inline constexpr float kTailRadius = 0.70f;
inline constexpr float kTurnsPerSecond = 6.4f;           // of the main rotor at full speed
inline constexpr float kSkidX = 0.95f;

}  // namespace vern::heli
