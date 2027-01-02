// Moves the soldier's skeleton (render/person_rig.h) to wherever a body and its hands are.
#pragma once

#include "../core/math.h"
#include "../render/draw_list.h"

namespace vern {

// Where the parts of a body should be. The Avatar works these out.
struct BodyPose {
    Pose head;                 // between the eyes
    Vec3 neck, pelvis;
    Quat trunk;                // +Y up along the spine, -Z out of the chest
    Pose hands[2];             // OpenXR grip poses
    bool tracked[2] = {};
    float grip[2] = {}, trigger[2] = {};
    Vec3 foot[2];              // on the ground, under the ankle
    Quat footTurn;
    Vec3 kneePole[2];          // which way the knees bend
    float prone = 0;
};

// The rotation that takes X, Y and Z to these; at right angles, right-handed.
Quat axesTurn(Vec3 x, Vec3 y, Vec3 z);

void poseSkeleton(const BodyPose& body, Pose out[kBones]);

// How its skin moves with a joint.
BoneMatrix skinMatrix(Bone bone, Pose now);

// Tip of the index finger for a hand in this pose.
Vec3 fingertipOf(Pose hand, int side, float grip, float trigger);

}  // namespace vern
