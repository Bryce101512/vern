#include "seats.h"

namespace vern {
namespace {
bool isLeft(Seat s) { return s == Seat::Driver || s == Seat::RearLeft || s == Seat::CoPilot || s == Seat::CabinLeft; }
bool isRear(Seat s) { return s == Seat::RearLeft || s == Seat::RearRight || s == Seat::CabinLeft || s == Seat::CabinRight; }
float seatX(Seat s) { return (isLeft(s) ? -1.0f : 1.0f) * (inHelicopter(s) ? 0.42f : 0.38f); }
}  // namespace

Vec3 seatEyes(Seat s) {
    if (s == Seat::TankDriver) return {-0.50f, 1.22f, -1.20f};
    if (inTurret(s)) return s == Seat::Gunner ? Vec3{-0.58f, 0.42f, -0.52f} : Vec3{0.50f, 1.00f, 0.27f};
    if (inHelicopter(s)) return {seatX(s), isRear(s) ? 1.60f : 1.56f, isRear(s) ? 0.58f : -0.50f};
    return {seatX(s), isRear(s) ? 1.62f : 1.55f, isRear(s) ? 1.02f : 0.16f};
}
float seatFloor(Seat s) { return s == Seat::TankDriver ? 0.48f : s == Seat::Gunner ? tank::kBasket : s == Seat::Loader ? -0.17f : kCarFloor; }
Vec3 seatCushion(Seat s) {
    if (s == Seat::TankDriver) return {-0.50f, 0.56f, -1.14f};
    if (inTurret(s)) return s == Seat::Gunner ? Vec3{-0.58f, -0.32f, -0.46f} : Vec3{0.50f, 0.28f, 0.33f};
    if (inHelicopter(s)) return {seatX(s), isRear(s) ? 0.88f : 0.84f, isRear(s) ? 0.66f : -0.42f};
    return {seatX(s), isRear(s) ? 0.92f : 0.84f, isRear(s) ? 1.10f : 0.24f};
}
Vec3 seatHandle(Seat s) {
    if (inTank(s)) return {s == Seat::Loader ? 1.50f : -1.50f, 1.22f, s == Seat::TankDriver ? -1.30f : 0.40f};
    if (inHelicopter(s)) return {std::copysign(0.84f, seatX(s)), 1.22f, isRear(s) ? 0.90f : -0.14f};
    return {std::copysign(0.83f, seatX(s)), 1.06f, isRear(s) ? 0.92f : -0.12f};
}
Vec3 seatExit(Seat s) {
    if (inTank(s)) return {s == Seat::Loader ? 2.05f : -2.05f, 0.05f, s == Seat::TankDriver ? -1.20f : 0.40f};
    if (inHelicopter(s)) return {std::copysign(1.55f, seatX(s)), 0.05f, isRear(s) ? 0.70f : -0.35f};
    return {std::copysign(1.35f, seatX(s)), 0.05f, isRear(s) ? 0.95f : 0.10f};
}

}  // namespace vern
