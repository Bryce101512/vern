// The fixed parts of the world, made once and shared by every room.
#pragma once

#include <memory>

#include "../physics/physics_world.h"
#include "nav_grid.h"

namespace vern {

struct ServerMap {
    std::shared_ptr<const PhysicsWorld::Map> physics;
    NavGrid nav;
};
const ServerMap& serverMap();

}  // namespace vern
