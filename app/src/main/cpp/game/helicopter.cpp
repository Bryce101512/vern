#include "helicopter.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../physics/heli_spec.h"
#include "displays.h"

namespace vern {
namespace {

constexpr Vec3 kStickFoot{0.42f, 0.58f, -0.93f};
constexpr float kStickLength = 0.56f, kStickLean = 0.27f;       // radians at full deflection
constexpr Vec3 kLeverFoot{0.08f, 0.72f, -0.04f};
constexpr float kLeverLength = 0.47f, kLeverLow = 0.10f, kLeverHigh = 0.72f;

constexpr Vec3 kCoat{0.052f, 0.055f, 0.058f};  // flat dark grey
constexpr Display kMap{{-0.315f, 1.105f, -1.2755f}, {1, 0, 0}, {0, 1, 0}, 0.28f, 0.194f};  // as in tools/gear/traffic.py
constexpr Paint kBlack{0.020f, 0.020f, 0.022f};
constexpr Paint kSteel{0.20f, 0.21f, 0.22f, Material::Metal};

Quat about(Vec3 axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}

}  // namespace

Pose Helicopter::stickPose(float right, float forward) {
    const Quat lean = normalize(about({0, 0, 1}, -right * kStickLean) * about({1, 0, 0}, 0.10f - forward * kStickLean));
    return {kStickFoot + rotate(lean, {0, kStickLength, 0}), lean};
}

Pose Helicopter::leverPose(float lift) {
    const Quat raise = about({1, 0, 0}, mixf(kLeverLow, kLeverHigh, clampf(lift, 0, 1)));
    return {kLeverFoot + rotate(raise, {0, 0, -kLeverLength}), raise};
}

Pose Helicopter::handOnControl(int hand) const {
    const Grab& g = grabs_[hand];
    return (g.what == Held::Stick ? stickPose(right_, forward_) : leverPose(lever_)) * g.onControl;
}

void Helicopter::leavePilot() {
    for (Grab& g : grabs_) g = Grab{};
    right_ = forward_ = twist_ = 0;
    keeping_ = false;
}

HeliControls Helicopter::flyWith(const DriverHand hands[2], float stickX, float stickY, float turnX, float turnY, const FlightState& state, float dt) {
    bool stickHeld = false, leverHeld = false;
    for (int i = 0; i < 2; ++i) {
        Grab& g = grabs_[i];
        g.buzz = 0;
        const bool gripping = hands[i].tracked && hands[i].gripping;
        const Vec3 at = hands[i].pose.position;
        if (!gripping) g.what = Held::Nothing;
        if (gripping && !g.wasGripping) {
            const Pose stick = stickPose(right_, forward_), lever = leverPose(lever_);
            const float toStick = length(at - stick.position), toLever = length(at - lever.position);
            const bool stickFree = grabs_[1 - i].what != Held::Stick, leverFree = grabs_[1 - i].what != Held::Lever;
            if (stickFree && toStick < 0.16f && (toStick <= toLever || !leverFree)) g.what = Held::Stick;
            else if (leverFree && toLever < 0.27f) g.what = Held::Lever;  // easy to find without looking
            if (g.what != Held::Nothing) {
                const Pose grip = g.what == Held::Stick ? stick : lever;
                g.offset = grip.position - at;
                g.onControl = {{}, conjugate(grip.rotation) * hands[i].pose.rotation};
                g.taken = hands[i].pose.rotation;
                g.buzz = 0.45f;
            }
        }
        g.wasGripping = gripping;
        if (g.what == Held::Stick) {
            stickHeld = true;
            const Vec3 top = at + g.offset - stickPose(0, 0).position;
            const float reach = kStickLength * std::sin(kStickLean);
            // Lean it with your arm or tilt your wrist, whichever you like. Twisting turns.
            Quat bent = hands[i].pose.rotation * conjugate(g.taken);
            if (bent.w < 0) bent = {-bent.x, -bent.y, -bent.z, -bent.w};
            constexpr float kFull = 0.50f;  // radians of wrist for the whole way
            right_ = clampf(top.x / reach - 2 * bent.z / kFull, -1, 1);
            forward_ = clampf(-top.z / reach - 2 * bent.x / kFull, -1, 1);
            twist_ = clampf(-2 * bent.y / kFull, -1, 1);
        } else if (g.what == Held::Lever) {
            leverHeld = true;
            const float y = (at + g.offset).y - kLeverFoot.y;
            const float before = lever_;
            lever_ = clampf((std::asin(clampf(y / kLeverLength, -1, 1)) - kLeverLow) / (kLeverHigh - kLeverLow), 0, 1);
            if (int(before * 20) != int(lever_ * 20)) g.buzz = 0.10f;  // clicks as it moves
        }
    }

    const Quat heading = yawRotation(yawOf(state.pose.rotation));
    const Vec3 drift = rotate(conjugate(heading), state.velocity);  // +x right, -z ahead
    HeliControls c;
    if (!stickHeld) twist_ = 0;
    c.turn = std::fabs(stickX) > 0.12f ? std::copysign((std::fabs(stickX) - 0.12f) / 0.88f, stickX) : 0;
    if (std::fabs(twist_) > 0.18f) c.turn = clampf(c.turn + std::copysign((std::fabs(twist_) - 0.18f) / 0.82f, twist_), -1, 1);
    if (stickHeld) {
        const auto soft = [](float v) {  // gentle near the middle
            const float a = std::max(0.0f, std::fabs(v) - 0.05f) / 0.95f;
            return std::copysign(a * (0.35f + 0.65f * a), v);
        };
        c.right = soft(right_);
        c.forward = soft(forward_);
    } else if (!training_) {
        // The thumbstick is the same stick, only smaller. Let go and it springs back to the middle.
        const float push = std::hypot(turnX, turnY);
        const float scale = push > 0.12f ? (push - 0.12f) / 0.88f / push * (0.35f + 0.65f * std::min(push, 1.0f)) : 0;
        right_ = mixf(right_, turnX * scale, easing(14, dt));
        forward_ = mixf(forward_, turnY * scale, easing(14, dt));
        c.right = right_;
        c.forward = forward_;
    } else {
        const float push = std::hypot(turnX, turnY);
        float wantRight = 0, wantForward = 0;
        if (push > 0.15f) {
            wantRight = turnX * 0.9f;
            wantForward = turnY;
        } else if (state.height > 0.3f) {  // nobody is steering: come to a stop
            wantRight = clampf(-drift.x * 0.075f, -0.85f, 0.85f);
            wantForward = clampf(drift.z * 0.075f, -0.85f, 0.85f);
        }
        right_ = mixf(right_, wantRight, easing(6, dt));
        forward_ = mixf(forward_, wantForward, easing(6, dt));
        c.right = right_;
        c.forward = forward_;
    }
    if (leverHeld) {
        keeping_ = false;
    } else if (!training_) {  // it stays where you put it
        const float ask = std::fabs(stickY) > 0.2f ? std::copysign((std::fabs(stickY) - 0.2f) / 0.8f, stickY) : 0;
        lever_ = clampf(lever_ + ask * 0.55f * dt, 0, 1);
    } else {
        // Left stick up and down changes the height to keep. On the ground, nothing happens until you ask.
        const float ask = std::fabs(stickY) > 0.2f ? std::copysign((std::fabs(stickY) - 0.2f) / 0.8f, stickY) : 0;
        const bool flying = state.height > 0.25f;
        float want = 0;
        if (!flying && ask <= 0) {
            keeping_ = false;
        } else {
            if (!keeping_) { keeping_ = true; keepHeight_ = state.pose.position.y; }
            // Sink slowly for the last few metres.
            const float rate = ask >= 0 ? ask * 6.0f : ask * clampf(0.7f + state.height * 0.45f, 0.7f, 7.0f);
            keepHeight_ = clampf(keepHeight_ + rate * dt, state.pose.position.y - 3, state.pose.position.y + 3);
            const float lean = rotate(state.pose.rotation, {0, 1, 0}).y;
            const float climb = clampf((keepHeight_ - state.pose.position.y) * 1.3f, -6, 6) + rate * 0.7f;
            want = HeliFlight::kHoverLift / clampf(lean, 0.6f, 1) + (climb - state.velocity.y) * 0.13f;
            if (lean < 0.3f) want = 0.08f;  // upside down, lift is the last thing you need
        }
        lever_ = mixf(lever_, clampf(want, 0, 1), easing(7, dt));
    }
    c.lift = lever_;
    c.engine = true;
    c.assist = training_;
    return c;
}

// ------------------------------------------------------------------- looks

void Helicopter::draw(DrawList& out, Pose pose, const HeliNet& state, const SoftBody& metal, const CarSkin& skin, const FlightState& flight, bool occupied[kSeats + 1], uint8_t slot, float dt) {
    using namespace heli;
    const CarModel& model = heliModel();
    const CarDamage& damage = skin.damage();
    CarDraw car;
    car.model = Vehicle::Helicopter;
    car.slot = slot;
    car.metal = &metal;
    car.pose = pose;
    car.lamp = out.lamp;
    car.ambient = out.ambient;
    angle_ = std::fmod(angle_ + state.rotor * kTurnsPerSecond * 6.2831853f * dt, 6.2831853f);
    tailAngle_ = std::fmod(tailAngle_ + state.rotor * kTurnsPerSecond * 4.7f * 6.2831853f * dt, 6.2831853f);
    car.shine[size_t(CarPart::HeadlightLeft)] = state.rotor > 0.3f ? 1.0f : 0.0f;
    car.shine[size_t(CarPart::TailLights)] = state.rotor > 0.05f && std::fmod(angle_ + tailAngle_, 2.0f) < 1.0f ? 1.0f : 0.0f;
    car.paint = kCoat;
    for (size_t p = 0; p < kCarParts; ++p) car.hidden[p] = damage.gone[p];
    car.shine[size_t(CarPart::GlassRear)] = kScreenShine;  // here: the map
    out.cars.push_back(car);

    const Pose outer = out.space;
    out.space = pose;
    const bool dented = metal.isDented();
    const auto moved = [&](Vec3 p) { return dented ? p + movedAt(metal, model.bind(p)) : p; };
    const auto box = [&](Vec3 c, Vec3 half, Paint p) { out.add(Shape::Cube, {c, {}}, half, p); };

    for (int i = int(Seat::Pilot); i <= int(Seat::CabinRight); ++i) {
        const Seat s = Seat(i);
        const Vec3 h = moved(seatHandle(s));
        const Paint grip = occupied[i] ? kSteel : Paint{0.85f, 0.55f, 0.06f, Material::Glow};
        out.limb(h - Vec3{0, 0.085f, 0}, h + Vec3{0, 0.085f, 0}, 0.014f, 0.014f, grip);
        for (float y : {-0.085f, 0.085f}) out.limb(h + Vec3{0, y, 0}, h + Vec3{-std::copysign(0.045f, h.x), y * 1.3f, h.z < 0 ? 0.24f : 0.10f}, 0.010f, 0.010f, kBlack, false, false);
    }

    // What the instruments show. They are on a pillar between the pilots.
    const Vec3 right{1, 0, 0}, up{0, 1, 0};
    const Paint lit = kScreenText, dim = kScreenDim, warn = kScreenAlarm, amber = kScreenWarn;
    if (!car.hidden[size_t(CarPart::GlassRear)]) drawYouAreHere(out, kMap, pose.position, yawOf(pose.rotation));
    const auto gauge = [&](const std::string& value, const char* name, float x, Paint p) {
        drawText(out, value, {x, 1.155f, -1.272f}, right, up, 0.042f, p);
        drawText(out, name, {x, 1.108f, -1.272f}, right, up, 0.015f, dim);
    };
    const float speed = length(flat(flight.velocity));
    gauge(std::to_string(int(std::max(0.0f, flight.height) * 3.28084f + 0.5f)), "FEET UP", -0.03f, lit);
    gauge(std::to_string(int(speed * 2.23694f + 0.5f)), "MPH", 0.17f, lit);
    gauge(std::to_string(int(state.rotor * 100 + 0.5f)), "ROTOR", 0.36f, state.rotor < 0.9f ? amber : lit);
    // Level: a bar that stays with the horizon.
    const Vec3 upIn = rotate(conjugate(pose.rotation), {0, 1, 0});
    const float roll = std::atan2(upIn.x, upIn.y), pitch = clampf(std::asin(clampf(upIn.z, -1, 1)) * 0.06f, -0.028f, 0.028f);
    out.add(Shape::Cube, {{-0.02f, 1.040f - pitch, -1.270f}, about({0, 0, 1}, -roll)}, {0.055f, 0.0022f, 0.001f}, lit);
    box({-0.02f, 1.040f, -1.268f}, {0.016f, 0.0016f, 0.001f}, amber);
    // Lever position, with a mark where it hovers.
    box({0.17f, 1.040f, -1.272f}, {0.062f, 0.006f, 0.001f}, dim);
    box({0.17f - 0.062f + 0.124f * HeliFlight::kHoverLift, 1.040f, -1.271f}, {0.0015f, 0.013f, 0.001f}, amber);
    box({0.17f - 0.062f + 0.124f * clampf(state.lift, 0, 1), 1.040f, -1.270f}, {0.004f, 0.010f, 0.001f}, lit);
    drawText(out, "POWER", {0.17f, 1.016f, -1.272f}, right, up, 0.013f, dim);
    if (training_) drawText(out, "TRAINING", {0.36f, 1.040f, -1.270f}, right, up, 0.018f, amber);
    const char* const trouble = state.rotorGone ? "ROTOR LOST" : state.tailGone ? "TAIL ROTOR LOST" : damage.engine < 0.6f ? "ENGINE DAMAGED" : nullptr;
    if (trouble) drawText(out, trouble, {0.36f, 1.040f, -1.270f}, right, up, 0.016f, warn);

    // Controls. They move with whoever is flying.
    const Pose stick = stickPose(state.right, state.forward), lever = leverPose(state.lift);
    out.limb(kStickFoot, stick.position - rotate(stick.rotation, {0, 0.06f, 0}), 0.014f, 0.012f, kSteel, false, false);
    out.limb(stick.position - rotate(stick.rotation, {0, 0.065f, 0}), stick.position + rotate(stick.rotation, {0, 0.055f, 0}), 0.021f, 0.023f, state.rotor > 0.05f ? kBlack : Paint{0.50f, 0.34f, 0.05f});
    out.limb(kLeverFoot, lever.position + rotate(lever.rotation, {0, 0, 0.07f}), 0.017f, 0.014f, kSteel, false, false);
    const bool flown = grabs_[0].what == Held::Lever || grabs_[1].what == Held::Lever;
    out.limb(lever.position + rotate(lever.rotation, {0, 0, 0.08f}), lever.position - rotate(lever.rotation, {0, 0, 0.06f}), 0.023f, 0.025f, flown ? kBlack : Paint{0.85f, 0.55f, 0.06f, Material::Glow});
    // A scale beside it: this is the one that takes you up and down.
    const Vec3 scale{kLeverFoot.x - 0.055f, 0, kLeverFoot.z - 0.50f};
    box({scale.x, 0.90f, scale.z}, {0.004f, 0.165f, 0.012f}, kBlack);
    for (int i = 0; i <= 8; ++i) box({scale.x, 0.765f + 0.0335f * float(i), scale.z + 0.013f}, {0.006f, 0.0018f, 0.001f}, i == 4 ? amber : dim);
    drawText(out, "UP", {scale.x, 1.085f, scale.z + 0.013f}, right, up, 0.026f, lit);
    drawText(out, "DOWN", {scale.x, 0.715f, scale.z + 0.013f}, right, up, 0.022f, lit);

    // Rotors. The blades bend up with the load and droop when stopped.
    const Vec3 hub = moved(kHub);
    out.model(Gear::RotorHead, {hub, yawRotation(angle_)});
    const float cone = state.rotor * (0.015f + 0.05f * state.lift) - 0.035f * (1 - clampf(state.rotor * 2, 0, 1));
    for (int i = 0; i < 4; ++i) {
        const float a = angle_ + 1.5707963f * float(i), reach = state.rotorGone ? 0.16f + 0.07f * float(i) : 1.0f;
        const Vec3 along = normalize(Vec3{std::cos(a), cone, -std::sin(a)}), back = normalize(cross(along, {0, 1, 0}) * 1.0f);
        const Quat level = fromAxes(along, cross(back, along), back);
        out.model(Gear::MainBlade, {hub, normalize(level * about({1, 0, 0}, 0.02f + 0.11f * state.lift))}, {}, -1, {reach, 1, 1});
    }
    const Vec3 tail = moved(kTailHub + Vec3{0.20f, -0.04f, -0.05f}) - Vec3{0.20f, -0.04f, -0.05f};
    if (!state.tailGone) out.model(Gear::TailRotor, {tail, about({1, 0, 0}, tailAngle_)});
    out.space = outer;
}

}  // namespace vern
