// The tank as people use it: two levers for the driver, a handle and a trigger for the
// gunner, shells to load by hand, and looks. How it moves is up to physics/.
//
// It is closed all round. The driver looks out through a window in the front plate, the
// gunner through one beside the gun, and the loader through the cupola on the roof.
#pragma once

#include "../net/protocol.h"
#include "../physics/physics_world.h"
#include "../physics/tank_spec.h"
#include "../render/draw_list.h"
#include "seats.h"

namespace vern {

struct TrackCommand { float left = 0, right = 0; };  // metres per second

class Tank {
public:
    // A hand on a lever has full say over its track. With neither held, the thumbstick drives.
    // Speed and turning both build up and die away smoothly. `power` is less when damaged.
    TrackCommand driveWith(const DriverHand hands[2], float stickX, float stickY, float power, float dt);
    // How it really moves, metres and radians per second: against a wall the tracks do not run on ahead.
    void feel(float speed, float turn) {
        speed_ = clampf(speed_, speed - 1.6f, speed + 1.6f);
        turn_ = clampf(turn_, turn - 0.40f, turn + 0.40f);
    }
    TrackCommand rollOut(float dt);      // nobody drives: it slows to a stop
    float effort() const { return effort_; }  // how hard the engine works, 0 to 1
    // The gunner's handle: move your hand sideways to turn, up and down to raise and lower. Changes the aim.
    void aimWith(const DriverHand hands[2], float stickX, float stickY, bool works, float dt, float* yaw, float* pitch);
    void letGo();

    bool holding(int hand) const { return grabs_[hand].what != Held::Nothing; }
    Pose handOnControl(int hand) const;  // in the seat's space
    float buzz(int hand) const { return grabs_[hand].buzz; }
    float lever(int side) const { return lever_[side]; }
    float turning() const { return turning_; }  // how hard the turret motor works, 0 to 1

    struct Look {
        bool occupied[kSeats + 1] = {};
        bool inside = false;      // near enough to look inside
        bool shells = true;       // more on the rack
        float health = 1;
        float ground[2][tank::kWheels] = {};  // how far each wheel's spring is out
    };
    void draw(DrawList& out, Pose pose, const TankNet& state, const Look& look, float dt);
    void fired() { recoil_ = 1; }
    float recoil() const { return recoil_; }

    static Pose leverPose(int side, float at);      // in the driver's space
    static Pose handlePose(float x, float y);       // in the turret's space
    static constexpr Vec3 kBreechAt{0, tank::kTrunnion.y + 0.02f, tank::kTrunnion.z + tank::kBreech + 0.12f};  // push a shell in here
    static bool atRack(Vec3 inTurret);              // is a hand at the shells?

private:
    enum class Held : uint8_t { Nothing, LeftLever, RightLever, Handle };
    struct Grab {
        Held what = Held::Nothing;
        bool wasGripping = true;
        Vec3 from;            // where the hand was
        float at = 0;         // and the lever
        Pose onControl;
        float buzz = 0;
    };
    Grab grabs_[2];
    TrackCommand ramp(float speed, float turn, float dt);
    float speed_ = 0, turn_ = 0, turnPush_ = 0, effort_ = 0;   // of the tank; smoothed
    float handSmooth_[2] = {}, aimX_ = 0, aimY_ = 0;
    float lever_[2] = {}, handleX_ = 0, handleY_ = 0, turning_ = 0;
    float rolled_[2] = {}, recoil_ = 0;
};

// A shell standing on its base at the origin, pointing up.
void drawShell(DrawList& out, Pose at, bool caseOnly);

}  // namespace vern
