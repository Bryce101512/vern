#include "gun_spec.h"

#include <cmath>

namespace vern {
namespace {

constexpr Paint kSteel{0.030f, 0.031f, 0.034f, Material::Metal};
constexpr Paint kFrame{0.022f, 0.023f, 0.022f};
constexpr Paint kTan{0.17f, 0.135f, 0.080f};
constexpr Paint kOlive{0.060f, 0.072f, 0.036f};
constexpr Paint kBrass{0.55f, 0.36f, 0.09f, Material::Metal};
constexpr Paint kShell{0.33f, 0.030f, 0.025f};
constexpr Paint kDot{0.15f, 1.0f, 0.25f, Material::Glow};

constexpr GunSpec kGuns[] = {
    // Pistol
    {"PISTOL", 15, 8, false, false, 1, 360, 0.004f, 26, 0.085f, 0.020f, 1.0f, {0.019f, 0.072f, 0.100f},
     {0, -0.030f, 0.058f}, {-0.004f, -0.050f, 0.045f}, {0, -0.090f, 0.072f}, {0, 0.052f, 0.060f}, {0, 0.047f, -0.102f}, {0.018f, 0.055f, -0.010f}},
    // Rifle
    {"RIFLE", 30, 11, true, false, 1, 820, 0.0022f, 30, 0.040f, 0.018f, 3.4f, {0.028f, 0.105f, 0.400f},
     {0, -0.045f, 0.120f}, {0, 0.012f, -0.190f}, {0, -0.040f, -0.005f}, {0, 0.070f, 0.110f}, {0, 0.030f, -0.405f}, {0.030f, 0.035f, 0.020f}},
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
    const auto box = [&](Vec3 c, Vec3 half, Paint p, bool round = true) { out.add(round ? Shape::RoundedBox : Shape::Cube, {at.position + rotate(at.rotation, c), at.rotation}, half, p); };
    if (kind == GunKind::Shotgun) {
        const Vec3 along = rotate(at.rotation, {0, 0, -1}), up = rotate(at.rotation, {0, 1, 0}), side = rotate(at.rotation, {1, 0, 0});
        out.add(Shape::Cylinder, at.position, side * 0.0105f, along * 0.030f, up * -0.0105f, kShell);
        out.add(Shape::Cylinder, at.position - along * 0.026f, side * 0.0115f, along * 0.007f, up * -0.0115f, kBrass);
    } else if (kind == GunKind::Launcher) {  // a rocket: the hand is round its nose
        const auto on = [&](float z) { return at.position + rotate(at.rotation, {0, 0, z}); };
        out.limb(on(0.10f), on(-0.06f), 0.036f, 0.036f, kOlive, false, false);
        out.limb(on(-0.06f), on(-0.20f), 0.036f, 0.008f, kOlive, false, true);
        out.limb(on(0.10f), on(0.18f), 0.034f, 0.016f, kOlive, false, false);
        out.limb(on(0.18f), on(0.42f), 0.016f, 0.016f, kSteel, false, false);
    } else if (kind == GunKind::Pistol) {
        box({0, -0.050f, 0}, {0.011f, 0.055f, 0.017f}, kSteel);
        box({0, -0.108f, 0}, {0.014f, 0.006f, 0.021f}, kFrame);
        box({0, 0.006f, -0.002f}, {0.0045f, 0.004f, 0.012f}, kBrass);
    } else {
        box({0, -0.055f, 0}, {0.013f, 0.062f, 0.032f}, kFrame);
        box({0, -0.125f, -0.010f}, {0.014f, 0.028f, 0.031f}, kFrame);
        box({0, 0.008f, -0.002f}, {0.005f, 0.005f, 0.024f}, kBrass);
    }
}

void drawGun(DrawList& out, GunKind kind, Pose gun, const GunState& state, float bolt) {
    const auto at = [&](Vec3 v) { return gun.position + rotate(gun.rotation, v); };
    const auto box = [&](Vec3 c, Vec3 half, Paint p, bool round = true) { out.add(round ? Shape::RoundedBox : Shape::Cube, {at(c), gun.rotation}, half, p); };
    const auto tilted = [&](Vec3 c, Vec3 half, float pitch, Paint p) {
        const Quat q{std::sin(pitch * 0.5f), 0, 0, std::cos(pitch * 0.5f)};
        out.add(Shape::RoundedBox, {at(c), gun.rotation * q}, half, p);
    };
    const auto tube = [&](Vec3 a, Vec3 b, float r, Paint p) { out.limb(at(a), at(b), r, r, p, false, false); };
    const GunSpec& s = gunSpec(kind);
    if (kind == GunKind::Pistol) {
        const float back = bolt * 0.036f;
        tilted({0, -0.032f, 0.063f}, {0.0135f, 0.052f, 0.021f}, 0.26f, kFrame);  // grip
        box({0, 0.022f, -0.010f}, {0.0115f, 0.011f, 0.082f}, kFrame);
        box({0, -0.006f, 0.006f}, {0.004f, 0.004f, 0.028f}, kFrame);              // guard
        box({0, 0.008f, -0.022f}, {0.004f, 0.012f, 0.004f}, kFrame);
        box({0, 0.010f, 0.012f}, {0.0035f, 0.010f, 0.004f}, kSteel);               // trigger
        box({0, 0.047f, -0.008f + back}, {0.0130f, 0.0155f, 0.092f}, kSteel);      // slide
        tube({0, 0.047f, -0.094f}, {0, 0.047f, -0.104f}, 0.0075f, kSteel);
        box({0, 0.065f, -0.090f + back}, {0.0020f, 0.0035f, 0.0030f}, kDot, false);
        for (float x : {-0.0065f, 0.0065f}) box({x, 0.065f, 0.074f + back}, {0.0030f, 0.0040f, 0.0035f}, kSteel, false);
        if (state.magazine) box({0, -0.088f, 0.079f}, {0.0140f, 0.006f, 0.022f}, kFrame);
    } else if (kind == GunKind::Rifle) {
        box({0, 0.022f, 0.045f}, {0.0200f, 0.036f, 0.135f}, kSteel);               // receiver
        tilted({0, -0.048f, 0.127f}, {0.0150f, 0.050f, 0.021f}, 0.30f, kFrame);    // grip
        box({0, 0.016f, 0.255f}, {0.0120f, 0.013f, 0.085f}, kSteel);               // stock
        box({0, -0.005f, 0.360f}, {0.0165f, 0.058f, 0.040f}, kTan);
        box({0, 0.020f, -0.190f}, {0.0235f, 0.030f, 0.110f}, kTan);                // fore-end
        tube({0, 0.030f, -0.290f}, {0, 0.030f, -0.385f}, 0.0085f, kSteel);
        tube({0, 0.030f, -0.370f}, {0, 0.030f, -0.405f}, 0.0125f, kSteel);
        box({0, 0.056f, -0.060f}, {0.0110f, 0.008f, 0.235f}, kSteel);              // rail
        box({0, 0.070f, 0.110f + bolt * 0.070f}, {0.0160f, 0.006f, 0.012f}, kFrame);  // charging handle
        box({0.0205f, 0.035f, 0.015f + bolt * 0.040f}, {0.0015f, 0.010f, 0.030f}, state.chambered ? kBrass : kFrame, false);
        box({0, 0.088f, -0.280f}, {0.0022f, 0.022f, 0.0030f}, kSteel, false);      // front sight
        box({0, 0.1085f, -0.280f}, {0.0022f, 0.0030f, 0.0032f}, kDot, false);
        for (float x : {-0.0105f, 0.0105f}) box({x, 0.092f, 0.075f}, {0.0035f, 0.024f, 0.0040f}, kSteel, false);  // rear
        box({0, 0.072f, 0.075f}, {0.0130f, 0.006f, 0.0080f}, kSteel);
        box({0, -0.004f, 0.075f}, {0.0040f, 0.012f, 0.0040f}, kSteel);             // trigger
        box({0, -0.022f, 0.070f}, {0.0045f, 0.0035f, 0.034f}, kFrame);
        if (state.magazine) drawMagazine(out, kind, {at(s.well), gun.rotation});
    } else if (kind == GunKind::Shotgun) {
        box({0, 0.018f, 0.055f}, {0.0195f, 0.032f, 0.105f}, kSteel);
        tilted({0, -0.040f, 0.165f}, {0.0155f, 0.048f, 0.022f}, 0.42f, kTan);
        tilted({0, -0.018f, 0.310f}, {0.0160f, 0.042f, 0.125f}, 0.10f, kTan);
        tube({0, 0.034f, -0.045f}, {0, 0.034f, -0.435f}, 0.0115f, kSteel);
        tube({0, 0.008f, -0.045f}, {0, 0.008f, -0.390f}, 0.0115f, kSteel);
        box({0, 0.006f, -0.185f + bolt * 0.085f}, {0.0215f, 0.021f, 0.075f}, kTan);  // pump
        box({0, 0.050f, -0.425f}, {0.0020f, 0.0045f, 0.0030f}, kDot, false);
        box({0, 0.053f, 0.060f}, {0.0060f, 0.0035f, 0.0800f}, kSteel);
        box({0, -0.018f, 0.110f}, {0.0040f, 0.012f, 0.0040f}, kSteel);
        box({0, -0.030f, 0.105f}, {0.0045f, 0.0030f, 0.034f}, kSteel);
    } else if (kind == GunKind::Launcher) {
        tube({0, 0.030f, 0.420f}, {0, 0.030f, -0.480f}, 0.0400f, kOlive);
        tube({0, 0.030f, 0.480f}, {0, 0.030f, 0.400f}, 0.0540f, kFrame);   // where the blast goes out
        tube({0, 0.030f, -0.440f}, {0, 0.030f, -0.482f}, 0.0455f, kFrame);
        tube({0, 0.030f, 0.190f}, {0, 0.030f, -0.100f}, 0.0455f, kTan);    // keeps it off your cheek
        tilted({0, -0.055f, 0.045f}, {0.0150f, 0.052f, 0.021f}, 0.26f, kFrame);
        tilted({0, -0.050f, -0.185f}, {0.0150f, 0.046f, 0.018f}, 0.05f, kFrame);
        box({0, -0.018f, -0.010f}, {0.0045f, 0.0045f, 0.040f}, kFrame);
        box({0, -0.030f, 0.008f}, {0.0040f, 0.0120f, 0.0040f}, kSteel);    // trigger
        box({0, 0.092f, -0.240f}, {0.0022f, 0.024f, 0.0030f}, kSteel, false);
        box({0, 0.114f, -0.240f}, {0.0022f, 0.0030f, 0.0032f}, kDot, false);
        for (float x : {-0.0105f, 0.0105f}) box({x, 0.096f, 0.060f}, {0.0035f, 0.026f, 0.0040f}, kSteel, false);
        if (state.chambered) drawMagazine(out, kind, {at({0, 0.030f, -0.590f}), gun.rotation});
    } else {
        // Six barrels that turn; here `bolt` is how far round they are.
        tube({0, 0, 0.34f}, {0, 0, 0.02f}, 0.062f, kFrame);
        tube({0, 0.055f, 0.26f}, {0, 0.055f, 0.06f}, 0.035f, kSteel);  // motor
        for (int i = 0; i < 6; ++i) {
            const float a = bolt + 1.0471976f * float(i);
            const Vec3 off{std::cos(a) * 0.032f, std::sin(a) * 0.032f, 0};
            tube(off + Vec3{0, 0, 0.03f}, off + Vec3{0, 0, -0.52f}, 0.0105f, kSteel);
        }
        for (float z : {-0.18f, -0.46f}) tube({0, 0, z}, {0, 0, z - 0.022f}, 0.048f, kFrame);
    }
}

}  // namespace vern
