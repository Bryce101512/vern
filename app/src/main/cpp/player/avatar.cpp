#include "avatar.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kUpperArm = 0.29f, kForearm = 0.26f, kThigh = 0.43f, kShin = 0.43f;
constexpr float kAnkle = 0.09f;  // height of the ankle above the sole

struct Uniform { Paint shirt, vest, pouch, trousers, helmet; };
constexpr Uniform kUniforms[2] = {
    // Westland: olive
    {{0.205f, 0.205f, 0.135f}, {0.105f, 0.105f, 0.072f}, {0.145f, 0.140f, 0.095f}, {0.180f, 0.172f, 0.118f}, {0.120f, 0.122f, 0.080f}},
    // Eastmark: slate blue and sand
    {{0.120f, 0.155f, 0.205f}, {0.235f, 0.190f, 0.125f}, {0.270f, 0.220f, 0.150f}, {0.105f, 0.120f, 0.150f}, {0.215f, 0.175f, 0.115f}},
};
constexpr Paint kPad{0.060f, 0.060f, 0.058f};
constexpr Paint kBoot{0.095f, 0.072f, 0.052f};
constexpr Paint kGlove{0.085f, 0.084f, 0.078f};
constexpr Paint kGloveBack{0.175f, 0.165f, 0.125f};
constexpr Paint kSkin{0.42f, 0.25f, 0.17f};

Vec3 forwardOf(float yaw) { return rotate(yawRotation(yaw), {0, 0, -1}); }
Vec3 rightOf(float yaw) { return rotate(yawRotation(yaw), {1, 0, 0}); }

// Middle joint of a two-part limb from a to c, bending toward `pole`.
// If c is out of reach the joint sits on the line and the limb stretches.
Vec3 bendJoint(Vec3 a, Vec3 c, float first, float second, Vec3 pole) {
    const Vec3 ac = c - a;
    const float d = length(ac);
    if (d < 1e-4f) return a + normalize(pole) * first;
    const Vec3 dir = ac * (1.0f / d);
    if (d >= first + second) return a + dir * (d * first / (first + second));
    const float along = (first * first - second * second + d * d) / (2 * d);
    const float out = std::sqrt(std::max(0.0f, first * first - along * along));
    Vec3 side = pole - dir * dot(pole, dir);
    if (length(side) < 1e-4f) side = cross(dir, {0, 1, 0.1f});
    return a + dir * along + normalize(side) * out;
}

// OpenXR grip pose: -Z runs along the fist toward the thumb, +X is the same
// side for both hands, and -Y is where straightened fingers would point.
struct HandAxes {
    Vec3 origin, fingers, thumb, palm;
    Vec3 at(float f, float t, float p) const { return origin + fingers * f + thumb * t + palm * p; }
};

HandAxes handAxes(Pose pose, int side) {
    return {pose.position, rotate(pose.rotation, {0, -1, 0}), rotate(pose.rotation, {0, 0, -1}),
            rotate(pose.rotation, {side == 0 ? 1.0f : -1.0f, 0, 0})};
}

Vec3 wristOf(Pose pose, int side) { return handAxes(pose, side).at(-0.062f, 0.0f, -0.026f); }

struct Finger { float across, start, bones[3], radius; };
constexpr Finger kFingers[4] = {{0.0315f, 0.036f, {0.043f, 0.026f, 0.021f}, 0.0098f},
                                   {0.0105f, 0.040f, {0.047f, 0.030f, 0.022f}, 0.0100f},
                                   {-0.0105f, 0.037f, {0.043f, 0.028f, 0.021f}, 0.0095f},
                                   {-0.0300f, 0.030f, {0.034f, 0.021f, 0.018f}, 0.0085f}};
constexpr float kRelaxed[3] = {0.22f, 0.32f, 0.20f}, kClosed[3] = {1.25f, 1.55f, 0.85f};

float curlOf(int finger, float grip, float trigger) { return finger == 0 ? std::max(trigger, grip * 0.35f) : grip; }

// Calls visit(bone, from, to) for each of a finger's three bones.
template <typename Visit>
void walkFinger(const HandAxes& h, int i, float curl, Visit visit) {
    const Finger& f = kFingers[i];
    Vec3 joint = h.at(f.start, f.across, -0.026f);
    const Vec3 spread = h.thumb * (f.across * 1.6f * (1 - curl));  // fingers fan out when open
    float angle = 0;
    for (int b = 0; b < 3; ++b) {
        angle += mixf(kRelaxed[b], kClosed[b], curl);
        const Vec3 next = joint + normalize(h.fingers * std::cos(angle) + h.palm * std::sin(angle) + spread) * f.bones[b];
        visit(b, joint, next);
        joint = next;
    }
}

void drawHand(const HandAxes& h, float grip, float trigger, DrawList& out) {
    // Palm, and a plate over the back of the glove.
    out.add(Shape::RoundedBox, h.at(-0.010f, 0.002f, -0.027f), h.thumb * 0.043f, h.fingers * 0.052f, h.palm * 0.0165f, kGlove);
    out.add(Shape::RoundedBox, h.at(-0.002f, 0.000f, -0.040f), h.thumb * 0.034f, h.fingers * 0.034f, h.palm * 0.0065f, kGloveBack);

    for (int i = 0; i < 4; ++i) {
        const float radius = kFingers[i].radius;
        walkFinger(h, i, curlOf(i, grip, trigger), [&](int b, Vec3 from, Vec3 to) {
            out.limb(from, to, radius * (1 - 0.08f * b), radius * (0.94f - 0.08f * b), kGlove, b == 0, true);
            if (b == 0) out.ball(from - h.palm * 0.003f, radius * 1.15f, kGloveBack);  // knuckle
        });
    }
    // The thumb folds across the fist.
    Vec3 joint = h.at(-0.030f, 0.034f, -0.016f);
    const Vec3 open[3] = {{0.55f, 0.75f, 0.30f}, {0.80f, 0.50f, 0.30f}, {0.90f, 0.35f, 0.25f}};
    const Vec3 shut[3] = {{0.55f, 0.55f, 0.62f}, {0.55f, 0.05f, 0.85f}, {0.25f, -0.45f, 0.85f}};
    constexpr float bones[3] = {0.040f, 0.032f, 0.026f};
    for (int b = 0; b < 3; ++b) {
        const Vec3 d = mix(open[b], shut[b], grip);
        const Vec3 next = joint + normalize(h.fingers * d.x + h.thumb * d.y + h.palm * d.z) * bones[b];
        out.limb(joint, next, 0.0125f - 0.0012f * b, 0.0115f - 0.0012f * b, kGlove, b == 0, true);
        joint = next;
    }
}

}  // namespace

Vec3 indexFingertip(Pose hand, int side, float grip, float trigger) {
    Vec3 tip;
    walkFinger(handAxes(hand, side), 0, curlOf(0, grip, trigger), [&](int, Vec3, Vec3 to) { tip = to; });
    return tip;
}

void Avatar::update(const AvatarInput& in, float dt) {
    const float headYaw = yawOf(in.head.rotation);
    if (in.seated != wasSeated_) started_ = false;  // in and out of the car is a jump, not a stride
    wasSeated_ = in.seated;
    if (!started_) yaw_ = headYaw;
    // The chest trails the head, and hurries once the neck is twisted far.
    const float twist = angleDelta(yaw_, headYaw);
    yaw_ += twist * easing(std::fabs(twist) > 0.6f ? 9.0f : 3.0f + 4.0f * length(in.velocity), dt);

    const Vec3 fwd = forwardOf(yaw_);
    const float eyes = in.head.position.y - in.groundY;
    prone_ = smooth01((1.05f - eyes) / 0.60f);
    if (in.seated) {
        prone_ = 0;
        yaw_ = clampf(angleDelta(0, headYaw), -0.5f, 0.5f);  // the belt keeps the body roughly forward
        neck_ = in.head.position + rotate(in.head.rotation, {0, -0.06f, 0.10f}) + Vec3{0, -0.12f, in.showHead ? 0.02f : 0.075f};
        pelvis_ = in.cushion + Vec3{0, 0.10f, 0.06f};
        spine_ = normalize(pelvis_ - neck_);
        for (int i = 0; i < 2; ++i) {
            const float side = i == 0 ? -1.0f : 1.0f;
            foot_[i] = {in.cushion.x + side * (in.driving && i == 1 ? 0.08f : 0.13f), in.groundY, in.cushion.z - (in.driving && i == 1 ? 0.72f : 0.62f)};
        }
        stepping_ = -1;
        started_ = true;
        return;
    }

    neck_ = in.head.position + rotate(in.head.rotation, {0, -0.06f, 0.10f}) + Vec3{0, -0.12f, 0} - fwd * (in.showHead ? 0.02f : 0.075f);  // further back for yourself, so you can see past your chest
    spine_ = normalize(mix(Vec3{0, -1, 0} - fwd * 0.07f, fwd * -1.0f + Vec3{0, -0.12f, 0}, prone_));
    pelvis_ = neck_ + spine_ * 0.53f;
    pelvis_.y = std::max(pelvis_.y, in.groundY + 0.13f);
    updateFeet(in, dt);
    started_ = true;
}

// Feet stay planted until the body has moved too far from them, then step.
void Avatar::updateFeet(const AvatarInput& in, float dt) {
    const Vec3 fwd = forwardOf(yaw_), right = rightOf(yaw_);
    const Vec3 walk = flat(in.velocity);
    const float speed = length(walk);
    Vec3 ideal[2];
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        ideal[i] = pelvis_ + right * (side * mixf(0.11f, 0.20f, prone_)) - fwd * (prone_ * 0.80f) + fwd * (0.05f * (1 - prone_));
        ideal[i].y = in.groundY;
        if (!in.onGround) ideal[i].y = std::max(in.groundY, pelvis_.y - 0.84f) - 0.02f;
        ideal[i] = ideal[i] + walk * (prone_ > 0.5f ? 0.0f : 0.13f);
    }
    if (!started_) for (int i = 0; i < 2; ++i) foot_[i] = ideal[i];

    if (!in.onGround || prone_ > 0.6f) {  // dangling or crawling: simply follow
        for (int i = 0; i < 2; ++i) foot_[i] = mix(foot_[i], ideal[i], easing(14.0f, dt));
        stepping_ = -1;
        return;
    }
    still_ = speed < 0.2f ? still_ + dt : 0;
    if (stepping_ < 0) {
        const float d0 = length(foot_[0] - ideal[0]), d1 = length(foot_[1] - ideal[1]);
        const float allowed = still_ > 0.35f ? 0.07f : 0.16f;
        if (std::max(d0, d1) > allowed) {
            stepping_ = d0 > d1 ? 0 : 1;
            stepFrom_[stepping_] = foot_[stepping_];
            stepTime_ = 0;
            stepLength_ = clampf(0.34f - 0.045f * speed, 0.14f, 0.34f);
        }
    }
    for (int i = 0; i < 2; ++i) {
        if (i == stepping_) {
            stepTime_ += dt;
            const float t = std::min(1.0f, stepTime_ / stepLength_);
            foot_[i] = mix(stepFrom_[i], ideal[i], smooth01(t));
            foot_[i].y += std::sin(t * kPi) * clampf(0.05f + speed * 0.03f, 0.05f, 0.17f);
            if (t >= 1.0f) {
                stepping_ = -1;
                stepped_ = true;
                stepAt_ = foot_[i];
            }
        } else {
            foot_[i].y = in.groundY;
            if (length(foot_[i] - ideal[i]) > 1.2f) foot_[i] = ideal[i];  // teleported
        }
    }
}

void Avatar::draw(const AvatarInput& in, DrawList& out) const {
    const Uniform& u = kUniforms[in.side & 1];
    const Vec3 fwd = forwardOf(yaw_), right = rightOf(yaw_);
    const Vec3 up = spine_ * -1.0f;
    const Vec3 front = normalize(cross(up, right));  // out of the chest

    // Torso.
    const auto onSpine = [&](float down, float out0) { return neck_ + spine_ * down + front * out0; };
    out.add(Shape::RoundedBox, onSpine(0.20f, -0.005f), right * 0.185f, up * -0.215f, front * 0.110f, u.shirt, 0.80f);
    out.add(Shape::RoundedBox, onSpine(0.215f, 0.000f), right * 0.168f, up * 0.165f, front * 0.120f, u.vest);
    out.add(Shape::RoundedBox, pelvis_ + up * 0.03f, right * 0.158f, up * 0.105f, front * 0.108f, u.trousers);
    out.add(Shape::RoundedBox, pelvis_ + up * 0.115f, right * 0.165f, up * 0.026f, front * 0.116f, kPad);
    for (int i = -1; i <= 1; ++i)
        out.add(Shape::RoundedBox, onSpine(0.280f, 0.118f) + right * (0.098f * float(i)), right * 0.043f, up * 0.070f, front * 0.024f, u.pouch);
    out.add(Shape::RoundedBox, onSpine(0.15f, 0.112f) + right * 0.07f, right * 0.050f, up * 0.030f, front * 0.018f, u.pouch);
    out.add(Shape::RoundedBox, pelvis_ + up * 0.03f + right * 0.17f, right * 0.028f, up * 0.085f, front * 0.055f, u.pouch);

    // Arms and hands.
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        const Vec3 rest = neck_ + spine_ * 0.07f + right * (side * 0.185f);
        const bool tracked = in.handTracked[i];
        const Vec3 wrist = tracked ? wristOf(in.hands[i], i)
                                   : rest + Vec3{0, -0.47f, 0} + right * (side * 0.07f) + fwd * 0.08f;
        // The shoulder gives a little when reaching far.
        const Vec3 reach = wrist - rest;
        const float excess = clampf(length(reach) - (kUpperArm + kForearm) * 0.96f, 0.0f, 0.12f);
        const Vec3 shoulder = rest + normalize(reach) * excess;
        const Vec3 elbow = bendJoint(shoulder, wrist, kUpperArm, kForearm, Vec3{0, -1, 0} + right * (side * 0.55f) - fwd * 0.35f);
        out.limb(shoulder, elbow, 0.063f, 0.046f, u.shirt);
        out.limb(elbow, wrist, 0.046f, 0.032f, u.shirt);
        out.limb(mix(elbow, wrist, 0.80f), mix(elbow, wrist, 1.02f), 0.039f, 0.037f, kGlove, false, false);  // cuff
        out.ball(elbow - normalize(mix(shoulder, wrist, 0.5f) - elbow) * 0.012f, 0.049f, kPad);
        if (tracked) {
            drawHand(handAxes(in.hands[i], i), in.grip[i], in.trigger[i], out);
            if (i == 0 && in.showLight) {
                const HandAxes h = handAxes(in.hands[i], i);
                out.ball(h.at(-0.045f, 0.012f, -0.046f), 0.0075f, in.light);
                out.ball(h.at(-0.045f, -0.012f, -0.046f), 0.0075f, in.micLight);
            }
        } else {
            out.ball(wrist + Vec3{0, -0.06f, 0}, 0.045f, kGlove);
        }
    }

    // Legs and boots.
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        const Vec3 hip = pelvis_ + right * (side * 0.090f) - up * 0.02f;
        const Vec3 ankle = foot_[i] + Vec3{0, kAnkle, 0} - fwd * 0.03f;
        const Vec3 knee = bendJoint(hip, ankle, kThigh, kShin, fwd * mixf(1.0f, -0.05f, prone_) + right * (side * 0.18f) + Vec3{0, in.seated ? 2.0f : prone_ * 0.3f, 0});
        out.limb(hip, knee, 0.088f, 0.060f, u.trousers);
        out.limb(knee, ankle, 0.060f, 0.046f, u.trousers);
        out.ball(knee + normalize(knee - mix(hip, ankle, 0.5f)) * 0.014f, 0.062f, kPad);
        out.limb(ankle + Vec3{0, 0.12f, 0} * (1 - prone_) - fwd * (0.0f), ankle, 0.056f, 0.052f, kBoot, false, true);
        out.add(Shape::RoundedBox, foot_[i] + fwd * 0.045f + Vec3{0, 0.047f, 0}, right * 0.050f, Vec3{0, 0.047f, 0}, fwd * 0.142f, kBoot);
        out.add(Shape::RoundedBox, foot_[i] + fwd * 0.045f + Vec3{0, 0.014f, 0}, right * 0.053f, Vec3{0, 0.015f, 0}, fwd * 0.146f, kPad);
    }

    if (in.showHead) {
        const Quat q = in.head.rotation;
        const auto at = [&](Vec3 v) { return in.head.position + rotate(q, v); };
        out.add(Shape::RoundedBox, {at({0, -0.01f, 0.085f}), q}, {0.078f, 0.115f, 0.098f}, kSkin);
        out.add(Shape::Sphere, {at({0, 0.055f, 0.095f}), q}, {0.118f, 0.110f, 0.138f}, u.helmet);
        out.limb(at({0, -0.09f, 0.10f}), neck_, 0.055f, 0.062f, u.shirt);
    }
}

}  // namespace vern
