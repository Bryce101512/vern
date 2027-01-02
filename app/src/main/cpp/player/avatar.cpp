#include "avatar.h"

#include <algorithm>
#include <cmath>

#include "rig.h"

namespace vern {
namespace {

constexpr float kPi = 3.14159265f;

Vec3 forwardOf(float yaw) { return rotate(yawRotation(yaw), {0, 0, -1}); }
Vec3 rightOf(float yaw) { return rotate(yawRotation(yaw), {1, 0, 0}); }

}  // namespace

Vec3 indexFingertip(Pose hand, int side, float grip, float trigger) { return fingertipOf(hand, side, grip, trigger); }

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
    if (out.people.size() >= DrawList::kMaxPeople) return;
    const Vec3 fwd = forwardOf(yaw_), right = rightOf(yaw_), up = spine_ * -1.0f, back = normalize(cross(right, up));
    BodyPose b;
    b.head = in.head;
    b.neck = neck_;
    b.pelvis = pelvis_;
    b.trunk = axesTurn(right, normalize(cross(back, right)), back);
    b.footTurn = yawRotation(yaw_);
    b.prone = prone_;
    for (int i = 0; i < 2; ++i) {
        b.hands[i] = in.hands[i];
        b.tracked[i] = in.handTracked[i];
        b.grip[i] = in.grip[i];
        b.trigger[i] = in.trigger[i];
        b.foot[i] = foot_[i] - fwd * 0.03f;
        b.kneePole[i] = fwd * mixf(1.0f, -0.05f, prone_) + right * ((i ? 0.18f : -0.18f)) + Vec3{0, in.seated ? 2.0f : prone_ * 0.3f, 0};
    }
    Pose bones[kBones];
    poseSkeleton(b, bones);
    PersonDraw p;
    for (int i = 0; i < kBones; ++i) p.bones[i] = skinMatrix(Bone(i), out.space * bones[i]);
    p.centre = (out.space * Pose{mix(neck_, pelvis_, 0.7f), {}}).position;
    p.coat.camouflage = uint8_t(in.side & 1);  // which uniform
    p.lamp = out.lamp;
    p.ambient = out.ambient;
    p.shown[int(PersonPart::Head)] = in.showHead;
    const float far = in.showHead ? out.nearness((out.space * Pose{neck_, {}}).position) : 0;
    for (uint8_t& lod : p.lod) lod = far < 3.0f ? 0 : far < 15.0f ? 1 : 2;
    out.people.push_back(p);

    if (in.handTracked[0] && in.showLight) {  // on the back of the left glove
        const Pose& hand = bones[int(Bone::LHand)];
        const Quat q = in.hands[0].rotation;
        const Vec3 at = hand.position + rotate(q, {-0.030f, -0.026f, 0});
        out.ball(at + rotate(q, {0, 0, 0.012f}), 0.0055f, in.light);
        out.ball(at + rotate(q, {0, 0, -0.012f}), 0.0055f, in.micLight);
    }
}

}  // namespace vern
