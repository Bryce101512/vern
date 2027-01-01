// The few unit shapes that every moving thing is built from.
#pragma once

#include "../world/scene.h"
#include "draw_list.h"

namespace vern {

// Appends one shape to the mesh. Each fills the cube from -1 to 1.
void appendShape(Shape shape, SceneMesh& mesh);

}  // namespace vern
