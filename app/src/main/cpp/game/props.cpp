#include "props.h"

#include <cmath>

namespace vern {

const std::vector<PropSpec>& ravenCityProps() {
    static const std::vector<PropSpec> props = [] {
        const float top = kTableHi.y;
        const auto at = [](PropKind k, Vec3 p, float yaw) { return PropSpec{k, {p, yawRotation(yaw)}}; };
        return std::vector<PropSpec>{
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
        };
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
    }
    return kNoBody;
}

bool propIsLost(Vec3 p) { return p.y < -5.0f || std::fabs(p.x) > 700.0f || std::fabs(p.z) > 700.0f; }

}  // namespace vern
