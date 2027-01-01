// The local player: turns headset and controller movement into walking,
// crouching, climbing and holding things.
//
// Two coordinate spaces matter here:
//   tracking space - what the headset reports, relative to your real floor
//   world space    - Raven City
// The "rig" is the pose that maps one to the other. Walking, turning and
// climbing all work by moving the rig.
#pragma once

#include <functional>
#include <vector>

#include "../core/math.h"
#include "../net/protocol.h"
#include "../physics/physics_world.h"

namespace vern {

enum Hand { kLeft = 0, kRight = 1 };

struct HandInput {
    bool tracked = false;
    Pose pose;            // tracking space, OpenXR grip pose
    float grip = 0;       // 0 open, 1 fully squeezed
    float trigger = 0;
};

struct PlayerInput {
    Pose head;            // tracking space, midway between the eyes
    HandInput hands[2];
    float moveX = 0, moveY = 0;  // left stick: right, forward
    float turn = 0;              // right stick: right is positive
    bool jump = false;           // buttons: true while held down
    bool stance = false;
    bool sprint = false;
    bool mute = false;
};

enum class Stance { Stand, Crouch, Prone };

struct HandState {
    bool tracked = false;
    Pose pose;              // world space
    float grip = 0, trigger = 0;
    BodyId held = kNoBody;
    bool climbing = false;
    float buzz = 0;         // haptic strength requested this frame, 0 to 1
};

class Player {
public:
    void spawn(Vec3 feet, float yaw, PhysicsWorld& physics, const std::vector<Solid>& solids);
    // `mayGrab` can refuse an object, for example one in another player's hand.
    // The hand then keeps reaching for it until it is free or the grip opens.
    using MayGrab = std::function<bool(BodyId)>;
    void update(const PlayerInput& input, float dt, PhysicsWorld& physics, const MayGrab& mayGrab = {});
    void takeAway(BodyId body);  // someone else got it first

    Pose rig() const { return {origin_, yawRotation(yaw_)}; }
    Pose head() const { return head_; }
    const HandState& hand(int i) const { return hands_[i]; }
    Vec3 feet() const { return feet_; }
    Vec3 velocity() const { return velocity_; }
    Stance stance() const { return stance_; }
    bool onGround() const { return onGround_; }
    const std::vector<WorldSound>& sounds() const { return sounds_; }  // made this frame
    bool climbing() const { return hands_[0].climbing || hands_[1].climbing || vaultTime_ >= 0; }

private:
    struct Grip {                // private half of HandState
        bool squeezed = false;
        bool reaching = false;   // wants an object it may not have yet
        Vec3 anchor;             // climbing: the point in the world the hand holds
        float pulledFrom = 0;    // climbing: hand height (tracking space) at the grab
        const Solid* ledge = nullptr;
        Pose objectInHand;       // holding: object relative to the hand
        Vec3 trail[6];           // recent hand positions, for throwing
        float trailDt[6] = {};
    };

    void updateStance(const PlayerInput& input, float dt);
    void updateTurn(const PlayerInput& input);
    void placeHands(const PlayerInput& input);
    void updateGrips(float dt, PhysicsWorld& physics, const MayGrab& mayGrab);
    void letGo(int i, PhysicsWorld& physics, bool thrown);
    void carry(float dt, PhysicsWorld& physics);
    const Solid* findHold(Vec3 point, bool* ladder) const;
    bool updateVault(const PlayerInput& input, float dt, PhysicsWorld& physics);
    void tryStartVault(const PlayerInput& input, PhysicsWorld& physics);
    void placeRig(const PlayerInput& input, float dt, PhysicsWorld& physics, bool smoothFeet);
    Vec3 headOffset(const PlayerInput& input) const;

    std::vector<Solid> solids_;
    std::vector<WorldSound> sounds_;
    float falling_ = 0;      // downward speed last frame
    Vec3 origin_;
    float yaw_ = 0;
    Vec3 feet_;              // where the collision capsule stands
    float shownFeetY_ = 0;   // smoothed, so kerbs do not jolt the view
    Vec3 velocity_;          // from the stick, horizontal
    Pose head_;
    HandState hands_[2];
    Grip grips_[2];
    int lastClimbHand_ = 0;

    Stance stance_ = Stance::Stand;
    float stanceDrop_ = 0;   // how far the view is lowered by the crouch button
    float stanceHeld_ = -1;  // seconds the button has been down, -1 when up
    bool turnReady_ = true, jumpWasDown_ = false, sprintWasDown_ = false, sprinting_ = false;
    bool onGround_ = true;
    bool firstFrame_ = true;

    float vaultTime_ = -1;
    Vec3 vaultFrom_, vaultTo_;

    float heavyYaw_ = 0;     // two-handed carry: starting angle between the hands
    Quat heavyRotation_;
    bool heavyActive_ = false;
};

}  // namespace vern
