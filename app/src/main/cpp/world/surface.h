// What the ground is made of: for footsteps, tyre grip and dust.
#pragma once

#include "../core/math.h"

namespace vern {

enum class Surface { Asphalt, Concrete, Grass, Dirt, Water };
Surface surfaceAt(Vec3 feet);

// The river runs east to west across the south of the map.
inline constexpr float kRiverZ = 200.0f, kRiverHalf = 17.0f, kRiverBed = -1.6f, kWaterLevel = -0.75f;

}  // namespace vern
