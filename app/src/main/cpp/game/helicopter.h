// The helicopter as people use it: the stick and lever you hold, the help it
// gives when you let go, instruments and looks. How it flies is up to physics/helicopter.h.
#pragma once

#include "../net/protocol.h"
#include "../physics/helicopter.h"
#include "../render/draw_list.h"
#include "car_skin.h"
#include "seats.h"

namespace vern {

struct FlightState {
    Vec3 velocity;      // in the world
    Pose pose;
    float height = 0;   // of the skids above whatever is below
};

class Helicopter {
public:
    // Turns hands and thumbsticks into controls. A hand on the stick or the lever has
    // full say over it. In training, what nobody holds is looked after: it levels out,
    // stops and keeps its height. Otherwise it simply carries on with whatever it was doing.
    HeliControls flyWith(const DriverHand hands[2], float stickX, float stickY, float turnX, float turnY, const FlightState& state, float dt);
    void leavePilot();
    bool training() const { return training_; }
    void setTraining(bool on) { training_ = on; keeping_ = false; }

    bool holding(int hand) const { return grabs_[hand].what != Held::Nothing; }
    Pose handOnControl(int hand) const;
    float buzz(int hand) const { return grabs_[hand].buzz; }
    float lever() const { return lever_; }
    void setLever(float l) { lever_ = l; }

    void draw(DrawList& out, Pose pose, const HeliNet& state, const SoftBody& metal, const CarSkin& skin, const FlightState& flight, bool occupied[kSeats + 1], uint8_t slot, float dt);

    static Pose stickPose(float right, float forward);  // the grip at the top of the stick
    static Pose leverPose(float lift);                  // the grip at the end of the lever
    float bladeAngle() const { return angle_; }

private:
    enum class Held : uint8_t { Nothing, Stick, Lever };
    struct Grab {
        Held what = Held::Nothing;
        bool wasGripping = true;
        Vec3 offset;       // from the hand to where the grip was when taken
        Pose onControl;    // hand relative to the grip
        Quat taken;        // how the hand was held when it took the stick
        float buzz = 0;
    };
    Grab grabs_[2];
    float right_ = 0, forward_ = 0, twist_ = 0, lever_ = 0;
    float keepHeight_ = 0;
    bool keeping_ = false, training_ = false;
    float angle_ = 0, tailAngle_ = 0;
};

}  // namespace vern
