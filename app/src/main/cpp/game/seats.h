// Every seat in every vehicle, by number.
#pragma once

#include "../core/math.h"
#include "../physics/tank_spec.h"
#include "props.h"

namespace vern {

enum class Seat : uint8_t {
    None = 0,
    Driver = 1, Passenger = 2, RearLeft = 3, RearRight = 4,           // jeep
    Pilot = 5, CoPilot = 6, CabinLeft = 7, CabinRight = 8,            // helicopter
    TankDriver = 9, Gunner = 10, Loader = 11,                         // tank
};
inline constexpr int kSeats = 11;
inline bool inHelicopter(Seat s) { return s >= Seat::Pilot && s <= Seat::CabinRight; }
inline bool inTank(Seat s) { return s >= Seat::TankDriver; }
inline bool inTurret(Seat s) { return s >= Seat::Gunner; }
inline bool atControls(Seat s) { return s == Seat::Driver || s == Seat::Pilot || s == Seat::TankDriver; }
inline size_t vehicleOf(Seat s) { return inTank(s) ? kTank : inHelicopter(s) ? kHeli : kJeep; }  // its place among the props
// Who runs it? None for a car that nobody drives.
inline Seat driverOf(size_t prop) { return prop == kJeep ? Seat::Driver : prop == kHeli ? Seat::Pilot : prop == kTank ? Seat::TankDriver : Seat::None; }
// Vehicles with an engine that can be shot to pieces: 0 the jeep, 1 the helicopter, 2 the tank. -1 for anything else.
inline constexpr int kMotors = 3;
inline int motorOf(size_t prop) { return prop == kJeep ? 0 : prop == kHeli ? 1 : prop == kTank ? 2 : -1; }

// Everything about a person in a seat is measured in the seat's own space: the
// vehicle, or for the two in the tank's turret, the turret.
inline Pose seatFrame(Seat s, float turretYaw) { return inTurret(s) ? tank::turretPose(turretYaw) : Pose{}; }

Vec3 seatEyes(Seat seat);     // where a seated person's eyes are
Vec3 seatCushion(Seat seat);
float seatFloor(Seat seat);   // what their feet rest on
// These two are in the vehicle's space for every seat.
Vec3 seatHandle(Seat seat);   // grab this to get in
Vec3 seatExit(Seat seat);     // where you step out to
inline constexpr float kCarFloor = 0.56f;  // the same in the jeep and the helicopter

struct DriverHand {
    bool tracked = false, gripping = false;
    Pose pose;  // in the seat's space
};

}  // namespace vern
