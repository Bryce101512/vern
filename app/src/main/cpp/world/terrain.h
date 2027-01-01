// Ground, river, hills and roads.
#pragma once

#include "builder.h"

namespace vern {

void addTerrain(Builder& b);
void addRoads(Builder& b);

// Half the width of the loop road, and the distance of a place from its middle.
inline constexpr float kLoopHalf = 4.5f;
float fromLoop(float x, float z);

}  // namespace vern
