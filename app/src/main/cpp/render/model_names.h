// Written by tools/models/build.py. Do not edit.
#pragma once

#include "../core/math.h"

namespace vern {

enum class Model : unsigned char {
    PartDotGlass,
    PartHoloGlass,
    PartScopeGlass,
    LaserGlass,
};
inline constexpr int kModels = 4;
// See-through ones, drawn after everything solid.
inline constexpr bool kModelGlass[kModels] = {true, true, true, true};
// A ball around each.
inline constexpr Vec3 kModelCentre[kModels] = {
    {0.000f, 0.042f, -0.010f},
    {0.000f, 0.044f, -0.016f},
    {0.000f, 0.000f, 0.000f},
    {0.000f, 0.000f, -0.500f},
};
inline constexpr float kModelRadius[kModels] = {0.015f, 0.020f, 0.017f, 1.118f};

}  // namespace vern
