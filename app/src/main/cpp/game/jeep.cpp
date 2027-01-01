#include "jeep.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../physics/jeep_spec.h"
#include "../render/text.h"

namespace vern {
namespace {

constexpr Vec3 kHub{-0.38f, 1.10f, -0.43f};  // middle of the steering wheel
constexpr float kRake = -0.56f;              // the column leans back 32 degrees from level

constexpr Paint kBody{0.155f, 0.165f, 0.095f};
constexpr Paint kBodyDark{0.085f, 0.090f, 0.055f};
constexpr Paint kBlack{0.022f, 0.022f, 0.024f};
constexpr Paint kSteelPaint{0.20f, 0.21f, 0.22f};
constexpr Paint kSeatPaint{0.085f, 0.075f, 0.055f};
constexpr Paint kTyre{0.030f, 0.030f, 0.032f};

Quat about(Vec3 axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}

// A hand's place on the steering wheel: direction around it, distance from the rim.
struct OnRim { float angle, fromRim; };
OnRim locate(Vec3 hand) {
    const Vec3 local = rotate(conjugate(about({1, 0, 0}, kRake)), hand - kHub);  // wheel lies in its own XY plane
    const float r = std::hypot(local.x, local.y);
    return {std::atan2(local.y, local.x), std::hypot(r - Jeep::kWheelRadius, local.z)};
}

float seatX(Seat s) { return s == Seat::Driver || s == Seat::RearLeft ? -0.38f : 0.38f; }
bool isRear(Seat s) { return s == Seat::RearLeft || s == Seat::RearRight; }

}  // namespace

Vec3 seatEyes(Seat s) { return {seatX(s), isRear(s) ? 1.62f : 1.55f, isRear(s) ? 1.02f : 0.16f}; }
Vec3 seatCushion(Seat s) { return {seatX(s), isRear(s) ? 0.92f : 0.84f, isRear(s) ? 1.10f : 0.24f}; }
Vec3 seatHandle(Seat s) { return {std::copysign(0.83f, seatX(s)), 1.06f, isRear(s) ? 0.92f : -0.12f}; }
Vec3 seatExit(Seat s) { return {std::copysign(1.35f, seatX(s)), 0.05f, isRear(s) ? 0.95f : 0.10f}; }

Pose Jeep::wheelPose(float angle) {
    // Lean the wheel back, then turn it. Seen from the seat, clockwise is a turn about -Z.
    return {kHub, normalize(about({1, 0, 0}, kRake) * about({0, 0, 1}, -angle))};
}

Pose Jeep::handOnWheel(int hand) const { return wheelPose(wheel_) * grabs_[hand].onWheel; }

void Jeep::leaveDriver() {
    for (Grab& g : grabs_) g = Grab{};
    gas_ = brake_ = 0;
}

void Jeep::toggleGear(float speed) {
    if (std::fabs(speed) < 1.2f) reverse_ = !reverse_;  // as in a real car: stop first
}

DriveCommand Jeep::driveWith(const DriverHand hands[2], float gas, float brake, float stick, bool handbrake, float speed, float slip, float dt) {
    using namespace jeep;
    int holding = 0;
    float turned = 0;
    for (int i = 0; i < 2; ++i) {
        Grab& g = grabs_[i];
        g.buzz = 0;
        const bool gripping = hands[i].tracked && hands[i].gripping;
        const OnRim at = locate(hands[i].pose.position);
        if (!gripping || (g.on && at.fromRim > 0.30f)) g.on = false;  // opened, or pulled right away
        if (gripping && !g.wasGripping && at.fromRim < 0.095f) {
            g.on = true;
            g.angle = at.angle;
            g.buzz = 0.45f;
            // Settle the hand onto the rim, keeping the way it is held.
            Pose held = hands[i].pose;
            held.position = wheelPose(0).position + rotate(wheelPose(0).rotation, Vec3{std::cos(at.angle), std::sin(at.angle), 0} * kWheelRadius);
            g.onWheel = inverse(wheelPose(wheel_)) * held;
        }
        g.wasGripping = gripping;
        if (!g.on) continue;
        turned += -angleDelta(g.angle, at.angle);  // the hand going clockwise turns the wheel clockwise
        g.angle = at.angle;
        ++holding;
    }

    const float before = wheel_;
    if (holding > 0) {
        wheel_ += turned / float(holding);
        spin_ = dt > 0 ? (wheel_ - before) / dt : 0;
    } else {
        // Nobody holds it: the front tyres pull themselves straight, harder the
        // faster you go, which is why a real wheel unwinds after a corner.
        const float pull = clampf(std::fabs(speed) / 5.0f, 0, 1.3f) * (speed < 0 ? 0.5f : 1.0f);
        const float push = std::fabs(stick) > 0.15f ? stick * 7.0f : 0.0f;  // without hands on the wheel the stick turns it
        const float goal = push != 0 ? push : -wheel_ * 2.6f * pull;
        spin_ = mixf(spin_, goal, easing(7.0f, dt));
        wheel_ += spin_ * dt;
    }
    const bool locked = std::fabs(wheel_) >= kMaxWheelTurn;
    wheel_ = clampf(wheel_, -kMaxWheelTurn, kMaxWheelTurn);
    for (Grab& g : grabs_) {
        if (!g.on) continue;
        if (locked && !atLock_) g.buzz = 0.9f;                                   // hit the stop
        else if (slip > 0.35f && speed > 3) g.buzz = std::max(g.buzz, 0.25f * slip);  // tyres letting go
        // Past the stop the hand slides round the rim instead of winding up.
    }
    atLock_ = locked;

    gas_ = gas;
    brake_ = brake;
    DriveCommand c;
    c.steer = wheel_ / kMaxWheelTurn;
    c.brake = brake;
    c.handbrake = handbrake ? 1.0f : 0.0f;
    c.throttle = reverse_ ? -gas * clampf((speed + 9.0f) / 2.0f, 0, 1) : gas;
    return c;
}

// ------------------------------------------------------------------- looks

void Jeep::draw(DrawList& out, Pose pose, const VehicleNet& state, float speed, bool occupied[kSeats + 1], float dt) {
    using namespace jeep;
    const Pose outer = out.space;
    out.space = pose;
    const Dents& dents = state.dents;
    // Every body part follows the dents: its middle and its edges move to where
    // the metal has gone. Crushed metal is darker where the paint has cracked.
    const auto put = [&](Shape shape, Vec3 c, Vec3 x, Vec3 y, Vec3 z, Paint p, float taper = 1) {
        if (!dents.empty()) {
            const Vec3 to = bend(dents, c);
            const float worn = 1 - std::min(0.55f, length(to - c) * 1.9f);
            x = (bend(dents, c + x) - bend(dents, c - x)) * 0.5f;
            y = (bend(dents, c + y) - bend(dents, c - y)) * 0.5f;
            z = (bend(dents, c + z) - bend(dents, c - z)) * 0.5f;
            c = to;
            if (p.material != Material::Glow) p = {p.r * worn, p.g * worn, p.b * worn, p.material};
        }
        out.add(shape, c, x, y, z, p, taper);
    };
    const auto box = [&](Vec3 c, Vec3 half, Paint p, bool round = false, float taper = 1) {
        bool near = false;
        for (const Dent& d : dents) near |= length(d.at - c) < 0.95f + length(half);
        if (!near) { out.add(round ? Shape::RoundedBox : Shape::Cube, {c, {}}, half, p, taper); return; }
        // Near a dent, big panels are drawn in pieces so that they can crumple.
        const int nx = std::clamp(int(half.x / 0.14f), 1, 5), ny = std::clamp(int(half.y / 0.14f), 1, 3), nz = std::clamp(int(half.z / 0.14f), 1, 5);
        const Vec3 h{half.x / float(nx), half.y / float(ny), half.z / float(nz)};
        for (int i = 0; i < nx; ++i) for (int k = 0; k < ny; ++k) for (int m = 0; m < nz; ++m) {
            if (i > 0 && i < nx - 1 && k > 0 && k < ny - 1 && m > 0 && m < nz - 1) continue;  // never seen
            const Vec3 at = c - half + Vec3{h.x * float(2 * i + 1), h.y * float(2 * k + 1), h.z * float(2 * m + 1)};
            put(nx * ny * nz == 1 && round ? Shape::RoundedBox : Shape::Cube, at, {h.x * 1.03f, 0, 0}, {0, h.y * 1.03f, 0}, {0, 0, h.z * 1.03f}, p, taper);
        }
    };
    const auto bar = [&](Vec3 a, Vec3 b, float r, Paint p) {
        const Vec3 mid = bend(dents, (a + b) * 0.5f);
        a = bend(dents, a);
        b = bend(dents, b);
        if (dents.empty()) { out.limb(a, b, r, r, p); return; }
        out.limb(a, mid, r, r, p);
        out.limb(mid, b, r, r, p, false, true);
    };
    const bool frontGone = frontDamage(dents) > 0.42f, rearGone = rearDamage(dents) > 0.42f;  // parts that have fallen off
    const auto mirrored = [&](Vec3 c, Vec3 half, Paint p, bool round = false) {
        box(c, half, p, round);
        box({-c.x, c.y, c.z}, half, p, round);
    };
    // Hull: bonnet, tub, floor, guards.
    box({0, 0.80f, -1.28f}, {0.56f, 0.20f, 0.58f}, kBody, true);
    box({0, 0.965f, -1.26f}, {0.50f, 0.035f, 0.55f}, kBody, true);
    box({0, 0.74f, -1.90f}, {0.56f, 0.17f, 0.03f}, kBodyDark);
    for (int i = -3; i <= 3; ++i) box({0.055f * float(i), 0.78f, -1.935f}, {0.012f, 0.11f, 0.006f}, kBlack);  // grille
    for (int s = -1; s <= 1; s += 2) {
        put(Shape::Cylinder, {float(s) * 0.40f, 0.78f, -1.93f}, {0.088f, 0, 0}, {0, 0, -0.022f}, {0, 0.088f, 0},
            length(bend(dents, {float(s) * 0.40f, 0.78f, -1.93f}) - Vec3{float(s) * 0.40f, 0.78f, -1.93f}) > 0.07f ? kBlack : Paint{0.55f, 0.55f, 0.50f});
        put(Shape::Cylinder, {float(s) * 0.66f, 0.62f, 1.925f}, {0.045f, 0, 0}, {0, 0, 0.012f}, {0, -0.045f, 0},
                state.brake > 0.05f ? Paint{1.0f, 0.05f, 0.03f, Material::Glow} : Paint{0.25f, 0.02f, 0.02f});
    }
    box({0, 0.53f, 0.32f}, {0.72f, 0.03f, 1.02f}, kBodyDark);                    // floor
    box({0, 0.74f, -0.71f}, {0.74f, 0.25f, 0.02f}, kBodyDark);                   // bulkhead behind the engine
    mirrored({0.755f, 0.74f, 0.20f}, {0.025f, 0.24f, 0.46f}, kBody);             // sides, low at the doors, cut out over the wheels
    mirrored({0.755f, 0.92f, 1.15f}, {0.025f, 0.06f, 0.49f}, kBody);
    mirrored({0.755f, 0.74f, 1.76f}, {0.025f, 0.24f, 0.12f}, kBody);
    mirrored({0.600f, 0.69f, 1.15f}, {0.008f, 0.19f, 0.49f}, kBodyDark);
    mirrored({0.755f, 0.62f, -0.48f}, {0.025f, 0.12f, 0.24f}, kBody);
    box({0, 0.76f, 1.88f}, {0.76f, 0.24f, 0.025f}, kBody);                       // tailgate
    mirrored({0.72f, 0.865f, kFrontAxle}, {0.16f, 0.022f, 0.50f}, kBodyDark, true);
    mirrored({0.70f, 0.90f, kRearAxle}, {0.11f, 0.07f, 0.46f}, kBodyDark, true); // rear wheel boxes
    if (!frontGone) box({0, 0.53f, -1.97f}, {0.72f, 0.055f, 0.05f}, kSteelPaint);                // bumpers
    if (!rearGone) box({0, 0.53f, 1.96f}, {0.72f, 0.05f, 0.04f}, kSteelPaint);
    if (!rearGone) {
    put(Shape::Cylinder, {0.30f, 0.98f, 2.02f}, {0.36f, 0, 0}, {0, 0, 0.10f}, {0, -0.36f, 0}, kTyre);  // spare
    put(Shape::Cylinder, {0.30f, 0.98f, 2.08f}, {0.21f, 0, 0}, {0, 0, 0.016f}, {0, -0.21f, 0}, kBodyDark);
    }

    // Windscreen frame (you look through it, so no glass to smear the view) and roll bar.
    const Paint frame = kBodyDark;
    bar({-0.68f, 1.00f, -0.70f}, {-0.64f, 1.60f, -0.60f}, 0.022f, frame);
    bar({0.68f, 1.00f, -0.70f}, {0.64f, 1.60f, -0.60f}, 0.022f, frame);
    bar({-0.64f, 1.60f, -0.60f}, {0.64f, 1.60f, -0.60f}, 0.022f, frame);
    bar({-0.70f, 0.95f, 0.62f}, {-0.62f, 1.78f, 0.62f}, 0.028f, kBlack);
    bar({0.70f, 0.95f, 0.62f}, {0.62f, 1.78f, 0.62f}, 0.028f, kBlack);
    bar({-0.62f, 1.78f, 0.62f}, {0.62f, 1.78f, 0.62f}, 0.028f, kBlack);

    // Dashboard with working instruments.
    box({0, 1.00f, -0.66f}, {0.72f, 0.10f, 0.06f}, kBodyDark, true);
    box({-0.38f, 1.005f, -0.598f}, {0.17f, 0.062f, 0.004f}, kBlack);
    const Vec3 right{1, 0, 0}, up{0, 1, 0};
    const Paint lit{0.80f, 0.72f, 0.45f, Material::Glow}, dim{0.28f, 0.27f, 0.20f, Material::Glow};
    const int mph = int(std::fabs(speed) * 2.23694f + 0.5f);
    drawText(out, std::to_string(mph), {-0.45f, 1.018f, -0.592f}, right, up, 0.046f, lit);
    drawText(out, "MPH", {-0.45f, 0.970f, -0.592f}, right, up, 0.016f, dim);
    drawText(out, state.gear < 0 ? "R" : "D", {-0.27f, 1.018f, -0.592f}, right, up, 0.046f, state.gear < 0 ? Paint{1.0f, 0.45f, 0.08f, Material::Glow} : lit);
    const int bars = int(clampf(state.rpm / 4800.0f, 0, 1) * 12.0f);
    for (int i = 0; i < 12; ++i)
        box({-0.375f + 0.0125f * (float(i) - 2.0f), 0.970f, -0.592f}, {0.0045f, i < bars ? 0.010f : 0.004f, 0.001f}, i < bars ? (i > 9 ? Paint{1, 0.08f, 0.04f, Material::Glow} : lit) : dim);

    // Steering wheel: rim, spokes, hub, column.
    const Pose w = wheelPose(state.wheel);
    const auto onWheel = [&](Vec3 v) { return (w * Pose{v, {}}).position; };
    constexpr int kParts = 18;
    for (int i = 0; i < kParts; ++i) {
        const float a = 6.2831853f * float(i) / kParts, b = 6.2831853f * float(i + 1) / kParts;
        out.limb(onWheel({std::cos(a) * Jeep::kWheelRadius, std::sin(a) * Jeep::kWheelRadius, 0}),
                 onWheel({std::cos(b) * Jeep::kWheelRadius, std::sin(b) * Jeep::kWheelRadius, 0}), 0.0125f, 0.0125f,
                 i == 4 ? Paint{0.55f, 0.40f, 0.08f} : kBlack, true, false);  // a mark shows where the top is
    }
    for (float a : {1.5708f, 3.49f, 5.934f}) out.limb({kHub}, onWheel({std::cos(a) * 0.18f, std::sin(a) * 0.18f, 0}), 0.014f, 0.010f, kSteelPaint, false, false);
    out.ball(kHub, 0.032f, kBlack);
    out.limb(kHub, kHub + rotate(w.rotation, {0, 0, -0.32f}), 0.020f, 0.024f, kBlack, false, false);

    // Pedals move with your triggers. Gear lever follows the gear.
    box({-0.30f, 0.66f, -0.60f + 0.045f * state.throttle}, {0.030f, 0.055f, 0.008f}, kSteelPaint);
    box({-0.42f, 0.68f, -0.60f + 0.035f * state.brake}, {0.040f, 0.040f, 0.008f}, kSteelPaint);
    if (engineHealth(dents) < 0.60f) {
        const bool bad = engineHealth(dents) < 0.25f;
        drawText(out, "ENGINE DAMAGED", {0.38f, 1.02f, -0.592f}, right, up, 0.022f, {1.0f, 0.20f, 0.04f, Material::Glow});
        drawText(out, bad ? "GET OUT AND USE A WRENCH" : "A WRENCH WILL FIX IT", {0.38f, 0.98f, -0.592f}, right, up, 0.014f, dim);
    }
    const float lean = state.gear < 0 ? 0.07f : -0.05f;
    out.limb({0, 0.60f, -0.10f}, {0, 0.90f, -0.10f + lean}, 0.010f, 0.009f, kSteelPaint, false, false);
    out.ball({0, 0.91f, -0.10f + lean}, 0.026f, kBlack);

    for (int i = 1; i <= kSeats; ++i) {
        const Seat s = Seat(i);
        const Vec3 c = seatCushion(s);
        box(c - Vec3{0, 0.075f, 0.02f}, {0.215f, 0.06f, 0.215f}, kSeatPaint, true);
        box(c + Vec3{0, 0.22f, 0.235f}, {0.205f, 0.27f, 0.045f}, kSeatPaint, true);
        // Grab handle on the side of the tub. Lights up while the seat is free.
        const Vec3 h = seatHandle(s);
        const Paint grip = occupied[i] ? kSteelPaint : Paint{0.85f, 0.55f, 0.06f, Material::Glow};
        out.limb(h - Vec3{0, 0, 0.075f}, h + Vec3{0, 0, 0.075f}, 0.014f, 0.014f, grip);
        out.limb(h - Vec3{0, 0, 0.075f}, h + Vec3{-std::copysign(0.07f, h.x), -0.07f, -0.075f}, 0.010f, 0.010f, kBlack, false, false);
        out.limb(h + Vec3{0, 0, 0.075f}, h + Vec3{-std::copysign(0.07f, h.x), -0.07f, 0.075f}, 0.010f, 0.010f, kBlack, false, false);
    }

    // Road wheels: springs, steering and rolling.
    roll_ = std::fmod(roll_ - speed / jeep::kWheelRadius * dt, 6.2831853f);
    for (int i = 0; i < 4; ++i) {
        const Vec3 rest = wheelTop(i) - Vec3{0, state.spring[i], 0}, c = rest + (bend(dents, rest) - rest) * 0.35f;
        const Quat turn = yawRotation(roadAngle(i, state.wheel / kMaxWheelTurn));
        const float side = i & 1 ? 1.0f : -1.0f;
        Vec3 axle = rotate(turn, {side, 0, 0});
        const bool flat = tyreFlat(dents, i);
        if (flat) axle = normalize(axle + Vec3{0, std::sin(roll_) * 0.10f + side * 0.10f, std::cos(roll_) * 0.10f});  // buckled: it wobbles
        const Quat spun = turn * about({1, 0, 0}, roll_);
        Vec3 u = rotate(spun, {0, 1, 0});
        u = normalize(u - axle * dot(u, axle));
        const Vec3 v = cross(axle, u) * side;
        out.add(Shape::Cylinder, c, u * jeep::kWheelRadius, axle * (kWheelWidth * 0.5f), v * (-side * jeep::kWheelRadius), kTyre);
        out.add(Shape::Cylinder, c + axle * 0.10f, u * 0.225f, axle * 0.022f, v * (-side * 0.225f), kBodyDark);
        for (int k = 0; k < 5; ++k) {  // wheel nuts and tread make the rolling visible
            const float a = 1.2566f * float(k);
            out.ball(c + axle * 0.124f + u * (0.11f * std::cos(a)) + v * (0.11f * std::sin(a)), 0.018f, kSteelPaint);
        }
        for (int k = 0; k < 14; ++k) {
            const float a = 0.4488f * float(k);
            const Vec3 o = u * std::cos(a) + v * std::sin(a), t = v * std::cos(a) - u * std::sin(a);
            out.add(Shape::Cube, c + o * (jeep::kWheelRadius + 0.004f), axle * (kWheelWidth * 0.46f), o * 0.010f, t * (side * 0.030f), kBlack);
        }
        out.limb(c, {side * 0.20f, c.y + 0.02f, c.z}, 0.035f, 0.045f, kBlack, false, false);                       // axle
        out.limb(c - axle * 0.10f, wheelTop(i) - Vec3{side * 0.10f, -0.06f, 0}, 0.030f, 0.030f, kSteelPaint, false, false);  // spring
    }
    out.space = outer;
}

}  // namespace vern
