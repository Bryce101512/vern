#include "gun_spec.h"

#include "gun_parts.h"

#include <cmath>

namespace vern {
namespace {

constexpr GunSpec kGuns[] = {
    // Pistol
    {"PISTOL", 15, 8, false, false, 1, 360, 0.004f, 26, 0.085f, 0.020f, 1.0f, {0.019f, 0.072f, 0.100f},
     {0, -0.030f, 0.058f}, {-0.004f, -0.050f, 0.045f}, {0, -0.090f, 0.072f}, {0, 0.052f, 0.060f}, {0, 0.047f, -0.102f}, {0.018f, 0.055f, -0.010f}},
    // Rifle
    {"RIFLE", 30, 11, true, false, 1, 820, 0.0022f, 30, 0.040f, 0.018f, 3.4f, {0.031f, 0.112f, 0.430f},
     {0, -0.062f, 0.1945f}, {0, 0.014f, -0.135f}, {0, -0.046f, 0.0565f}, {0, 0.051f, 0.205f}, {0, 0.030f, -0.4295f}, {0.020f, 0.032f, 0.065f}},
    // Shotgun
    {"SHOTGUN", 6, 1.6f, false, true, 9, 390, 0.030f, 11, 0.160f, 0.050f, 3.2f, {0.026f, 0.085f, 0.430f},
     {0, -0.040f, 0.150f}, {0, 0.000f, -0.170f}, {0, -0.020f, 0.010f}, {0, 0.000f, -0.170f}, {0, 0.034f, -0.435f}, {0.030f, 0.030f, 0.030f}},
    // One rocket at a time, pushed in at the front. What it does is in blast.cpp.
    {"LAUNCHER", 0, 0.8f, false, false, 1, 105, 0, 0, 0.060f, 0.045f, 6.0f, {0.055f, 0.110f, 0.480f},
     {0, -0.055f, 0.040f}, {0, -0.050f, -0.190f}, {0, 0.030f, -0.560f}, {}, {0, 0.030f, -0.500f}, {0, 0.030f, 0.480f}},
    // The helicopter's pair
    {"MINIGUNS", 63, 25, true, false, 4, 800, 0.0070f, 5, 0, 0, 20, {0.05f, 0.05f, 0.45f}, {}, {}, {}, {}, {0, 0, -0.50f}, {0.05f, 0, 0}},
    // The tank's gun: see game/tank.cpp
    {"CANNON", 1, 0.5f, false, false, 1, 230, 0, 0, 0, 0, 900, {0.1f, 0.1f, 1.8f}, {}, {}, {}, {}, {}, {}},
};

}  // namespace

const GunSpec& gunSpec(GunKind kind) { return kGuns[size_t(kind)]; }

Quat handToGun() {
    constexpr float kRise = 0.44f;
    const float a = -(1.5707963f - kRise);
    return {std::sin(a * 0.5f), 0, 0, std::cos(a * 0.5f)};
}

void drawMagazine(DrawList& out, GunKind kind, Pose at) {
    out.model(kind == GunKind::Shotgun ? Gear::ShotgunShell : kind == GunKind::Launcher ? Gear::Rocket : kind == GunKind::Pistol ? Gear::PistolMag : Gear::RifleMag, at);
}

void drawGun(DrawList& out, GunKind kind, Pose gun, const GunState& state, float bolt) {
    const GunSpec& s = gunSpec(kind);
    const Fitted fitted = Fitted::of(state.parts);
    drawParts(out, kind, gun, fitted, kind == GunKind::Pistol ? bolt * 0.036f : 0);
    const auto back = [&](float metres) { return gun * Pose{{0, 0, bolt * metres}, {}}; };
    if (kind == GunKind::Pistol) {
        out.model(Gear::Pistol, gun);
        out.model(Gear::PistolSlide, back(0.036f));
        if (state.magazine) out.model(Gear::PistolMag, gun * Pose{{0, 0.015f, 0.050f}, {std::sin(-0.13f), 0, 0, std::cos(-0.13f)}});
    } else if (kind == GunKind::Rifle) {
        out.model(Gear::Rifle, gun);
        if (!fitted.sight) out.model(Gear::RifleSights, gun);
        out.model(Gear::RifleBolt, back(0.040f));
        out.model(Gear::RifleHandle, back(0.070f));
        out.model(Gear::RifleTrigger, gun);
        if (state.magazine) drawMagazine(out, kind, gun * Pose{s.well, {}});
    } else if (kind == GunKind::Shotgun) {
        out.model(Gear::Shotgun, gun);
        out.model(Gear::ShotgunPump, back(0.085f));
    } else if (kind == GunKind::Launcher) {
        out.model(Gear::Launcher, gun);
        if (state.chambered) drawMagazine(out, kind, gun * Pose{{0, 0.030f, -0.590f}, {}});
    } else {  // six barrels that turn; here `bolt` is how far round they are
        out.model(Gear::Minigun, gun);
        out.model(Gear::MinigunBarrels, gun * Pose{{}, {0, 0, std::sin(bolt * 0.5f), std::cos(bolt * 0.5f)}});
    }
}

}  // namespace vern
