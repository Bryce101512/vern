// How the helicopter flies. Pure arithmetic: given the controls and how it is
// moving, work out how the air and the engine change that motion.
//
// The stick asks for a rate of roll or pitch, as on the real thing: let go and it
// keeps the lean it has, and holding it over carries you right round. Lift always
// points along the mast, so a lean pulls you sideways and costs height, and
// upside down it pulls you into the ground.
//
// With `assist` the stick asks for an angle instead and the machine levels itself.
#pragma once

#include "../core/math.h"

namespace vern {

struct HeliControls {
    float right = 0, forward = 0;  // stick, -1 to 1
    float lift = 0;                // lever, 0 to 1
    float turn = 0;                // pedals, right positive
    bool engine = false;
    bool assist = false;
};

struct HeliHealth {
    float engine = 1;
    bool rotor = true, tail = true;
};

class HeliFlight {
public:
    struct Push { Vec3 linear, angular; };  // accelerations in the world, without gravity

    // `height` is from the skids to whatever is below.
    Push work(const HeliControls& c, const HeliHealth& health, Pose pose, Vec3 velocity, Vec3 spin, float height, float dt);

    // For when the pilot has gone: stop, and come down gently where it is.
    static HeliControls comeDown(Pose pose, Vec3 velocity, float height);

    float rotor = 0;               // speed of the main rotor: 0 stopped, 1 normal
    float load = 0;                // how hard the blades are working, 1 in a hover
    float shake = 0;               // 0 to 1: sinking into its own downwash
    static constexpr float kHoverLift = 0.54f;  // where the lever holds it still
    static constexpr float kRollRate = 3.0f, kPitchRate = 2.5f;  // radians a second with the stick right over

private:
    float wobble_ = 0;
};

class PhysicsWorld;
// How far the skids are above whatever is under any part of them.
float skidHeight(const PhysicsWorld& physics, Pose helicopter);

}  // namespace vern
