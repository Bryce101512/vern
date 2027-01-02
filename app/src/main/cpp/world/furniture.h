// Trees, bushes and the things people leave in a street: copies of the models made by tools/gear.
#pragma once

#include "../render/gear_names.h"
#include "builder.h"

namespace vern {

struct Placed {
    float yaw = 0, scale = 1, reach = 90;  // reach: seen from this far, in metres
    Vec3 half{};                           // of the box that stops you, before turning; none if empty
    float tint = 1, sky = 0.9f;
    Vec3 paint{1, 1, 1};
};

// What people paint their cars, linear. Most are white, black or grey.
inline constexpr Vec3 kCarColors[] = {{0.72f, 0.72f, 0.70f}, {0.011f, 0.011f, 0.013f}, {0.060f, 0.064f, 0.070f}, {0.36f, 0.37f, 0.38f}, {0.012f, 0.045f, 0.145f}, {0.68f, 0.68f, 0.67f},
                                       {0.27f, 0.010f, 0.012f}, {0.030f, 0.032f, 0.036f}, {0.17f, 0.175f, 0.18f}, {0.22f, 0.195f, 0.15f}, {0.018f, 0.050f, 0.036f}, {0.12f, 0.155f, 0.19f}};

// Parked for good: scenery. `which` decides what kind of car it is and its colour.
void addParkedCar(Builder& b, float x, float z, float yaw, uint32_t which);
void place(Builder& b, Gear g, Vec3 at, const Placed& how);

// Everything that is not put down together with a building or a road.
void furnish(Builder& b);

}  // namespace vern
