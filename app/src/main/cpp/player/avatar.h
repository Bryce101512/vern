// The player's visible body: gloves, arms, torso and legs. Only the head and
// hands are really tracked; everything else is worked out to look natural.
// The same code will draw other players once there is networking.
#pragma once

#include "../core/math.h"
#include "../render/draw_list.h"

namespace vern {

struct AvatarInput {
    Pose head;             // world space, between the eyes
    Pose hands[2];
    bool handTracked[2] = {};
    float grip[2] = {}, trigger[2] = {};
    float groundY = 0;     // height of the feet
    Vec3 velocity;
    bool onGround = true;
    bool seated = false;   // in a car: everything is in the car's space
    Vec3 cushion;          // and this is the seat
    bool driving = false;
    int side = 0;          // 0 Westland, 1 Eastmark
    Paint light;           // small lamp on the back of the left glove
    Paint micLight;
    bool showLight = false;
    bool showHead = false; // false for yourself, or you would see inside your own face
};

// Tip of the index finger for a hand in this pose. Open your index finger to point.
Vec3 indexFingertip(Pose hand, int side, float grip, float trigger);

class Avatar {
public:
    void update(const AvatarInput& in, float dt);
    void draw(const AvatarInput& in, DrawList& out) const;
    // Where the trunk and feet are, for bullets.
    Vec3 neck() const { return neck_; }
    Vec3 pelvis() const { return pelvis_; }
    Vec3 foot(int i) const { return foot_[i]; }
    // True once each time a foot comes down. `where` is that foot.
    bool takeStep(Vec3* where) { const bool s = stepped_; stepped_ = false; *where = stepAt_; return s; }

private:
    void updateFeet(const AvatarInput& in, float dt);

    bool started_ = false, wasSeated_ = false;
    float yaw_ = 0;
    Vec3 pelvis_, neck_, spine_;   // spine_ points from neck to pelvis
    float prone_ = 0;              // 0 upright, 1 lying down
    Vec3 foot_[2], stepFrom_[2];
    int stepping_ = -1;
    bool stepped_ = false;
    Vec3 stepAt_;
    float stepTime_ = 0, stepLength_ = 0.3f, still_ = 0;
};

}  // namespace vern
