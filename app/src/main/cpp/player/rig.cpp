#include "rig.h"

#include <algorithm>
#include <cmath>

namespace vern {

Quat axesTurn(Vec3 x, Vec3 y, Vec3 z) {  // at right angles, right-handed
    const float t = x.x + y.y + z.z;
    if (t > 0) { const float s = std::sqrt(t + 1) * 2; return normalize(Quat{(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4}); }
    if (x.x > y.y && x.x > z.z) { const float s = std::sqrt(1 + x.x - y.y - z.z) * 2; return normalize(Quat{s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}); }
    if (y.y > z.z) { const float s = std::sqrt(1 + y.y - x.x - z.z) * 2; return normalize(Quat{(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s}); }
    const float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
    return normalize(Quat{(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s});
}

namespace {

constexpr Vec3 at(Bone b) { return kBoneAt[int(b)]; }
Bone on(int side, Bone left) { return Bone(int(left) + (side ? int(Bone::RUpperArm) - int(Bone::LUpperArm) : 0)); }
Bone finger(int side, int f, int k) { return Bone(int(on(side, Bone::LFinger00)) + f * 3 + k); }

// The body as it was made lies a little differently from where the avatar puts its points.
const Vec3 kNeckPoint = kEyesAt + Vec3{0, -0.18f, 0.10f};
const Vec3 kPelvisPoint = kNeckPoint + Vec3{0, -0.53f, 0};

// From a pair of directions as made to the same pair now. The first is met exactly.
Quat turnPair(Vec3 a0, Vec3 b0, Vec3 a1, Vec3 b1) {
    const auto frame = [](Vec3 a, Vec3 b) { a = normalize(a); b = normalize(b - a * dot(a, b)); return axesTurn(a, b, cross(a, b)); };
    return frame(a1, b1) * conjugate(frame(a0, b0));
}
Quat spin(Vec3 axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}
Quat swing(Vec3 from, Vec3 to) {
    from = normalize(from); to = normalize(to);
    const Vec3 c = cross(from, to);
    const float d = dot(from, to);
    if (d < -0.9999f) return spin(normalize(cross(from, std::fabs(from.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0})), 3.14159265f);
    return normalize(Quat{c.x, c.y, c.z, 1 + d});
}
Quat halfway(Quat a, Quat b, float t) {
    if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = {-b.x, -b.y, -b.z, -b.w};
    return normalize(Quat{mixf(a.x, b.x, t), mixf(a.y, b.y, t), mixf(a.z, b.z, t), mixf(a.w, b.w, t)});
}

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

// ------------------------------------------------------------------- hands

// A hand as it was made: where its fingers, thumb side and palm point.
struct HandShape { Vec3 wrist, fingers, thumb, palm; };
HandShape handShape(int side) {
    HandShape h;
    h.wrist = at(on(side, Bone::LHand));
    h.fingers = normalize(at(finger(side, 2, 0)) - h.wrist);
    const Vec3 across = at(finger(side, 1, 0)) - at(finger(side, 4, 0));
    h.thumb = normalize(across - h.fingers * dot(across, h.fingers));
    h.palm = side ? cross(h.fingers, h.thumb) : cross(h.thumb, h.fingers);
    return h;
}
const HandShape kHandShapes[2] = {handShape(0), handShape(1)};

// OpenXR grip pose: -Z runs along the fist toward the thumb, +X is the same side for
// both hands, and -Y is where straightened fingers would point.
Pose handBone(Pose grip, int side) {
    const HandShape& h = kHandShapes[side];
    const Vec3 fingers = rotate(grip.rotation, {0, -1, 0}), palm = rotate(grip.rotation, {side ? -1.0f : 1.0f, 0, 0});
    const float reach = length(at(finger(side, 2, 0)) - h.wrist);
    return {grip.position + fingers * (0.040f - reach) - palm * 0.024f, turnPair(h.fingers, h.palm, fingers, palm)};
}

constexpr float kOpen[3] = {0.16f, 0.24f, 0.16f}, kShut[3] = {1.12f, 1.42f, 0.80f};

void poseFingers(Pose hand, int side, float grip, float trigger, Pose out[15]) {
    const HandShape& h = kHandShapes[side];
    for (int f = 1; f < 5; ++f) {
        const float curl = f == 1 ? std::max(trigger, grip * 0.35f) : grip;
        float want = 0, was = 0;
        Pose parent = hand;
        Vec3 parentAt = h.wrist;
        for (int k = 0; k < 3; ++k) {
            const Vec3 joint = at(finger(side, f, k)), next = k < 2 ? at(finger(side, f, k + 1)) : kFingertipAt[side][f], dir = normalize(next - joint);
            want += mixf(kOpen[k], kShut[k], curl);
            const float made = std::atan2(dot(dir, h.palm), dot(dir, h.fingers)), turn = want - made;
            const Pose now{parent.position + rotate(parent.rotation, joint - parentAt), parent.rotation * spin(normalize(cross(h.fingers, h.palm)), turn - was)};
            was = turn;
            out[f * 3 + k] = parent = now;
            parentAt = joint;
        }
    }
    // The thumb folds across the fist: for each bone, where it points when open and when shut.
    const Vec3 open[3] = {{0.62f, 0.68f, 0.34f}, {0.80f, 0.50f, 0.30f}, {0.88f, 0.38f, 0.28f}}, shut[3] = {{0.66f, 0.42f, 0.62f}, {0.74f, 0.02f, 0.66f}, {0.52f, -0.42f, 0.74f}};
    Vec3 joint = hand.position + rotate(hand.rotation, at(finger(side, 0, 0)) - h.wrist);
    for (int k = 0; k < 3; ++k) {
        const Vec3 from = at(finger(side, 0, k)), to = k < 2 ? at(finger(side, 0, k + 1)) : kFingertipAt[side][0], d = mix(open[k], shut[k], grip);
        const Quat turn = swing(to - from, h.fingers * d.x + h.thumb * d.y + h.palm * d.z);
        out[k] = {joint, hand.rotation * turn};
        joint = joint + rotate(out[k].rotation, to - from);
    }
}

}  // namespace

Vec3 fingertipOf(Pose hand, int side, float grip, float trigger) {
    Pose f[15];
    poseFingers(handBone(hand, side), side, grip, trigger, f);
    return f[5].position + rotate(f[5].rotation, kFingertipAt[side][1] - at(finger(side, 1, 2)));
}

BoneMatrix skinMatrix(Bone bone, Pose now) {
    const Vec3 x = rotate(now.rotation, {1, 0, 0}), y = rotate(now.rotation, {0, 1, 0}), z = rotate(now.rotation, {0, 0, 1}), t = now.position - rotate(now.rotation, at(bone));
    return {{{x.x, y.x, z.x, t.x}, {x.y, y.y, z.y, t.y}, {x.z, y.z, z.z, t.z}}};
}

void poseSkeleton(const BodyPose& b, Pose out[kBones]) {
    const auto set = [&](Bone bone, Pose p) { out[int(bone)] = p; };
    const Vec3 up = rotate(b.trunk, {0, 1, 0}), right = rotate(b.trunk, {1, 0, 0}), back = rotate(b.trunk, {0, 0, 1});
    const auto fromNeck = [&](Vec3 made) { return b.neck + rotate(b.trunk, made - kNeckPoint); };
    const auto fromPelvis = [&](Vec3 made) { return b.pelvis + rotate(b.trunk, made - kPelvisPoint); };
    set(Bone::Pelvis, {fromPelvis(at(Bone::Pelvis)), b.trunk});
    set(Bone::Spine, {mix(fromPelvis(at(Bone::Spine)), fromNeck(at(Bone::Spine)), 0.45f), b.trunk});
    set(Bone::Chest, {fromNeck(at(Bone::Chest)), b.trunk});
    const Vec3 headAt = b.head.position + rotate(b.head.rotation, at(Bone::Head) - kEyesAt), neckAt = fromNeck(at(Bone::Neck));
    const Quat between = halfway(b.trunk, b.head.rotation, 0.5f);
    set(Bone::Neck, {neckAt, swing(rotate(between, at(Bone::Head) - at(Bone::Neck)), headAt - neckAt) * between});
    set(Bone::Head, {headAt, b.head.rotation});

    for (int i = 0; i < 2; ++i) {
        const float side = i ? 1.0f : -1.0f;
        const Vec3 shoulder0 = at(on(i, Bone::LUpperArm)), elbow0 = at(on(i, Bone::LForearm)), wrist0 = at(on(i, Bone::LHand));
        const float upper = length(elbow0 - shoulder0), fore = length(wrist0 - elbow0);
        const Vec3 rest = fromNeck(shoulder0);
        Pose hand;
        if (b.tracked[i]) hand = handBone(b.hands[i], i);
        else hand.position = rest + Vec3{0, -0.49f, 0} + right * (side * 0.09f) - back * 0.08f;
        // The shoulder gives a little when reaching far.
        const Vec3 reach = hand.position - rest;
        const Vec3 shoulder = rest + normalize(reach) * clampf(length(reach) - (upper + fore) * 0.97f, 0, 0.12f);
        const Vec3 pole = up * -1.0f + right * (side * 0.55f) + back * 0.35f, elbow = bendJoint(shoulder, hand.position, upper, fore, pole);
        const Vec3 hinge0 = cross(elbow0 - shoulder0, wrist0 - elbow0), hinge = cross(pole, hand.position - shoulder);
        const Quat upperTurn = turnPair(elbow0 - shoulder0, hinge0, elbow - shoulder, hinge), foreTurn = turnPair(wrist0 - elbow0, hinge0, hand.position - elbow, hinge);
        if (!b.tracked[i]) hand.rotation = foreTurn;
        // The forearm turns with the hand, more so towards the wrist.
        const Vec3 along = normalize(hand.position - elbow), a = rotate(foreTurn, hinge0);
        Vec3 c = rotate(hand.rotation, hinge0);
        c = c - along * dot(c, along);
        const float roll = length(c) > 0.05f ? std::atan2(dot(cross(a, c), along), dot(a, c)) : 0;
        set(on(i, Bone::LUpperArm), {shoulder, upperTurn});
        set(on(i, Bone::LForearm), {elbow, spin(along, roll * 0.20f) * foreTurn});
        const Vec3 twist0 = at(on(i, Bone::LTwist));
        set(on(i, Bone::LTwist), {mix(elbow, hand.position, length(twist0 - elbow0) / fore), spin(along, roll * 0.65f) * foreTurn});
        set(on(i, Bone::LHand), hand);
        poseFingers(hand, i, b.tracked[i] ? b.grip[i] : 0.35f, b.tracked[i] ? b.trigger[i] : 0.25f, out + int(finger(i, 0, 0)));

        const Vec3 hip0 = at(on(i, Bone::LThigh)), knee0 = at(on(i, Bone::LShin)), ankle0 = at(on(i, Bone::LFoot));
        const Vec3 hip = fromPelvis(hip0), ankle = b.foot[i] + Vec3{0, ankle0.y, 0};
        const Vec3 knee = bendJoint(hip, ankle, length(knee0 - hip0), length(ankle0 - knee0), b.kneePole[i]);
        const Vec3 bend0{0, 0, -1}, legHinge0 = cross(ankle0 - hip0, bend0), legHinge = cross(ankle - hip, b.kneePole[i]);
        const Quat shinTurn = turnPair(ankle0 - knee0, legHinge0, ankle - knee, legHinge);
        set(on(i, Bone::LThigh), {hip, turnPair(knee0 - hip0, legHinge0, knee - hip, legHinge)});
        set(on(i, Bone::LShin), {knee, shinTurn});
        set(on(i, Bone::LFoot), {ankle, halfway(b.footTurn, shinTurn, b.prone)});
    }
}

}  // namespace vern
