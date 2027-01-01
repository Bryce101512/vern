// Every seat in every vehicle, by number.
#pragma once

#include "../core/math.h"
#include "props.h"

namespace vern {

enum class Seat : uint8_t {
    None = 0,
    Driver = 1, Passenger = 2, RearLeft = 3, RearRight = 4,           // jeep
    Pilot = 5, CoPilot = 6, CabinLeft = 7, CabinRight = 8,            // helicopter
};
inline constexpr int kSeats = 8;
inline bool inHelicopter(Seat s) { return s >= Seat::Pilot; }
inline bool atControls(Seat s) { return s == Seat::Driver || s == Seat::Pilot; }
inline size_t vehicleOf(Seat s) { return inHelicopter(s) ? kHeli : kJeep; }  // its place among the props

// Places in the vehicle's own space.
Vec3 seatEyes(Seat seat);     // where a seated person's eyes are
Vec3 seatCushion(Seat seat);
Vec3 seatHandle(Seat seat);   // grab this to get in
Vec3 seatExit(Seat seat);     // where you step out to
inline constexpr float kCarFloor = 0.56f;  // the same in both

struct DriverHand {
    bool tracked = false, gripping = false;
    Pose pose;  // in the vehicle's space
};

}  // namespace vern
