// What a computer soldier remembers between steps. See server_bots.cpp.
#pragma once

#include <cstdint>
#include <vector>

#include "../core/math.h"

namespace vern {

struct Bot {
    uint32_t dice = 1;
    // Getting somewhere.
    std::vector<Vec3> path;
    size_t next = 0;
    int goal = -1;            // the point it wants
    float replan = 0, stuck = 0;
    Vec3 velocity;
    float yaw = 0, pitch = 0, crouch = 0;
    float strafe = 0, strafeFor = 0;
    bool low = false;
    float glance = 0;         // where it looks while waiting
    float glanceFor = 0;
    // Fighting.
    float sense = 0;          // seconds until it looks around again
    int foe = -1;
    bool sees = false;
    float watched = 0;        // seconds it has had this enemy in view
    float lost = 99;          // seconds since it last saw them
    Vec3 foeAt;
    float react = 0.7f;
    int burst = 0;
    float cool = 0;
    float missX = 0, missY = 0;

    float random() { dice = dice * 1664525u + 1013904223u; return float(dice >> 8) / 16777216.0f; }
    float range(float lo, float hi) { return lo + (hi - lo) * random(); }
};

}  // namespace vern
