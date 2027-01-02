// Written by tools/textures/surfaces.py. The photographed surfaces, and how many metres each covers.
#pragma once

#include <cstdint>

namespace vern {

enum class Skin : uint8_t {
    Asphalt,
    CrackedAsphalt,
    Pavement,
    Concrete,
    ConcretePanels,
    RedBrick,
    DarkBrick,
    Limestone,
    WhiteBrick,
    Plaster,
    GreyPanels,
    WhitePanels,
    Roofing,
    RoofTiles,
    Slates,
    Corrugated,
    Container,
    PaintedMetal,
    Curtain,
    Grass,
    DryGrass,
    Dirt,
    Gravel,
    WoodFloor,
    Planks,
    OldPlanks,
    Burlap,
    Bark,
    Shutter,
    Tread,
    Cloth,
    Canvas,
    Leather,
    Grime,
    Streaks,
    Apron,
    Count
};

inline constexpr float kSkinSize[] = {3.4f, 3.1f, 1.9f, 3.2f, 3.6f, 1.25f, 1.25f, 2.4f, 1.25f, 2.2f, 4.8f, 4.8f, 2.0f, 3.0f, 2.9f, 2.0f, 2.3f, 0.9f, 1.6f, 1.7f, 1.9f, 2.6f, 1.5f, 1.7f, 1.5f, 1.6f, 0.3f, 1.0f, 1.4f, 0.8f, 0.16f, 0.075f, 0.2f, 2.3f, 2.6f, 4.0f};
// Their average colour, linear.
inline constexpr float kSkinMean[][3] = {{0.1044f, 0.1055f, 0.1016f}, {0.115f, 0.1154f, 0.1108f}, {0.2017f, 0.1884f, 0.1716f}, {0.3262f, 0.3432f, 0.3486f}, {0.3799f, 0.3799f, 0.3811f}, {0.2569f, 0.1506f, 0.106f}, {0.06086f, 0.05993f, 0.05809f}, {0.5195f, 0.4535f, 0.3485f}, {0.5946f, 0.5771f, 0.566f}, {0.5991f, 0.6017f, 0.5901f}, {0.3402f, 0.3403f, 0.3375f}, {0.6196f, 0.6196f, 0.6196f}, {0.0601f, 0.05431f, 0.04684f}, {0.1623f, 0.1252f, 0.08223f}, {0.1233f, 0.1199f, 0.111f}, {0.4198f, 0.4198f, 0.4198f}, {0.4197f, 0.4197f, 0.4197f}, {0.4179f, 0.4179f, 0.4179f}, {0.4179f, 0.4179f, 0.4179f}, {0.06368f, 0.096f, 0.03886f}, {0.1386f, 0.1605f, 0.0791f}, {0.1326f, 0.1068f, 0.07469f}, {0.3123f, 0.2997f, 0.2671f}, {0.2544f, 0.153f, 0.0901f}, {0.3647f, 0.2882f, 0.2266f}, {0.2036f, 0.1392f, 0.09884f}, {0.3127f, 0.252f, 0.1838f}, {0.1552f, 0.1251f, 0.1041f}, {0.3f, 0.3f, 0.3f}, {0.2538f, 0.2157f, 0.1628f}, {0.4161f, 0.4161f, 0.4161f}, {0.42f, 0.42f, 0.42f}, {0.4203f, 0.4203f, 0.4203f}, {0.4915f, 0.4915f, 0.4915f}, {0.4783f, 0.4783f, 0.4783f}, {0.3136f, 0.2974f, 0.284f}};

}  // namespace vern
