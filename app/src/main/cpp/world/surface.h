// What the ground is made of, for footsteps.
#pragma once

#include "../core/math.h"

namespace vern {

enum class Surface { Asphalt, Concrete, Grass };
Surface surfaceAt(Vec3 feet);

}  // namespace vern
