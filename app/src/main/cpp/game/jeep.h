// The jeep as people use it: seats, the steering wheel you turn with your
// hands, gear, dashboard and looks. How it moves is up to physics/.
#pragma once

#include "../net/protocol.h"
#include "../physics/physics_world.h"
#include "../render/draw_list.h"
#include "car_skin.h"
#include "seats.h"

namespace vern {

struct DriveCommand { float throttle = 0, steer = 0, brake = 0, handbrake = 0; };

class Jeep {
public:
    // Turns hands, triggers and buttons into what the car should do.
    DriveCommand driveWith(const DriverHand hands[2], float gas, float brake, float stick, bool handbrake, float speed, float slip, float dt);
    void leaveDriver();        // lets go of everything
    void toggleGear(float speed);

    bool holdingWheel(int hand) const { return grabs_[hand].on; }
    Pose handOnWheel(int hand) const;    // where a gripping hand should be drawn, in the car's space
    float wheelBuzz(int hand) const { return grabs_[hand].buzz; }
    float wheelAngle() const { return wheel_; }  // radians, clockwise is positive
    void setWheelAngle(float a) { wheel_ = a; spin_ = 0; }
    bool reverse() const { return reverse_; }

    // `state` is what everyone can see of the car; `pose` is where to draw it.
    // `metal` is its bodywork, `skin` the sheet metal made from it.
    void draw(DrawList& out, Pose pose, const VehicleNet& state, const SoftBody& metal, const CarSkin& skin, float speed, bool occupied[kSeats + 1], bool lights, float dt);

    static Pose wheelPose(float angle);  // steering wheel in the car's space: +Z along the column toward the driver
    static constexpr float kWheelRadius = 0.190f;

private:
    struct Grab {
        bool on = false, wasGripping = true;
        float angle = 0;      // last direction of the hand around the wheel
        Pose onWheel;         // hand relative to the turning wheel
        float buzz = 0;
    };
    Grab grabs_[2];
    float wheel_ = 0, spin_ = 0;
    bool reverse_ = false;
    float gas_ = 0, brake_ = 0;
    float roll_ = 0;          // how far the road wheels have rolled, for drawing
    bool atLock_ = false;
};

// A parked car. `slot` is its place in DrawList::cars.
void drawHatch(DrawList& out, uint8_t slot, Pose pose, const SoftBody& metal, const CarSkin& skin, Vec3 paint, bool lights);

}  // namespace vern
