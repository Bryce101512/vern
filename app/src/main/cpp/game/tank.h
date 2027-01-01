// The tank as people use it: two levers for the driver, a handle and a trigger for the
// gunner, shells to load by hand, and looks. How it moves is up to physics/.
//
// The turret is open above, like some real ones were. That is how its crew see out,
// and why a grenade thrown in is a serious matter.
#pragma once

#include "../net/protocol.h"
#include "../physics/physics_world.h"
#include "../physics/tank_spec.h"
#include "../render/draw_list.h"
#include "car_skin.h"
#include "seats.h"

namespace vern {

struct TrackCommand { float left = 0, right = 0, brake = 1; };

class Tank {
public:
    // A hand on a lever has full say over its track. With neither held, the thumbstick drives.
    TrackCommand driveWith(const DriverHand hands[2], float stickX, float stickY, float dt);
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
        bool inside = false;      // our own eyes are in it: draw what only the crew sees
        bool shells = true;       // more on the rack
        float health = 1;
        float ground[2][tank::kWheels] = {};  // how far each wheel's spring is out
    };
    void draw(DrawList& out, Pose pose, const TankNet& state, const CarSkin& skin, uint8_t slot, const Look& look, float dt);
    void fired() { recoil_ = 1; }
    float recoil() const { return recoil_; }

    static Pose leverPose(int side, float at);      // in the driver's space
    static Pose handlePose(float x, float y);       // in the turret's space
    static constexpr Vec3 kBreechAt{0, tank::kTrunnion.y + 0.02f, tank::kTrunnion.z + tank::kBreech + 0.10f};  // push a shell in here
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
    float lever_[2] = {}, handleX_ = 0, handleY_ = 0, turning_ = 0;
    float rolled_[2] = {}, recoil_ = 0;
};

// A shell standing on its base at the origin, pointing up.
void drawShell(DrawList& out, Pose at, bool caseOnly);

}  // namespace vern
