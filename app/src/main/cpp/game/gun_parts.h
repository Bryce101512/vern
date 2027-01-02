// What can be fitted to a gun: sights, a suppressor, a grip, a lamp and a laser.
#pragma once

#include "../core/math.h"
#include "gun_spec.h"

namespace vern {

enum class GunPart : uint8_t { Dot, Holo, Scope, Suppressor, Grip, Light, Laser, Count };
inline constexpr int kGunParts = int(GunPart::Count);
inline constexpr int kPartInHand = 100;  // Game::carrying_ holds this plus the part

// What a gun wears, in the upper byte of its state.
struct Fitted {
    uint8_t sight = 0;  // 0 iron sights, or 1 + GunPart
    bool suppressor = false, grip = false, light = false, laser = false;
    bool lightOn = false, laserOn = false;
    uint8_t packed() const { return uint8_t(sight | suppressor << 2 | grip << 3 | light << 4 | laser << 5 | lightOn << 6 | laserOn << 7); }
    static Fitted of(uint8_t b) { return {uint8_t(b & 3), (b & 4) != 0, (b & 8) != 0, (b & 16) != 0, (b & 32) != 0, (b & 64) != 0, (b & 128) != 0}; }
    bool has(GunPart p) const;
    void add(GunPart p, GunKind gun);
    void remove(GunPart p);
    // The switch goes from nothing to the lamp, to the laser, to both, as far as they are fitted.
    void nextSwitch();
};

bool partFits(GunPart part, GunKind gun);
Pose partPlace(GunPart part, GunKind gun);  // in the gun's space, with its slide closed
const char* partName(GunPart part);
inline constexpr float kSuppressorLength = 0.160f;

// In the gun's space: where the other hand goes, and where the eye looks through a scope.
Vec3 forePlace(GunKind gun, const Fitted& f);
inline constexpr Vec3 kEyepiece{0, 0.0435f, 0.0828f};  // from where the sight sits
Pose lampOf(GunKind gun);    // light leaves along -Z
Pose laserOf(GunKind gun);

void drawPart(DrawList& out, GunPart part, Pose at, bool on = false);
void drawParts(DrawList& out, GunKind gun, Pose at, const Fitted& f, float slide);

}  // namespace vern
