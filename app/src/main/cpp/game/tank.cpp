#include "tank.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "displays.h"

namespace vern {
namespace {
using namespace tank;

constexpr float kLeverLength = 0.50f, kLeverLean = 0.36f;        // radians at full ahead
constexpr Vec3 kHandleFoot{-0.40f, 0.08f, -0.78f};
constexpr float kHandleReach = 0.11f;                            // metres of hand for full speed

constexpr Paint kAmber{0.85f, 0.55f, 0.06f, Material::Glow};
constexpr float kInsideLight = 0.12f;                            // of the sky's; the rest comes from lamps in the model
// Displays, as tools/gear/tank.py fits them: in the tank's space for the driver, in the turret's for the others.
constexpr Display kDriveScreen{{-0.5000f, 0.9867f, -1.7245f}, {1, 0, 0}, {0, 0.8776f, -0.4794f}, 0.32f, 0.145f};
constexpr Display kDriverMap{{-0.1356f, 0.9923f, -1.7222f}, {0.9759f, 0, 0.2182f}, {0.1046f, 0.8776f, -0.4679f}, 0.22f, 0.15f};
constexpr Display kTurretScreen{{-0.9671f, 0.2700f, -0.4182f}, {0.0998f, 0, -0.9950f}, {0, 1, 0}, 0.26f, 0.15f};
constexpr Display kBreechScreen{{-0.6700f, 0.1210f, -0.9549f}, {1, 0, 0}, {0, 0.9004f, -0.4350f}, 0.24f, 0.11f};
constexpr Display kCommandMap{{0.8451f, 0.5024f, 0.6546f}, {-0.3429f, 0, 0.9394f}, {0.1404f, 0.9888f, 0.0512f}, 0.24f, 0.17f};

Quat about(Vec3 axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}
Vec3 leverFoot(int side) { return {-0.50f + (side ? 0.19f : -0.19f), 0.56f, -1.58f}; }

// Shells: ten lying in the back of the turret, three standing within the gunner's reach.
constexpr int kLying = 10, kRacked = 13;
Pose rackPlace(int i) {
    if (i >= kLying) return {{-0.77f, -0.34f, 0.13f + 0.19f * float(i - kLying)}, {}};
    return {{-0.40f + 0.20f * float(i % 5), i < 5 ? 0.305f : 0.565f, 1.02f}, about({1, 0, 0}, 1.5707963f)};
}

}  // namespace

Pose Tank::leverPose(int side, float at) {
    const Quat lean = about({1, 0, 0}, -at * kLeverLean);
    return {leverFoot(side) + rotate(lean, {0, kLeverLength, 0}), lean};
}
Pose Tank::handlePose(float x, float y) { return {kHandleFoot + Vec3{x * 0.05f, y * 0.05f, 0}, about({0, 0, 1}, -x * 0.35f) * about({1, 0, 0}, y * 0.3f)}; }

bool Tank::atRack(Vec3 p) {
    for (int i = 0; i < kRacked; ++i) {
        const Vec3 d = (inverse(rackPlace(i)) * Pose{p, {}}).position;
        if (std::hypot(d.x, d.z) < 0.15f && d.y > -0.12f && d.y < 0.75f) return true;
    }
    return false;
}

Pose Tank::handOnControl(int hand) const {
    const Grab& g = grabs_[hand];
    return (g.what == Held::Handle ? handlePose(handleX_, handleY_) : leverPose(g.what == Held::RightLever, lever_[g.what == Held::RightLever])) * g.onControl;
}

void Tank::letGo() {
    for (Grab& g : grabs_) g = Grab{};
    lever_[0] = lever_[1] = handleX_ = handleY_ = turning_ = aimX_ = aimY_ = 0;
}

// A heavy thing gathers speed and turns in slowly. Nothing here ever jumps.
TrackCommand Tank::ramp(float speed, float turn, float dt) {
    const float rate = std::fabs(speed) > std::fabs(speed_) && speed * speed_ >= 0 ? kPickUp : kSlowDown;
    const float change = clampf((speed - speed_) * 3.0f, -rate, rate);  // eases in to the speed it is after
    effort_ += (clampf(std::fabs(speed) / kTopSpeed * 0.6f + std::max(0.0f, change * (speed_ >= 0 ? 1.0f : -1.0f)) / kPickUp * 0.5f + std::fabs(turn) * 0.4f, 0, 1) - effort_) * easing(4, dt);
    speed_ += change * dt;
    const float push = clampf((turn - turn_) * 5.0f, -1.45f, 1.45f);
    turnPush_ += (push - turnPush_) * easing(9, dt);
    turn_ += turnPush_ * dt;
    if (std::fabs(speed) < 0.01f && std::fabs(speed_) < 0.03f) speed_ = 0;
    if (std::fabs(turn) < 0.005f && std::fabs(turn_) < 0.01f) turn_ = turnPush_ = 0;
    return {speed_ - turn_ * kHalfTrack, speed_ + turn_ * kHalfTrack};
}

TrackCommand Tank::rollOut(float dt) { return ramp(0, 0, dt); }

TrackCommand Tank::driveWith(const DriverHand hands[2], float stickX, float stickY, float power, float dt) {
    bool held[2] = {};
    for (int i = 0; i < 2; ++i) {
        Grab& g = grabs_[i];
        g.buzz = 0;
        const bool gripping = hands[i].tracked && hands[i].gripping;
        const Vec3 at = hands[i].pose.position;
        if (!gripping) g.what = Held::Nothing;
        if (gripping && !g.wasGripping) {
            int best = -1;
            float nearest = 0.20f;
            for (int side = 0; side < 2; ++side) {
                const Held it = side ? Held::RightLever : Held::LeftLever;
                const float d = length(at - leverPose(side, lever_[side]).position);
                if (d < nearest && grabs_[1 - i].what != it) { nearest = d; best = side; }
            }
            if (best >= 0) {
                g.what = best ? Held::RightLever : Held::LeftLever;
                g.from = at;
                g.at = lever_[best];
                handSmooth_[best] = lever_[best];
                const Pose grip = leverPose(best, lever_[best]);
                g.onControl = {{}, conjugate(grip.rotation) * hands[i].pose.rotation};
                g.buzz = 0.45f;
            }
        }
        g.wasGripping = gripping;
        if (g.what == Held::Nothing) continue;
        const int side = g.what == Held::RightLever;
        held[side] = true;
        // Hands tremble. The lever follows them closely, but not every twitch.
        const float want = clampf(g.at - (at.z - g.from.z) / (kLeverLength * std::sin(kLeverLean)), -1, 1), before = lever_[side];
        handSmooth_[side] += (want - handSmooth_[side]) * easing(22, dt);
        lever_[side] = handSmooth_[side];
        if ((std::fabs(before) < 0.07f) != (std::fabs(lever_[side]) < 0.07f)) g.buzz = 0.12f;  // you feel where the middle is
    }
    float ahead = 0, turn = 0;
    if (held[0] || held[1]) {
        for (int k = 0; k < 2; ++k) if (!held[k]) lever_[k] = mixf(lever_[k], 0, easing(6, dt));  // it springs back
        const auto soft = [](float v) { return std::copysign(clampf((std::fabs(v) - 0.07f) / 0.86f, 0, 1), v); };
        const float l = soft(lever_[0]), r = soft(lever_[1]);
        ahead = (l + r) * 0.5f;
        // Nobody holds two levers exactly level: a small difference means straight on.
        const float apart = (r - l) * 0.5f;
        turn = std::copysign(std::pow(clampf((std::fabs(apart) - 0.11f) / 0.60f, 0, 1), 1.35f), apart);
    } else {
        const float x = std::fabs(stickX) > 0.15f ? std::copysign((std::fabs(stickX) - 0.15f) / 0.85f, stickX) : 0, y = std::fabs(stickY) > 0.15f ? std::copysign((std::fabs(stickY) - 0.15f) / 0.85f, stickY) : 0;
        ahead = y;
        turn = -std::copysign(std::pow(std::fabs(x), 1.4f), x) * (y < -0.1f ? -1.0f : 1.0f);  // backing up, it turns the way a car would
        const float show[2] = {clampf(y - turn, -1, 1), clampf(y + turn, -1, 1)};
        for (int k = 0; k < 2; ++k) lever_[k] = mixf(lever_[k], show[k], easing(7, dt));
    }
    const float curve = ahead * (0.45f + 0.55f * std::fabs(ahead));  // fine control when creeping
    return ramp(curve * (ahead >= 0 ? kTopSpeed : kBackSpeed) * power, turn * kSharpest * std::min(1.0f, power * 1.5f), dt);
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
        handleX_ += (clampf((at.x - g.from.x) / kHandleReach, -1, 1) - handleX_) * easing(18, dt);
        handleY_ += (clampf((at.y - g.from.y) / kHandleReach, -1, 1) - handleY_) * easing(18, dt);
    }
    if (!held) {
        handleX_ = std::fabs(stickX) > 0.15f ? stickX : 0;
        handleY_ = std::fabs(stickY) > 0.15f ? stickY : 0;
    }
    // Slow near the middle, for the last bit of aiming.
    const auto soft = [](float v) { const float a = clampf((std::fabs(v) - 0.08f) / 0.92f, 0, 1); return std::copysign(a * (0.12f + 0.88f * a), v); };
    const float turn = works ? soft(handleX_) : 0, raise = works ? soft(handleY_) : 0;
    // The motor has to get all that steel moving, and stop it again.
    aimX_ += clampf(turn - aimX_, -3.2f * dt, 3.2f * dt);
    aimY_ += clampf(raise - aimY_, -4.0f * dt, 4.0f * dt);
    *yaw -= aimX_ * kTurnRate * dt;
    if (*yaw > 3.14159265f) *yaw -= 6.2831853f;
    if (*yaw < -3.14159265f) *yaw += 6.2831853f;
    *pitch = clampf(*pitch + aimY_ * kRaiseRate * dt, kLowest, kHighest);
    turning_ = std::max(std::fabs(aimX_), std::fabs(aimY_) * 0.6f);
}

// ------------------------------------------------------------------- looks

void drawShell(DrawList& out, Pose at, bool caseOnly) { out.model(caseOnly ? Gear::TankCase : Gear::TankShell, at); }

namespace {
std::string degrees(float radians) {
    int d = int(std::lround(radians * 57.29578f)) % 360;
    return std::to_string(d < 0 ? d + 360 : d) + kDegree;
}
}  // namespace

void Tank::draw(DrawList& out, Pose pose, const TankNet& state, const Look& look, float dt) {
    recoil_ = std::max(0.0f, recoil_ - dt * (recoil_ > 0.85f ? 1.2f : 1.9f));
    const Coat armour{{1, 1, 1}, 0, look.health <= 0 ? 1.0f : 0.0f};
    const Pose outer = out.space;
    const float lamp = out.lamp, sky = out.ambient, far = length(pose.position - out.eye);
    const auto outdoors = [&](float share = 1) { out.lamp = lamp * share; out.ambient = sky * share; };
    const auto indoors = [&] { out.lamp = 0; out.ambient = kInsideLight; };
    out.space = pose;
    out.model(Gear::TankHull, {}, armour);

    // ------------------------------------------------ wheels and tracks
    outdoors(0.55f);  // behind the skirts
    const Quat round = about({0, 1, 0}, 3.14159265f);
    for (int side = 0; side < 2; ++side) {
        rolled_[side] += state.speed[side] * dt;
        rolled_[side] = std::fmod(rolled_[side], 1000.0f);
        Vec3 centre[kWheels];
        for (int i = 0; i < kWheels; ++i) {
            const bool end = i == 0 || i == kWheels - 1;
            centre[i] = wheelTop(side, i) - Vec3{0, look.ground[side][i], 0};
            const Quat turned = about({1, 0, 0}, -rolled_[side] / (end ? kEndRadius : kWheelRadius));
            out.model(end ? Gear::TankSprocket : Gear::TankWheel, {centre[i], side ? turned : turned * round}, armour);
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
        const int links = far < 45 ? 64 : far < 110 ? 32 : 16, lod = far < 9 ? 0 : far < 30 ? 1 : 2;
        const float pitch = total / float(links), stretch = pitch / (kTrackPitch * 1.0f);
        float want = std::fmod(-rolled_[side], pitch);
        if (want < 0) want += pitch;
        float gone = 0;
        for (int k = 0; k < n; ++k) {
            const Vec3 a = path[k], d = path[(k + 1) % n] - a;
            const float len = length(d);
            const Vec3 along = d * (1 / std::max(len, 1e-4f)), outward = cross(along, {1, 0, 0}) * -1.0f;
            const Quat lie = about({1, 0, 0}, std::atan2(-along.y, along.z));
            for (; want < gone + len; want += pitch) out.model(Gear::TankLink, {a + along * (want - gone) + outward * 0.034f, lie}, {}, lod, {1, 1, stretch});
            gone += len;
        }
    }
    outdoors();

    // ------------------------------------------------ the driver's place
    if (look.inside) {
        indoors();
        out.model(Gear::TankDriverRoom, {});
        const float yaw = yawOf(pose.rotation), mph = std::fabs(state.speed[0] + state.speed[1]) * 0.5f * 2.23694f;
        const Display& d = kDriveScreen;
        write(out, d, std::to_string(int(mph + 0.5f)), 0.19f, 0.44f, 0.046f, kScreenText);
        write(out, d, "MPH", 0.19f, 0.84f, 0.013f, kScreenDim);
        write(out, d, "ARMOUR", 0.83f, 0.14f, 0.0105f, kScreenDim);
        write(out, d, std::to_string(int(std::ceil(clampf(look.health, 0, 1) * 100))) + "%", 0.83f, 0.34f, 0.020f, look.health > 0.6f ? kScreenGood : look.health > 0.3f ? kScreenWarn : kScreenAlarm);
        write(out, d, "HEADING", 0.83f, 0.60f, 0.0105f, kScreenDim);
        write(out, d, degrees(-yaw), 0.83f, 0.80f, 0.020f, kScreenText);
        drawYouAreHere(out, kDriverMap, pose.position, yaw);
        for (int side = 0; side < 2; ++side) {
            const Pose top = leverPose(side, state.lever[side]);
            out.model(Gear::TankLever, {leverFoot(side), top.rotation});
            if (!look.occupied[int(Seat::TankDriver)]) out.limb(top.position - rotate(top.rotation, {0, 0.03f, 0}), top.position + rotate(top.rotation, {0, 0.03f, 0}), 0.026f, 0.026f, kAmber, false, false);
        }
        outdoors();
    }
    if (far < 30)
        for (Seat s : {Seat::TankDriver, Seat::Gunner, Seat::Loader}) {  // the rails you grab to get in
            const Vec3 h = seatHandle(s);
            if (!look.occupied[int(s)]) out.limb(h - Vec3{0, 0, 0.09f}, h + Vec3{0, 0, 0.09f}, 0.021f, 0.021f, kAmber, false, false);
        }

    // ------------------------------------------------ the turret and its gun
    const Pose turret = pose * turretPose(state.yaw), gun = pose * gunPose(state.yaw, state.pitch);
    const Pose kicked{{0, 0, 0.34f * smooth01(std::min(1.0f, recoil_ * 1.15f))}, {}};
    out.space = turret;
    out.model(Gear::TankTurret, {}, armour);
    out.space = gun;
    out.model(Gear::TankMantlet, {}, armour);
    out.model(Gear::TankBarrel, kicked, armour);
    if (look.inside) {
        indoors();
        out.lamp = 0.5f;  // bare metal mirrors the lamps
        out.model(Gear::TankBreech, kicked);
        out.model(Gear::TankBlock, kicked * Pose{{0, state.loaded ? 0.0f : -0.165f, 0}, {}});  // it drops to open
        out.lamp = 0;
        out.space = turret;
        out.model(Gear::TankTurretRoom, {});
        out.lamp = 0.5f;
        for (int i = 0; i < kRacked; ++i) out.model(Gear::TankShell, rackPlace(i), {}, 1);
        out.lamp = 0;
        // Which way the hull lies under the gun, seen from above: two tracks and the front.
        const Display& t = kTurretScreen;
        const Vec3 middle = t.at(0.34f, 0.52f);
        const float c = std::cos(-state.yaw), n = std::sin(-state.yaw);
        const Vec3 ahead = t.up * c - t.right * n, aside = t.right * c + t.up * n, face = cross(t.right, t.up) * 0.0004f;
        for (float s : {-1.0f, 1.0f}) out.add(Shape::Cube, middle + aside * (0.0165f * s), aside * 0.0050f, ahead * 0.0330f, face, kScreenGood);
        out.add(Shape::Cube, middle, aside * 0.0115f, ahead * 0.0280f, face, {0.02f, 0.10f, 0.05f, Material::Glow});
        drawText(out, std::string(1, kPointer), middle + ahead * 0.014f + face * 2.0f, aside, ahead, 0.014f, kScreenGood);
        for (float s : {-1.0f, 1.0f}) out.add(Shape::Cube, middle + t.right * (0.0022f * s) + t.up * 0.027f + face * 3.0f, t.right * 0.0006f, t.up * 0.026f, face, kScreenText);  // the gun
        write(out, t, "TURRET", 0.83f, 0.14f, 0.0105f, kScreenDim);
        write(out, t, degrees(-state.yaw), 0.83f, 0.34f, 0.020f, kScreenText);
        write(out, t, "GUN", 0.83f, 0.58f, 0.0105f, kScreenDim);
        const int raised = int(std::lround(state.pitch * 57.29578f));
        write(out, t, (raised > 0 ? "+" : "") + std::to_string(raised) + kDegree, 0.83f, 0.78f, 0.020f, kScreenText);
        const bool kicking = recoil_ > 0.5f;
        write(out, kBreechScreen, "BREECH", 0.5f, 0.14f, 0.0125f, kScreenDim);
        write(out, kBreechScreen, kicking ? "FIRED" : state.loaded ? "LOADED" : "EMPTY", 0.5f, 0.62f, 0.034f, kicking ? kScreenAlarm : state.loaded ? kScreenGood : kScreenWarn);
        drawYouAreHere(out, kCommandMap, pose.position, yawOf(pose.rotation));
        const Pose h = handlePose(handleX_, handleY_);
        out.model(Gear::TankHandle, h);
        if (!look.occupied[int(Seat::Gunner)]) out.limb(h.position - Vec3{0, 0.03f, 0}, h.position + Vec3{0, 0.03f, 0}, 0.027f, 0.027f, kAmber, false, false);
        outdoors();
    }
    out.space = outer;
}

}  // namespace vern
