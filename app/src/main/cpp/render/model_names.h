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
    PartDotGlass,
    PartHoloGlass,
    PartScopeGlass,
    LaserGlass,
};
inline constexpr int kModels = 19;
// See-through ones, drawn after everything solid.
inline constexpr bool kModelGlass[kModels] = {false, false, false, false, false, false, false, false, false, false, false, false, false, false, false, true, true, true, true};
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
    {0.000f, 0.042f, -0.010f},
    {0.000f, 0.044f, -0.016f},
    {0.000f, 0.000f, 0.000f},
    {0.000f, 0.000f, -0.500f},
};
inline constexpr float kModelRadius[kModels] = {3.091f, 2.088f, 0.517f, 1.528f, 0.525f, 0.117f, 0.339f, 0.341f, 0.264f, 0.328f, 0.214f, 1.047f, 1.686f, 0.286f, 0.118f, 0.015f, 0.020f, 0.017f, 1.118f};

}  // namespace vern
