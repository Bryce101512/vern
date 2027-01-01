// How the helicopter flies. Pure arithmetic: given the controls and how it is
// moving, work out how the air and the engine change that motion.
//
// The stick asks for a lean, as with the stability system on a modern machine, so
// it can be flown by someone who has not trained for a year. Everything else
// follows from the lean: lift tilts with the rotor, so leaning forward pulls
// you forward and costs height.
#pragma once

#include "../core/math.h"

namespace vern {

struct HeliControls {
    float right = 0, forward = 0;  // stick, -1 to 1
    float lift = 0;                // lever, 0 to 1
    float turn = 0;                // pedals, right positive
    bool engine = false;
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
    static constexpr float kHoverLift = 0.54f;  // where the lever holds it still
};

class PhysicsWorld;
// How far the skids are above whatever is under any part of them.
float skidHeight(const PhysicsWorld& physics, Pose helicopter);

}  // namespace vern
