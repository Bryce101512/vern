// Written by tools/models/build.py. Do not edit.
#pragma once

#include "../core/math.h"

namespace vern {

enum class Model : unsigned char {
    TankHull,
    TankTurret,
    TankMantlet,
    TankBarrel,
    TankBreech,
    TankBlock,
    TankWheel,
    TankSprocket,
    TankLink,
    TankShell,
    TankCase,
    TankDriverRoom,
    TankTurretRoom,
    TankLever,
    TankHandle,
    GunRifle,
    GunRifleBolt,
    GunRifleHandle,
    GunRifleMag,
    GunPistol,
    GunPistolSlide,
    GunPistolMag,
    GunShotgun,
    GunShotgunPump,
    GunShell,
    GunLauncher,
    GunRocket,
    GunMinigun,
    GunMinigunBarrels,
    GrenadeFrag,
    GrenadeSmoke,
    GrenadeLever,
    GrenadeRing,
};
inline constexpr int kModels = 33;
// A ball around each.
inline constexpr Vec3 kModelCentre[kModels] = {
    {0.000f, 1.045f, 0.049f},
    {0.000f, 1.150f, 0.388f},
    {0.000f, 0.000f, -0.455f},
    {0.000f, 0.007f, -1.775f},
    {0.021f, 0.010f, 0.230f},
    {0.000f, -0.003f, 0.679f},
    {0.021f, 0.000f, 0.000f},
    {0.029f, 0.003f, 0.000f},
    {0.000f, 0.023f, 0.017f},
    {0.000f, 0.324f, 0.000f},
    {0.000f, 0.207f, 0.000f},
    {-0.500f, 0.978f, -1.638f},
    {0.000f, 0.117f, 0.239f},
    {-0.000f, 0.285f, -0.011f},
    {-0.000f, -0.036f, -0.028f},
    {-0.008f, 0.007f, 0.002f},
    {0.016f, 0.036f, 0.000f},
    {0.000f, 0.056f, 0.133f},
    {0.000f, -0.081f, -0.017f},
    {-0.000f, -0.018f, -0.002f},
    {0.000f, 0.051f, -0.007f},
    {0.000f, -0.051f, -0.001f},
    {-0.010f, -0.014f, -0.001f},
    {0.000f, 0.003f, -0.146f},
    {-0.000f, -0.000f, 0.001f},
    {0.001f, 0.005f, -0.001f},
    {0.000f, 0.000f, 0.104f},
    {0.038f, 0.018f, 0.202f},
    {0.000f, 0.000f, -0.251f},
    {0.000f, 0.011f, 0.000f},
    {0.000f, 0.008f, 0.000f},
    {0.000f, -0.013f, 0.013f},
    {-0.013f, 0.000f, 0.001f},
};
inline constexpr float kModelRadius[kModels] = {3.091f, 2.088f, 0.517f, 1.528f, 0.525f, 0.117f, 0.339f, 0.341f, 0.264f, 0.328f, 0.214f, 1.047f, 1.686f, 0.286f, 0.118f, 0.412f, 0.021f, 0.050f, 0.103f, 0.124f, 0.094f, 0.066f, 0.439f, 0.117f, 0.033f, 0.487f, 0.316f, 0.202f, 0.285f, 0.046f, 0.070f, 0.043f, 0.025f};

}  // namespace vern
