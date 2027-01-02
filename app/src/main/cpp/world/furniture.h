// Trees, bushes and the things people leave in a street: copies of the models made by tools/gear.
#pragma once

#include "../render/gear_names.h"
#include "builder.h"

namespace vern {

struct Placed {
    float yaw = 0, scale = 1, reach = 90;  // reach: seen from this far, in metres
    Vec3 half{};                           // of the box that stops you, before turning; none if empty
    float tint = 1, sky = 0.9f;
};
void place(Builder& b, Gear g, Vec3 at, const Placed& how);

// Everything that is not put down together with a building or a road.
void furnish(Builder& b);

}  // namespace vern
