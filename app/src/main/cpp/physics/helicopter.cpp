#include "helicopter.h"

#include <algorithm>
#include <cmath>

#include "heli_spec.h"
#include "physics_world.h"

namespace vern {
namespace {
constexpr float kGravity = 9.81f;
constexpr float kCeiling = 140.0f;  // the air gets too thin above this
constexpr float kEdge = 600.0f;     // strong wind blows you back at the edge of the map
}

float skidHeight(const PhysicsWorld& physics, Pose p) {
    float least = 400;
    for (const Vec3& v : {Vec3{0, 0, 0}, Vec3{-heli::kSkidX, 0, -1.4f}, Vec3{heli::kSkidX, 0, -1.4f}, Vec3{-heli::kSkidX, 0, 1.4f}, Vec3{heli::kSkidX, 0, 1.4f}}) {
        const Vec3 foot = (p * Pose{v, {}}).position;
        const float top = std::max((p * Pose{v + Vec3{0, 0.6f, 0}, {}}).position.y, foot.y + 0.1f);  // also right when lying on its side
        least = std::min(least, physics.raycast({foot.x, top, foot.z}, {0, -1, 0}, 400, true) - (top - foot.y));
    }
    return std::max(0.0f, least);
}

HeliControls HeliFlight::comeDown(Pose pose, Vec3 velocity, float height) {
    const Vec3 drift = rotate(conjugate(yawRotation(yawOf(pose.rotation))), velocity);
    HeliControls c;
    c.engine = c.assist = true;
    c.right = clampf(-drift.x * 0.075f, -0.6f, 0.6f);
    c.forward = clampf(drift.z * 0.075f, -0.6f, 0.6f);
    const float sink = clampf(0.6f + height * 0.35f, 0.6f, 5.0f);
    const float cushion = 0.10f * clampf(1 - height / heli::kRotorRadius, 0, 1);  // or it would float just above the ground
    c.lift = clampf(kHoverLift - cushion + (-sink - velocity.y) * 0.18f, 0, 1);
    return c;
}

HeliFlight::Push HeliFlight::work(const HeliControls& c, const HeliHealth& health, Pose pose, Vec3 velocity, Vec3 spin, float height, float dt) {
    const Vec3 up = rotate(pose.rotation, {0, 1, 0}), right = rotate(pose.rotation, {1, 0, 0}), nose = rotate(pose.rotation, {0, 0, -1});
    const Quat heading = yawRotation(yawOf(pose.rotation));
    const Vec3 ahead = rotate(heading, {0, 0, -1}), aside = rotate(heading, {1, 0, 0});
    const float climb = dot(velocity, up), forward = dot(velocity, nose), slip = dot(velocity, right);
    const float lift = clampf(c.lift, 0, 1);
    // Air coming down through the blades. Pull the nose up at speed and it comes from
    // below instead, hard: the blades bite, which is what throws it up into a loop.
    const float across = dot(flat(velocity), up);
    const float inflow = velocity.y * up.y + (across > 0 || c.assist ? 0.18f : 0.34f) * across;

    // The engine turns the rotor. Without it, air rushing up through the blades
    // in a steep descent keeps them going, which is how you land one with a dead engine.
    if (!health.rotor) rotor = std::max(0.0f, rotor - dt * 0.6f);
    else if (c.engine && health.engine > 0.06f) {
        const float most = 0.62f + 0.38f * clampf(health.engine * 1.5f, 0, 1);
        rotor += clampf(most - rotor, -0.25f * dt, dt / 7.0f);
    } else {
        rotor += dt * (0.11f * clampf(-inflow / 9.0f, 0, 1.3f) * (1 - lift) - 0.035f - 0.16f * lift * rotor);
        if (height < 0.3f) rotor -= dt * 0.05f;  // brake
        rotor = clampf(rotor, 0, 1.08f);
    }
    const float power = rotor * rotor;

    // Lift.
    float air = inflow > 0 ? 1 - std::min(inflow / 16.0f, 0.9f) : 1 + std::min(-inflow / 8.0f, 1.8f);
    air *= 1 + 0.13f * smooth01((length(flat(velocity)) - 5) / 12);                        // cleaner air once moving
    air *= 1 + 0.20f * clampf(1 - height / heli::kRotorRadius, 0, 1);                      // cushion near the ground
    air *= 1 - smooth01((pose.position.y - kCeiling) / 60);
    // Coming straight down with power on, it sinks into its own downwash and the
    // blades lose their bite. More power makes no difference: fly out sideways.
    const float trap = c.assist || height < 2 || !c.engine || health.engine < 0.06f ? 0 : smooth01((-inflow - 4.0f) / 2.5f) * (1 - smooth01((length(flat(velocity)) - 5) / 6)) * smooth01((lift - 0.25f) / 0.15f);
    shake = mixf(shake, trap * power, easing(9, dt));
    air = mixf(air, 0.62f, shake);
    load = health.rotor ? power * (0.06f + 1.74f * lift) * air : 0;
    Push p;
    p.linear = up * (kGravity * load);

    // Drag: slippery forwards, like a barn door sideways.
    const auto drag = [](float v, float thick) { return -v * (0.018f + thick * std::fabs(v)); };
    p.linear = p.linear + nose * drag(forward, 0.0021f) + right * drag(slip, 0.0075f) + up * drag(climb, 0.0045f);
    for (float* at : {&pose.position.x, &pose.position.z}) {
        const float out = std::fabs(*at) - kEdge;
        if (out > 0) (at == &pose.position.x ? p.linear.x : p.linear.z) -= std::copysign(std::min(out * 0.25f, 16.0f), *at);
    }

    // Lean where the stick points. On the ground the skids hold it level until it is nearly flying.
    const float grip = power * (height > 0.35f ? 1.0f : clampf((load - 0.55f) / 0.4f, 0, 1));
    const float around = dot(spin, up);
    const Vec3 tumble = spin - up * around;
    if (c.assist) {
    const Vec3 wanted = normalize(Vec3{0, 1, 0} + ahead * std::tan(clampf(c.forward, -1, 1) * 0.50f) + aside * std::tan(clampf(c.right, -1, 1) * 0.55f));
    Vec3 tip = cross(up, wanted);
    if (dot(up, wanted) < 0) tip = length(tip) > 0.05f ? normalize(tip) : nose;  // upside down: any way round will do
    Vec3 lean = tip * 11.0f - tumble * 5.5f;
    if (length(lean) > 5) lean = normalize(lean) * 5.0f;
    p.angular = lean * grip - tumble * 0.15f;
    } else {
        // A ton and a half does not start or stop turning at once, least of all nose over tail.
        const auto heavy = [&](Vec3 axis, float rate, float quick, float most) { return axis * clampf((rate - dot(tumble, axis)) * quick, -most, most); };
        Vec3 twist = heavy(nose, clampf(c.right, -1, 1) * kRollRate, 3.6f, 8.5f) + heavy(right, -clampf(c.forward, -1, 1) * kPitchRate, 2.7f, 5.5f);
        // The tail is a weathervane: at speed the air swings the nose toward where it is going.
        twist = twist + right * clampf(0.0085f * climb * std::max(forward, 0.0f), -2.2f, 2.2f);
        wobble_ += dt;
        const Vec3 judder = (right * std::sin(wobble_ * 23) + nose * std::sin(wobble_ * 17 + 1)) * (5.0f * shake);
        p.angular = (twist + judder) * grip - tumble * 0.15f;
    }

    // Turning: pedals at low speed; at speed it turns into the bank and weathervanes.
    const float fast = smooth01((forward - 7) / 9), bank = clampf(dot(up, aside), -0.8f, 0.8f);
    float want = -c.turn * mixf(1.5f, 0.7f, fast) - fast * slip * 0.035f;
    if (c.assist) want -= fast * kGravity * bank / std::max(forward, 9.0f);
    else want -= 0.7f * (lift - kHoverLift) * power;  // power twists the body: hold it straight with the pedals
    if (health.tail) p.angular = p.angular + up * (clampf((want - around) * 4.0f, -3.5f, 3.5f) * grip);
    else p.angular = p.angular + up * ((2.9f * load - 0.45f * around) * clampf(height * 2, 0, 1));  // nothing stops it spinning now
    return p;
}

}  // namespace vern
