#include "tank.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../render/text.h"

namespace vern {
namespace {
using namespace tank;

constexpr float kLeverLength = 0.56f, kLeverLean = 0.42f;        // radians at full ahead
constexpr Vec3 kHandleFoot{-0.54f, 0.72f, -0.60f};
constexpr float kHandleReach = 0.11f;                            // metres of hand for full speed
constexpr float kShellRadius = 0.048f;

constexpr Paint kArmour{0.105f, 0.115f, 0.070f};
constexpr Paint kArmourDark{0.060f, 0.066f, 0.042f};
constexpr Paint kInside{0.30f, 0.31f, 0.27f};                    // pale, as crews' quarters are
constexpr Paint kBlack{0.020f, 0.020f, 0.022f};
constexpr Paint kRubber{0.018f, 0.018f, 0.019f};
constexpr Paint kSteel{0.20f, 0.20f, 0.21f, Material::Metal};
constexpr Paint kTrackPaint{0.15f, 0.14f, 0.12f, Material::Metal};
constexpr Paint kBrass{0.55f, 0.36f, 0.09f, Material::Metal};
constexpr Paint kAmber{0.85f, 0.55f, 0.06f, Material::Glow};
constexpr Paint kLit{0.75f, 0.78f, 0.76f, Material::Glow};

Quat about(Vec3 axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}
Vec3 leverFoot(int side) { return {-0.50f + (side ? 0.19f : -0.19f), 0.56f, -1.50f}; }

// Shells stand along the back wall and, within the gunner's reach, along the left one.
constexpr int kRacked = 8;
Vec3 rackPlace(int i) { return i < 5 ? Vec3{-0.05f + 0.19f * float(i), 0.08f, 0.84f} : Vec3{-0.86f, 0.08f, 0.22f + 0.19f * float(i - 5)}; }

}  // namespace

Pose Tank::leverPose(int side, float at) {
    const Quat lean = about({1, 0, 0}, -at * kLeverLean);
    return {leverFoot(side) + rotate(lean, {0, kLeverLength, 0}), lean};
}
Pose Tank::handlePose(float x, float y) { return {kHandleFoot + Vec3{x * 0.05f, y * 0.05f, 0}, about({0, 0, 1}, -x * 0.35f) * about({1, 0, 0}, y * 0.3f)}; }

bool Tank::atRack(Vec3 p) {
    for (int i = 0; i < kRacked; ++i) {
        const Vec3 d = p - rackPlace(i);
        if (std::hypot(d.x, d.z) < 0.15f && d.y > -0.05f && d.y < 0.85f) return true;
    }
    return false;
}

Pose Tank::handOnControl(int hand) const {
    const Grab& g = grabs_[hand];
    return (g.what == Held::Handle ? handlePose(handleX_, handleY_) : leverPose(g.what == Held::RightLever, lever_[g.what == Held::RightLever])) * g.onControl;
}

void Tank::letGo() {
    for (Grab& g : grabs_) g = Grab{};
    lever_[0] = lever_[1] = handleX_ = handleY_ = turning_ = 0;
}

TrackCommand Tank::driveWith(const DriverHand hands[2], float stickX, float stickY, float dt) {
    bool held[2] = {};
    for (int i = 0; i < 2; ++i) {
        Grab& g = grabs_[i];
        g.buzz = 0;
        const bool gripping = hands[i].tracked && hands[i].gripping;
        const Vec3 at = hands[i].pose.position;
        if (!gripping) g.what = Held::Nothing;
        if (gripping && !g.wasGripping) {
            int best = -1;
            float nearest = 0.17f;
            for (int side = 0; side < 2; ++side) {
                const Held it = side ? Held::RightLever : Held::LeftLever;
                const float d = length(at - leverPose(side, lever_[side]).position);
                if (d < nearest && grabs_[1 - i].what != it) { nearest = d; best = side; }
            }
            if (best >= 0) {
                g.what = best ? Held::RightLever : Held::LeftLever;
                g.from = at;
                g.at = lever_[best];
                const Pose grip = leverPose(best, lever_[best]);
                g.onControl = {{}, conjugate(grip.rotation) * hands[i].pose.rotation};
                g.buzz = 0.45f;
            }
        }
        g.wasGripping = gripping;
        if (g.what == Held::Nothing) continue;
        const int side = g.what == Held::RightLever;
        held[side] = true;
        const float before = lever_[side];
        lever_[side] = clampf(g.at - (at.z - g.from.z) / (kLeverLength * std::sin(kLeverLean)), -1, 1);
        if (int(before * 5 + 9) != int(lever_[side] * 5 + 9)) g.buzz = 0.15f;  // notches
    }
    if (!held[0] && !held[1]) {
        const float x = std::fabs(stickX) > 0.15f ? stickX : 0, y = std::fabs(stickY) > 0.15f ? stickY : 0;
        const float turn = x * (y < -0.1f ? -0.8f : 0.8f);  // backing up, it turns the way a car would
        const float want[2] = {clampf(y + turn, -1, 1), clampf(y - turn, -1, 1)};
        for (int k = 0; k < 2; ++k) lever_[k] = mixf(lever_[k], want[k], easing(7, dt));
    } else {
        for (int k = 0; k < 2; ++k) if (!held[k]) lever_[k] = mixf(lever_[k], 0, easing(9, dt));  // it springs back
    }
    const auto soft = [](float v) { const float a = clampf((std::fabs(v) - 0.10f) / 0.85f, 0, 1); return std::copysign(a * (0.45f + 0.55f * a), v); };
    TrackCommand c;
    c.left = soft(lever_[0]);
    c.right = soft(lever_[1]);
    c.brake = std::fabs(c.left) + std::fabs(c.right) < 0.02f ? 1.0f : 0.0f;
    return c;
}

void Tank::aimWith(const DriverHand hands[2], float stickX, float stickY, bool works, float dt, float* yaw, float* pitch) {
    bool held = false;
    for (int i = 0; i < 2; ++i) {
        Grab& g = grabs_[i];
        g.buzz = 0;
        const bool gripping = hands[i].tracked && hands[i].gripping;
        const Vec3 at = hands[i].pose.position;
        if (!gripping) g.what = Held::Nothing;
        if (gripping && !g.wasGripping && grabs_[1 - i].what != Held::Handle && length(at - handlePose(handleX_, handleY_).position) < 0.19f) {
            g.what = Held::Handle;
            g.from = at;
            g.onControl = {{}, conjugate(handlePose(handleX_, handleY_).rotation) * hands[i].pose.rotation};
            g.buzz = 0.45f;
        }
        g.wasGripping = gripping;
        if (g.what != Held::Handle) continue;
        held = true;
        handleX_ = clampf((at.x - g.from.x) / kHandleReach, -1, 1);
        handleY_ = clampf((at.y - g.from.y) / kHandleReach, -1, 1);
    }
    if (!held) {
        handleX_ = std::fabs(stickX) > 0.15f ? stickX : 0;
        handleY_ = std::fabs(stickY) > 0.15f ? stickY : 0;
    }
    // Slow near the middle, for the last bit of aiming.
    const auto soft = [](float v) { const float a = clampf((std::fabs(v) - 0.08f) / 0.92f, 0, 1); return std::copysign(a * (0.12f + 0.88f * a), v); };
    const float turn = works ? soft(handleX_) : 0, raise = works ? soft(handleY_) : 0;
    *yaw -= turn * kTurnRate * dt;
    if (*yaw > 3.14159265f) *yaw -= 6.2831853f;
    if (*yaw < -3.14159265f) *yaw += 6.2831853f;
    *pitch = clampf(*pitch + raise * kRaiseRate * dt, kLowest, kHighest);
    turning_ = std::max(std::fabs(turn), std::fabs(raise) * 0.6f);
}

// ------------------------------------------------------------------- looks

void drawShell(DrawList& out, Pose at, bool caseOnly) {
    const Vec3 up = rotate(at.rotation, {0, 1, 0});
    out.limb(at.position, at.position + up * 0.40f, kShellRadius, kShellRadius, kBrass, false, false);
    out.limb(at.position, at.position + up * 0.018f, kShellRadius * 1.14f, kShellRadius * 1.14f, kBrass, false, false);
    if (caseOnly) return;
    out.limb(at.position + up * 0.40f, at.position + up * 0.50f, kShellRadius * 0.92f, kShellRadius * 0.92f, {0.05f, 0.055f, 0.045f}, false, false);
    out.limb(at.position + up * 0.50f, at.position + up * 0.64f, kShellRadius * 0.92f, 0.008f, {0.05f, 0.055f, 0.045f}, false, true);
    out.limb(at.position + up * 0.455f, at.position + up * 0.47f, kShellRadius * 0.95f, kShellRadius * 0.95f, {0.60f, 0.45f, 0.06f}, false, false);
}

void Tank::draw(DrawList& out, Pose pose, const TankNet& state, const CarSkin& skin, uint8_t slot, const Look& look, float dt) {
    recoil_ = std::max(0.0f, recoil_ - dt * (recoil_ > 0.85f ? 1.2f : 1.9f));
    const bool dead = look.health <= 0;
    const auto burnt = [&](Paint p) { return dead ? Paint{p.r * 0.22f, p.g * 0.20f, p.b * 0.20f, p.material} : p; };
    CarDraw car;
    car.model = 3;
    car.slot = slot;
    car.version = skin.version();
    car.vertices = &skin.vertices();
    car.pose = pose;
    car.sun = out.sun;
    car.ambient = out.ambient;
    for (Paint& p : car.paints) p = burnt(kArmour);
    const auto set = [&](CarPart p, Paint c) { car.paints[size_t(p)] = c; };
    set(CarPart::Dark, burnt(kArmourDark));
    set(CarPart::Black, kBlack);
    set(CarPart::Steel, kSteel);
    set(CarPart::HeadlightLeft, {0.60f, 0.62f, 0.62f});
    set(CarPart::HeadlightRight, {0.60f, 0.62f, 0.62f});
    set(CarPart::TailLights, {0.35f, 0.02f, 0.02f});
    out.cars.push_back(car);

    const Pose outer = out.space;
    const float far = length(pose.position - (look.inside ? pose.position : Vec3{out.eye.x, out.eye.y, out.eye.z}));
    out.space = pose;
    const auto box = [&](Vec3 c, Vec3 half, Paint p, bool round = false) { out.add(round ? Shape::RoundedBox : Shape::Cube, {c, {}}, half, p); };

    // ------------------------------------------------ wheels and tracks
    for (int side = 0; side < 2; ++side) {
        const float s = side ? 1.0f : -1.0f;
        rolled_[side] += state.speed[side] * dt;
        rolled_[side] = std::fmod(rolled_[side], 1000.0f);
        Vec3 centre[kWheels];
        for (int i = 0; i < kWheels; ++i) {
            const bool end = i == 0 || i == kWheels - 1;
            const float r = end ? kEndRadius : kWheelRadius;
            centre[i] = wheelTop(side, i) - Vec3{0, look.ground[side][i], 0};
            const float a = -rolled_[side] / r;
            const Vec3 u{0, std::cos(a), std::sin(a)}, v{0, -std::sin(a), std::cos(a)}, axle{s, 0, 0};
            out.add(Shape::Cylinder, centre[i], u * (r - 0.035f), axle * 0.17f, v * (r - 0.035f) * -s, end ? burnt(kArmourDark) : kRubber);
            if (far > 70) continue;
            out.add(Shape::Cylinder, centre[i] + axle * 0.10f, u * (r * 0.66f), axle * 0.08f, v * (r * 0.66f) * -s, burnt(kArmour));
            for (int k = 0; k < (far < 25 ? 6 : 0); ++k) { const float b = 1.0472f * float(k); out.ball(centre[i] + axle * 0.185f + (u * std::cos(b) + v * std::sin(b)) * (r * 0.42f), 0.020f, kSteel); }
        }
        // The track: round the ends and under the wheels, over the top with a sag.
        Vec3 path[40];
        int n = 0;
        const auto arc = [&](Vec3 c, float r, float from, float to, int steps) { for (int k = 0; k <= steps; ++k) { const float a = mixf(from, to, float(k) / float(steps)); path[n++] = c + Vec3{0, std::sin(a) * r, std::cos(a) * r}; } };
        constexpr float kPi = 3.14159265f;
        arc(centre[0], kEndRadius, kPi * 0.5f, kPi * 1.30f, 5);                            // front, from the top down
        for (int i = 1; i < kWheels - 1; ++i) path[n++] = centre[i] - Vec3{0, kWheelRadius, 0};
        arc(centre[kWheels - 1], kEndRadius, kPi * 1.70f, kPi * 2.5f, 5);                  // and up at the back
        const Vec3 last = path[n - 1];
        for (int k = 1; k < 5; ++k) { const float t = float(k) / 5; path[n++] = mix(last, path[0], t) - Vec3{0, 0.05f * std::sin(t * kPi), 0}; }
        float total = 0;
        for (int k = 0; k < n; ++k) total += length(path[(k + 1) % n] - path[k]);
        const int links = far < 30 ? 64 : far < 90 ? 34 : 18;
        const float pitch = total / float(links);
        float want = std::fmod(-rolled_[side], pitch);
        if (want < 0) want += pitch;
        float gone = 0;
        for (int k = 0; k < n; ++k) {
            const Vec3 a = path[k], d = path[(k + 1) % n] - a;
            const float len = length(d);
            const Vec3 along = d * (1 / std::max(len, 1e-4f)), outward = cross(along, {1, 0, 0}) * -1.0f;
            for (; want < gone + len; want += pitch) {
                const Vec3 at = a + along * (want - gone) + outward * 0.030f;
                out.add(Shape::Cube, at, Vec3{kTrackWidth * 0.5f, 0, 0}, outward * 0.032f, along * (pitch * 0.45f), burnt(kTrackPaint));
                if (far < 18) out.add(Shape::Cube, at + outward * 0.036f, Vec3{kTrackWidth * 0.46f, 0, 0}, outward * 0.010f, along * (pitch * 0.14f), kBlack);
            }
            gone += len;
        }
    }

    // ------------------------------------------------ the driver's place
    if (far < 30) {
        const Vec3 c = seatCushion(Seat::TankDriver);
        box(c - Vec3{0, 0.06f, 0}, {0.20f, 0.05f, 0.19f}, kBlack, true);
        for (int side = 0; side < 2; ++side) {
            const Pose top = leverPose(side, state.lever[side]);
            out.limb(leverFoot(side), top.position, 0.016f, 0.014f, kSteel, false, false);
            out.limb(top.position + rotate(top.rotation, {0, 0.065f, 0}), top.position - rotate(top.rotation, {0, 0.075f, 0}), 0.021f, 0.023f, look.occupied[int(Seat::TankDriver)] ? kBlack : kAmber);
        }
    }
    for (Seat s : {Seat::TankDriver, Seat::Gunner, Seat::Loader}) {  // steps and grab rails
        const Vec3 h = seatHandle(s);
        const float side = std::copysign(1.0f, h.x);
        const Paint grip = look.occupied[int(s)] ? kSteel : kAmber;
        out.limb(h - Vec3{0, 0, 0.13f}, h + Vec3{0, 0, 0.13f}, 0.016f, 0.016f, grip);
        for (float e : {-1.0f, 1.0f}) out.limb(h + Vec3{0, 0, 0.13f * e}, h + Vec3{-side * 0.08f, 0, 0.13f * e}, 0.012f, 0.012f, kBlack, false, false);
    }

    // ------------------------------------------------ the turret
    out.space = pose * turretPose(state.yaw);
    const Paint armour = burnt(kArmour), dark = burnt(kArmourDark), inside = burnt(kInside);
    out.add(Shape::Cylinder, {{0, 0.02f, 0}, {}}, {1.06f, 0.035f, 1.06f}, dark);
    // Plates: flat sides, slanted cheeks at the front, a bustle behind.
    const auto plate = [&](Vec3 a, Vec3 b, float h0, float h1, float in) {  // along the ground from a to b, leaning in at the top
        const Vec3 along = (b - a) * 0.5f, face = normalize(cross(along, {0, 1, 0}));
        const Vec3 low = (a + b) * 0.5f, up = Vec3{0, (h1 - h0) * 0.5f, 0} - face * (in * 0.5f);
        const Vec3 c = low + Vec3{0, (h0 + h1) * 0.5f, 0} - face * (in * 0.5f);
        out.add(Shape::Cube, c, along, up, face * 0.030f, armour);
        if (look.inside) out.add(Shape::Cube, c - face * 0.034f, along * 0.985f, up * 0.97f, face * 0.006f, inside);
    };
    const Vec3 ring[] = {{0.34f, 0, -1.06f}, {0.86f, 0, -0.72f}, {1.06f, 0, 0.10f}, {0.94f, 0, 1.02f}, {-0.94f, 0, 1.02f}, {-1.06f, 0, 0.10f}, {-0.86f, 0, -0.72f}, {-0.34f, 0, -1.06f}};
    for (int k = 0; k + 1 < 8; ++k) plate(ring[k + 1], ring[k], 0.05f, kWall, 0.07f);
    plate(ring[0], ring[7], 0.05f, 0.34f, 0.0f);   // below the gun
    for (int k = 0; k + 1 < 8; ++k) out.limb(ring[k] * 0.935f + Vec3{0, kWall, 0}, ring[k + 1] * 0.935f + Vec3{0, kWall, 0}, 0.035f, 0.035f, dark);  // rim
    box({0, 0.40f, 1.22f}, {0.66f, 0.22f, 0.17f}, armour, true);  // bustle
    if (far < 60) {
        out.limb({0.80f, kWall - 0.1f, 0.95f}, {0.80f, 2.05f, 1.02f}, 0.008f, 0.004f, kBlack, false, false);  // aerial
        for (float s : {-1.0f, 1.0f}) for (int k = 0; k < 3; ++k) out.limb({s * 1.05f, 0.30f + 0.10f * float(k), -0.42f - 0.10f * float(k)}, {s * 1.16f, 0.38f + 0.10f * float(k), -0.52f - 0.10f * float(k)}, 0.040f, 0.040f, dark, false, false);  // smoke pots
    }
    // The gun.
    const Pose gun{kTrunnion, about({1, 0, 0}, state.pitch)};
    const float back = 0.34f * smooth01(std::min(1.0f, recoil_ * 1.15f));
    out.space = pose * turretPose(state.yaw) * gun;
    out.limb({-0.36f, 0, 0}, {0.36f, 0, 0}, 0.16f, 0.16f, armour, false, false);
    box({0, 0, -0.16f}, {0.25f, 0.19f, 0.10f}, armour, true);                                  // mantlet
    const auto along = [&](float from, float to, float r0, float r1, Paint p) { out.limb({0, 0, back - from}, {0, 0, back - to}, r0, r1, p, false, false); };
    along(0.20f, 1.20f, 0.088f, 0.076f, armour);
    along(1.20f, kBarrel - 0.30f, 0.064f, 0.056f, armour);
    along(1.55f, 1.95f, 0.088f, 0.088f, dark);                                                 // fume extractor
    along(kBarrel - 0.30f, kBarrel, 0.088f, 0.088f, dark);                                     // muzzle brake
    for (float s : {-1.0f, 1.0f}) box({s * 0.082f, 0, back - kBarrel + 0.15f}, {0.012f, 0.045f, 0.07f}, kBlack);
    along(kBarrel, kBarrel + 0.004f, 0.050f, 0.050f, kBlack);
    along(-kBreech, 0.10f, 0.095f, 0.095f, kSteel);
    box({0, 0, back + kBreech}, {0.135f, 0.135f, 0.10f}, kSteel, true);                        // breech ring
    const float open = state.loaded ? 0.0f : 0.15f;                                            // its block drops to open
    box({0, -open, back + kBreech + 0.055f}, {0.075f, 0.075f, 0.055f}, {0.30f, 0.30f, 0.31f, Material::Metal});
    if (!state.loaded) out.add(Shape::Cylinder, {{0, 0, back + kBreech + 0.102f}, about({1, 0, 0}, 1.5707963f)}, {0.058f, 0.002f, 0.058f}, kBlack);

    out.space = pose * turretPose(state.yaw);
    if (far < 25) {
        for (int i = 0; i < kRacked; ++i) drawShell(out, {rackPlace(i), {}}, false);
        box({0.33f, 0.20f, 0.84f}, {0.50f, 0.012f, 0.065f}, dark);
        box({-0.86f, 0.20f, 0.41f}, {0.065f, 0.012f, 0.28f}, dark);
        for (Seat s : {Seat::Gunner, Seat::Loader}) box(seatCushion(s) - Vec3{0, 0.05f, 0}, {0.19f, 0.04f, 0.17f}, kBlack, true);
        const Pose h = handlePose(handleX_, handleY_);
        box(kHandleFoot + Vec3{0, -0.02f, -0.13f}, {0.10f, 0.09f, 0.05f}, dark, true);
        out.limb(kHandleFoot + Vec3{0, -0.02f, -0.10f}, h.position, 0.016f, 0.016f, kSteel, false, false);
        out.limb(h.position + rotate(h.rotation, {0, 0.065f, 0}), h.position - rotate(h.rotation, {0, 0.07f, 0}), 0.021f, 0.023f, look.occupied[int(Seat::Gunner)] ? kBlack : kAmber);
    }
    out.space = outer;
}

}  // namespace vern
