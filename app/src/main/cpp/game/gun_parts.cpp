#include "gun_parts.h"

#include <cmath>

namespace vern {
namespace {
Quat roll(float a) { return {0, 0, std::sin(a * 0.5f), std::cos(a * 0.5f)}; }
constexpr float kQuarter = 1.5707963f;
}  // namespace

bool Fitted::has(GunPart p) const {
    switch (p) {
        case GunPart::Dot: case GunPart::Holo: case GunPart::Scope: return sight == 1 + int(p);
        case GunPart::Suppressor: return suppressor;
        case GunPart::Grip: return grip;
        case GunPart::Light: return light;
        default: return laser;
    }
}

void Fitted::add(GunPart p, GunKind gun) {
    switch (p) {
        case GunPart::Dot: case GunPart::Holo: case GunPart::Scope: sight = uint8_t(1 + int(p)); break;
        case GunPart::Suppressor: suppressor = true; break;
        case GunPart::Grip: grip = true; break;
        case GunPart::Light: light = lightOn = true; if (gun == GunKind::Pistol) laser = laserOn = false; break;  // one rail on a pistol
        default: laser = laserOn = true; if (gun == GunKind::Pistol) light = lightOn = false; break;
    }
}

void Fitted::remove(GunPart p) {
    switch (p) {
        case GunPart::Dot: case GunPart::Holo: case GunPart::Scope: sight = 0; break;
        case GunPart::Suppressor: suppressor = false; break;
        case GunPart::Grip: grip = false; break;
        case GunPart::Light: light = lightOn = false; break;
        default: laser = laserOn = false; break;
    }
}

void Fitted::nextSwitch() {
    if (!light && !laser) return;
    do {
        const int next = (lightOn + 2 * laserOn + 1) & 3;
        lightOn = next & 1;
        laserOn = next & 2;
    } while ((lightOn && !light) || (laserOn && !laser));
}

bool partFits(GunPart p, GunKind gun) {
    if (gun == GunKind::Rifle) return true;
    if (gun == GunKind::Pistol) return p == GunPart::Dot || p == GunPart::Suppressor || p == GunPart::Light || p == GunPart::Laser;
    return gun == GunKind::Shotgun && p != GunPart::Grip && p != GunPart::Scope;
}

Pose partPlace(GunPart p, GunKind gun) {
    const bool sight = p <= GunPart::Scope;
    if (gun == GunKind::Pistol) {
        if (sight) return {{0, 0.0655f, 0.050f}, {}};
        if (p == GunPart::Suppressor) return {{0, 0.0475f, -0.102f}, {}};
        return {{0, 0.0095f, -0.056f}, {}};
    }
    if (gun == GunKind::Shotgun) {
        if (sight) return {{0, 0.0520f, 0.040f}, {}};
        if (p == GunPart::Suppressor) return {{0, 0.034f, -0.435f}, {}};
        return p == GunPart::Light ? Pose{{-0.0125f, 0.020f, -0.345f}, roll(-kQuarter)} : Pose{{0.0125f, 0.020f, -0.345f}, roll(kQuarter)};
    }
    if (sight) return {{0, 0.0604f, 0.085f}, {}};
    if (p == GunPart::Suppressor) return {{0, 0.030f, -0.4240f}, {}};
    if (p == GunPart::Grip) return {{0, -0.0014f, -0.135f}, {}};
    return p == GunPart::Light ? Pose{{-0.0305f, 0.030f, -0.165f}, roll(-kQuarter)} : Pose{{0.0305f, 0.030f, -0.165f}, roll(kQuarter)};
}

const char* partName(GunPart p) {
    constexpr const char* names[kGunParts] = {"RED DOT", "HOLO SIGHT", "4X SCOPE", "SUPPRESSOR", "FOREGRIP", "FLASHLIGHT", "LASER"};
    return names[int(p)];
}

Vec3 forePlace(GunKind gun, const Fitted& f) { return gun == GunKind::Rifle && f.grip ? Vec3{0, -0.055f, -0.132f} : gunSpec(gun).fore; }

Pose lampOf(GunKind gun) { return partPlace(GunPart::Light, gun) * Pose{{0, -0.0170f, -0.064f}, {}}; }
Pose laserOf(GunKind gun) { return partPlace(GunPart::Laser, gun) * Pose{{0, -0.0130f, -0.036f}, {}}; }

void drawPart(DrawList& out, GunPart p, Pose at, bool on) {
    constexpr Gear models[kGunParts] = {Gear::DotSight, Gear::HoloSight, Gear::Scope, Gear::Suppressor, Gear::Foregrip, Gear::Flashlight, Gear::LaserBox};
    out.model(models[int(p)], at);
    if (p == GunPart::Dot) out.model(Model::PartDotGlass, at, {}, 0);
    if (p == GunPart::Holo) out.model(Model::PartHoloGlass, at, {}, 0);
    if (p == GunPart::Scope) out.model(Model::PartScopeGlass, at * Pose{kEyepiece, {}}, {}, 0);
    if (!on) return;
    const Vec3 back = rotate(at.rotation, {0, 0, 1});
    if (p == GunPart::Light) {  // its glass is lit up
        const Vec3 c = (at * Pose{{0, -0.0170f, -0.057f}, {}}).position;
        out.limb(c, c + back * 0.002f, 0.0125f, 0.0125f, {1.0f, 1.0f, 1.0f, Material::Glow}, false, false);
    }
    if (p == GunPart::Laser) {
        const Vec3 c = (at * Pose{{0, -0.0130f, -0.0335f}, {}}).position;
        out.limb(c, c + back * 0.001f, 0.0040f, 0.0040f, {1.0f, 0.05f, 0.03f, Material::Glow}, false, false);
    }
}

void drawParts(DrawList& out, GunKind gun, Pose at, const Fitted& f, float slide) {
    for (int i = 0; i < kGunParts; ++i) {
        const GunPart p = GunPart(i);
        if (!f.has(p)) continue;
        Pose place = partPlace(p, gun);
        if (gun == GunKind::Pistol && p <= GunPart::Scope) place.position.z += slide;  // it rides on the slide
        drawPart(out, p, at * place, p == GunPart::Light ? f.lightOn : p == GunPart::Laser ? f.laserOn : false);
    }
}

}  // namespace vern
