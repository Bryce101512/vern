// Smoke, dust and fire as the renderer sees them: grids of small cells, filled on the
// graphics chip with parcels of smoke (shaders/smoke_fill.comp) and looked through from
// any side. Which clouds get a grid, and how fine, is decided in smoke_plan.cpp; that
// needs no graphics chip, so it can be tested anywhere.
#pragma once

#include <cstdint>
#include <vector>

#include "../core/math.h"

namespace vern {

// A ball of air with smoke in it. 64 bytes, read by shaders/smoke.glsl.
struct SmokeParcel {
    Vec3 at;
    float radius = 1;    // nothing is left of it at this distance from its middle
    Quat turn;           // it rolls over, and its lumps with it
    Vec3 noise;          // where in the noise it sits, drifting, so that it never looks the same twice
    float grain = 0.5f;  // how much of the noise fits into its radius: more is finer
    float thick = 1;     // how much light a metre of its middle swallows: 1 leaves a third
    float heat = 0;      // 0 cold, 1 white hot
    float ragged = 0.7f; // how deep the gaps between its lumps go
    float tint = 0;      // share of the cloud's second colour
};
static_assert(sizeof(SmokeParcel) == 64);

// Parcels that belong together and share two colours.
struct SmokeCloud {
    uint32_t first = 0, count = 0;  // among the parcels of the draw list
    Vec3 color[2];       // how much light it scatters: soot hardly any, steam nearly all
    float crisp = 0.5f;  // 0 soft like mist, 1 hard like a cauliflower
    float forward = 0.5f;  // how strongly it lights up when the sun is behind it
    float time = 0;          // for what moves inside it
    float tall = 1;          // how much higher than wide its parcels are: flames are drawn out
    float* solid = nullptr;  // where to keep how far it has changed from balls (0) to a grid (1)
};

// A grid that answers for one part of the space a cloud fills. 176 bytes, read by shaders/smoke.glsl.
struct SmokeVolume {
    float corner[3] = {}, cell = 0.1f;     // metres
    int32_t size[3] = {}, first = 0;       // cells each way, all multiples of four; its parcels
    int32_t place[3] = {}, count = 0;      // where it lies in the one big grid that holds them all
    float lo[3] = {}, forward = 0.5f;      // the part itself: the grid reaches a little further, so that neighbours fit together
    float hi[3] = {}, fade = 1;
    float color[2][4] = {};                // w: the thickness a full cell stands for; crisp
    float fire[4] = {};                    // where its flames are and how much light they throw
    float middle[3] = {}, fine = 1;        // moves along with it; how many of its finest lumps to a metre
    float tall = 1, soft = 0.1f, spare[2] = {};  // how much higher than wide its parcels are; no edge is sharper than this, in metres
    float bend = 0, much = 0, time = 0, wide = 1;  // the balls are bent out of shape: how often to a metre, by how many metres; its age; how large the whole cloud is
};
static_assert(sizeof(SmokeVolume) == 176);

inline constexpr size_t kMostVolumes = 12, kMostSmokeParcels = 512;
inline constexpr int kGridWide = 128, kGridHigh = 128, kGridDeep = 160;  // the big grid

// Gives the clouds that matter most from here grids, finer where they are close, and leaves the rest as balls. `cells` is
// how many there may be in all. Parcels for grids go into `parcels`; `balls` get what is left, with their thickness scaled.
struct SmokeBall { SmokeParcel parcel; Vec3 color; float forward; };
void planSmoke(const std::vector<SmokeCloud>& clouds, const std::vector<SmokeParcel>& all, Vec3 eye, int cells, float dt,
               std::vector<SmokeVolume>* volumes, std::vector<SmokeParcel>* parcels, std::vector<SmokeBall>* balls);

}  // namespace vern
