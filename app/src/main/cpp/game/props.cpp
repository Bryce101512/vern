#include "props.h"

#include "blast.h"

#include <cmath>

namespace vern {

Pose tankPlace(bool match) { return match ? Pose{{15.0f, 0.02f, -131.0f}, yawRotation(1.5708f)} : Pose{{-2.6f, 0.02f, 16.0f}, yawRotation(3.14159f)}; }

const std::vector<PropSpec>& ravenCityProps() {
    static const std::vector<PropSpec> props = [] {
        const float top = kTableHi.y;
        const auto at = [](PropKind k, Vec3 p, float yaw) { return PropSpec{k, {p, yawRotation(yaw)}}; };
        const auto lying = [](PropKind k, Vec3 p) { return PropSpec{k, {p, yawRotation(1.5708f) * Quat{0, 0, 0.70710678f, 0.70710678f}}}; };
        std::vector<PropSpec> all{
            at(PropKind::AmmoBox, {-2.08f, top + 0.10f, -2.25f}, 0.15f),
            at(PropKind::Can, {-1.72f, top + 0.062f, -2.12f}, 0),
            at(PropKind::Can, {-1.60f, top + 0.062f, -2.30f}, 1),
            at(PropKind::Can, {-1.48f, top + 0.062f, -2.10f}, 2),
            at(PropKind::Bottle, {-1.30f, top + 0.125f, -2.32f}, 0),
            at(PropKind::Ball, {-1.14f, top + 0.05f, -2.15f}, 0),
            at(PropKind::Crate, {-3.0f, 0.25f, -4.2f}, 0.10f),
            at(PropKind::Crate, {-2.35f, 0.25f, -4.35f}, -0.15f),
            at(PropKind::Crate, {-2.72f, 0.755f, -4.25f}, 0.30f),
            at(PropKind::AmmoBox, {-1.85f, 0.10f, -3.75f}, 0.7f),
            at(PropKind::Jeep, {0.05f, 0.02f, -9.6f}, 0),
            at(PropKind::Wrench, {-1.62f, top + 0.02f, -2.49f}, 0.1f),
            at(PropKind::Wrench, {39.2f, 0.90f, 76.35f}, 0.4f),          // in the garage
            at(PropKind::Ball, {38.5f, 0.94f, 76.5f}, 0),
            at(PropKind::Crate, {41.0f, 0.28f, -8.0f}, 0.2f),            // warehouse
            at(PropKind::Crate, {41.7f, 0.28f, -8.3f}, -0.1f),
            at(PropKind::Crate, {41.3f, 0.79f, -8.1f}, 0.5f),
            at(PropKind::AmmoBox, {232.0f, 0.13f, 0.0f}, 0.3f),          // motor pool at the base
            at(PropKind::AmmoBox, {232.5f, 0.13f, 0.4f}, 1.1f),
            // Parked cars. Crash into them.
            at(PropKind::Sedan, {3.35f, 0.01f, 9.5f}, 0),
            at(PropKind::Sedan, {-3.35f, 0.01f, 30.0f}, 3.1416f),
            at(PropKind::Sedan, {3.35f, 0.01f, 24.5f}, 0),
            at(PropKind::Sedan, {-3.35f, 0.01f, -27.0f}, 3.1416f),
            at(PropKind::Sedan, {3.35f, 0.01f, -57.0f}, 0),
            at(PropKind::Sedan, {-24.0f, 0.01f, -37.1f}, 1.5708f),
            at(PropKind::Sedan, {15.0f, 0.01f, -44.9f}, -1.5708f),
            at(PropKind::Sedan, {-3.35f, 0.01f, -84.0f}, 3.1416f),
            at(PropKind::Sedan, {3.35f, 0.01f, -150.0f}, 0),
            at(PropKind::Helicopter, kHelipad + Vec3{0, 0.03f, 0}, 0),
            // On the gun table to the left of the start, lying on their sides, grips toward you.
            lying(PropKind::Rifle, {-4.0f, 0.93f, 1.40f}),
            lying(PropKind::Rifle, {-4.0f, 0.93f, 1.72f}),
            lying(PropKind::Rifle, {-4.0f, 0.93f, 2.04f}),
            lying(PropKind::Shotgun, {-4.0f, 0.93f, 2.36f}),
            lying(PropKind::Shotgun, {-4.0f, 0.93f, 2.66f}),
            lying(PropKind::Pistol, {-3.85f, 0.925f, 2.98f}),
            lying(PropKind::Pistol, {-3.85f, 0.925f, 3.24f}),
            lying(PropKind::Pistol, {-3.85f, 0.925f, 3.50f}),
            // And at the base, in the motor pool.
            lying(PropKind::Rifle, {236.4f, 0.93f, -1.00f}),
            lying(PropKind::Rifle, {236.4f, 0.93f, -0.65f}),
            lying(PropKind::Shotgun, {236.4f, 0.93f, -0.30f}),
            lying(PropKind::Pistol, {236.5f, 0.925f, 0.05f}),
            // Rocket launchers: here, at the base, and on the sandbags at the flag in the middle.
            lying(PropKind::Launcher, {-4.0f, 0.96f, 4.15f}),
            lying(PropKind::Launcher, {236.4f, 0.96f, -1.68f}),
            lying(PropKind::Launcher, {5.4f, 1.11f, -125.4f}),
            lying(PropKind::Launcher, {-5.4f, 1.11f, -136.6f}),
            {PropKind::Tank, tankPlace(false)},
        };
        for (int i = 0; i < 8 * kGrenadesEach; ++i)  // out of sight until somebody takes one from their chest
            all.push_back(at(i % kGrenadesEach == kGrenadesEach - 1 ? PropKind::SmokeGrenade : PropKind::Frag, {-690.0f + 0.6f * float(i), 150, -690}, 0));
        return all;
    }();
    return props;
}

Vec3 propHalfSize(PropKind kind) {
    switch (kind) {
        case PropKind::Crate: return {0.25f, 0.25f, 0.25f};
        case PropKind::AmmoBox: return {0.15f, 0.095f, 0.085f};
        case PropKind::Can: return {0.034f, 0.060f, 0.034f};
        case PropKind::Bottle: return {0.036f, 0.120f, 0.036f};
        case PropKind::Ball: return {0.048f, 0.048f, 0.048f};
        case PropKind::Jeep: return {0.80f, 0.50f, 1.95f};
        case PropKind::Wrench: return {0.135f, 0.014f, 0.026f};
        case PropKind::Sedan: return {0.85f, 0.70f, 2.15f};
        case PropKind::Helicopter: return {0.95f, 1.2f, 4.0f};
        case PropKind::Pistol: case PropKind::Rifle: case PropKind::Shotgun: case PropKind::Launcher: return gunSpec(gunOf(kind)).half;
        case PropKind::Tank: return {1.43f, 1.0f, 2.62f};
        case PropKind::Frag: return {0.034f, 0.034f, 0.034f};
        case PropKind::SmokeGrenade: return {0.030f, 0.062f, 0.030f};
    }
    return {0.1f, 0.1f, 0.1f};
}

BodyId addPropBody(PhysicsWorld& physics, const PropSpec& spec) {
    const Vec3 half = propHalfSize(spec.kind);
    switch (spec.kind) {
        case PropKind::Crate: return physics.addBox(half, spec.home, 11.0f);
        case PropKind::AmmoBox: return physics.addBox(half, spec.home, 4.0f);
        case PropKind::Can: return physics.addCylinder(half.x, half.y, spec.home, 0.35f);
        case PropKind::Bottle: return physics.addCylinder(half.x, half.y, spec.home, 0.5f);
        case PropKind::Ball: return physics.addSphere(half.x, spec.home, 0.25f);
        case PropKind::Jeep: return physics.addJeep(spec.home);
        case PropKind::Wrench: return physics.addBox(half, spec.home, 0.8f);
        case PropKind::Sedan: return physics.addSedan(spec.home);
        case PropKind::Helicopter: return physics.addHelicopter(spec.home);
        case PropKind::Tank: return physics.addTank(spec.home);
        case PropKind::Pistol: case PropKind::Rifle: case PropKind::Shotgun: case PropKind::Launcher: return physics.addGun(half, spec.home, gunSpec(gunOf(spec.kind)).mass);
        case PropKind::Frag: case PropKind::SmokeGrenade: {
            const BodyId body = spec.kind == PropKind::Frag ? physics.addSphere(half.x, spec.home, 0.40f) : physics.addCylinder(half.x, half.y, spec.home, 0.45f);
            physics.passPeople(body);
            physics.setMotion(body, true, false);
            return body;
        }
    }
    return kNoBody;
}

bool propIsLost(Vec3 p) { return p.y < -5.0f || std::fabs(p.x) > 700.0f || std::fabs(p.z) > 700.0f; }

}  // namespace vern
