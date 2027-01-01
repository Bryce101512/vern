#include "blast.h"

#include <algorithm>
#include <cmath>

#include "../physics/tank_spec.h"
#include "hit_test.h"

namespace vern {
namespace {

constexpr BlastSpec kBlasts[] = {
    {2.2f, 9.0f, 130, 9.0f, 1.9f, 0.20f, 0.30f},   // grenade
    {2.6f, 8.0f, 170, 11.0f, 4.2f, 0.55f, 0.62f},  // rocket
    {3.4f, 11.0f, 220, 14.0f, 6.0f, 0.80f, 1.0f},  // tank shell
};

// Centre of something, for the push it gets.
Vec3 middleOf(const PhysicsWorld& physics, BodyId body, PropKind kind) {
    const Pose p = physics.pose(body);
    return isCar(kind) ? (p * Pose{physics.carModel(body).centre, {}}).position : p.position;
}

}  // namespace

const BlastSpec& blastSpec(BlastKind kind) { return kBlasts[size_t(kind)]; }

float blastShare(const BlastSpec& s, float distance) {
    const float t = clampf((s.reach - distance) / (s.reach - s.deadly), 0, 1);
    return t * std::sqrt(t);
}

bool blastProp(PhysicsWorld& physics, BodyId body, PropKind kind, const BlastNet& b) {
    const BlastSpec& spec = blastSpec(b.kind);
    const bool car = isCar(kind);
    const Vec3 from = b.position + Vec3{0, 0.12f, 0}, way = middleOf(physics, body, kind) - from;
    // A car is big: measure to its nearest metal.
    const float far = car ? physics.metalDistance(body, b.position) : length(way);
    if (far > spec.reach) return false;
    const float sight = length(way) - (car ? 1.2f : 0.15f);
    if (sight > 0.3f && physics.raycast(from, way, sight, true) < sight) return false;
    const float share = blastShare(spec, far + (car ? spec.deadly * 0.6f : 0));
    if (share < 0.01f) return true;
    const Vec3 along = normalize(way + Vec3{0, 0.35f + 0.25f * length(way), 0});
    if (!car) {
        const float spin = 9 * share;
        physics.setVelocity(body, physics.velocity(body) + along * (spec.shove * share), physics.spin(body) + Vec3{along.z * spin, spin * 0.4f, -along.x * spin});
        return true;
    }
    physics.dent(body, b.position, spec.dent * share);
    const CarModel& model = physics.carModel(body);
    // Pushed where the blast reaches it, so it lurches round as well.
    const Vec3 at = mix(middleOf(physics, body, kind), b.position, 0.30f);
    physics.push(body, at, along * (model.mass * spec.carShove * share * (kind == PropKind::Tank ? 0.10f : 1.0f)));  // a tank only rocks
    return true;
}

float blastWear(const PhysicsWorld& physics, BodyId body, const BlastNet& b, bool struck) {
    const BlastSpec& spec = blastSpec(b.kind);
    return struck ? spec.wear : spec.wear * 0.7f * clampf(1 - physics.metalDistance(body, b.position) / 4.0f, 0, 1);
}

bool insideTurret(Pose tank, Vec3 at) {
    const Vec3 p = (inverse(tank) * Pose{at, {}}).position - tank::kTurret;
    return std::fabs(p.x) < tank::kHalfTurret && std::fabs(p.z) < tank::kHalfTurret && p.y > -0.1f && p.y < tank::kWall + 0.3f;
}

float tankWear(Pose tank, const BlastNet& b, bool struck) {
    const Vec3 p = (inverse(tank) * Pose{b.position, {}}).position;
    const float power = b.kind == BlastKind::Grenade ? 0.25f : b.kind == BlastKind::Rocket ? 1.0f : 1.35f;
    if (insideTurret(tank, b.position)) return 0.45f * power;
    if (!struck) return b.kind != BlastKind::Grenade && std::fabs(p.x) < 3.2f && std::fabs(p.z) < 4.2f && p.y < 3 ? 0.06f : 0;
    // Which face is it nearest to?
    const float side = std::fabs(p.x) - tank::kHalfWide, front = -p.z - tank::kHalfLong, back = p.z - tank::kHalfLong;
    if (back > side && back > -0.35f) return 0.60f * power;
    if (front > side && front > -0.75f) return 0.10f * power;
    if (p.y > tank::kDeck + 0.05f) return (-p.z > std::fabs(p.x) ? 0.15f : 0.35f) * power;  // turret
    return 0.36f * power;
}

float cloudStrength(float age, float left) { return smooth01(clampf(age / 3.5f, 0, 1)) * smooth01(clampf(left / 5.0f, 0, 1)); }

bool cloudHides(Vec3 from, Vec3 to, Vec3 cloud, float strength) {
    if (strength < 0.35f) return false;
    const Vec3 middle = cloud + Vec3{0, 1.2f, 0};
    float share;
    return passes(from, to, middle, middle, kCloudRadius * 0.80f * strength, &share);
}

}  // namespace vern
