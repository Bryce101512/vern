// The .inc files are produced from shaders/*.vert|*.frag|*.comp by CMake (glslc).
#include "renderer.h"

namespace vern {
namespace {
const uint32_t kWorldVert[] = {
#include "world.vert.inc"
};
const uint32_t kWorldFrag[] = {
#include "world.frag.inc"
};
const uint32_t kSkyVert[] = {
#include "sky.vert.inc"
};
const uint32_t kSkyFrag[] = {
#include "sky.frag.inc"
};
const uint32_t kObjectVert[] = {
#include "object.vert.inc"
};
const uint32_t kObjectFrag[] = {
#include "object.frag.inc"
};
const uint32_t kShadowVert[] = {
#include "shadow.vert.inc"
};
const uint32_t kShadowFrag[] = {
#include "shadow.frag.inc"
};
const uint32_t kPuffVert[] = {
#include "puff.vert.inc"
};
const uint32_t kPuffFrag[] = {
#include "puff.frag.inc"
};
const uint32_t kPersonVert[] = {
#include "person.vert.inc"
};
const uint32_t kGlassVert[] = {
#include "glass.vert.inc"
};
const uint32_t kGlassFrag[] = {
#include "glass.frag.inc"
};
const uint32_t kDepthVert[] = {
#include "depth.vert.inc"
};
const uint32_t kDepthCopyVert[] = {
#include "depth_copy.vert.inc"
};
const uint32_t kDepthPersonVert[] = {
#include "depth_person.vert.inc"
};
const uint32_t kGearVert[] = {
#include "gear.vert.inc"
};
const uint32_t kGearFrag[] = {
#include "gear.frag.inc"
};
const uint32_t kCarVert[] = {
#include "car.vert.inc"
};
const uint32_t kPaneFrag[] = {
#include "pane.frag.inc"
};
const uint32_t kLetterVert[] = {
#include "letter.vert.inc"
};
const uint32_t kLetterFrag[] = {
#include "letter.frag.inc"
};
const uint32_t kDepthCarVert[] = {
#include "depth_car.vert.inc"
};
const uint32_t kDepthLeafVert[] = {
#include "depth_leaf.vert.inc"
};
const uint32_t kDepthLeafFrag[] = {
#include "depth_leaf.frag.inc"
};
const uint32_t kSmokeFill[] = {
#include "smoke_fill.comp.inc"
};
const uint32_t kSmokeLight[] = {
#include "smoke_light.comp.inc"
};
const uint32_t kSmokeShade[] = {
#include "smoke_shade.comp.inc"
};
const uint32_t kSmokeMarch[] = {
#include "smoke_march.comp.inc"
};
const uint32_t kFog[] = {
#include "fog.comp.inc"
};
const uint32_t kFogSmooth[] = {
#include "fog_smooth.comp.inc"
};
}  // namespace

ShaderSet builtinShaders() {
    return {{kWorldVert, sizeof(kWorldVert)}, {kWorldFrag, sizeof(kWorldFrag)},
            {kSkyVert, sizeof(kSkyVert)}, {kSkyFrag, sizeof(kSkyFrag)},
            {kObjectVert, sizeof(kObjectVert)}, {kObjectFrag, sizeof(kObjectFrag)},
            {kShadowVert, sizeof(kShadowVert)}, {kShadowFrag, sizeof(kShadowFrag)},
            {kPuffVert, sizeof(kPuffVert)}, {kPuffFrag, sizeof(kPuffFrag)},
            {kPersonVert, sizeof(kPersonVert)},
            {kGlassVert, sizeof(kGlassVert)}, {kGlassFrag, sizeof(kGlassFrag)},
            {kDepthVert, sizeof(kDepthVert)}, {kDepthCopyVert, sizeof(kDepthCopyVert)}, {kDepthPersonVert, sizeof(kDepthPersonVert)},
            {kGearVert, sizeof(kGearVert)}, {kGearFrag, sizeof(kGearFrag)}, {kDepthLeafVert, sizeof(kDepthLeafVert)}, {kDepthLeafFrag, sizeof(kDepthLeafFrag)},
            {kCarVert, sizeof(kCarVert)}, {kDepthCarVert, sizeof(kDepthCarVert)}, {kPaneFrag, sizeof(kPaneFrag)}, {kLetterVert, sizeof(kLetterVert)}, {kLetterFrag, sizeof(kLetterFrag)},
            {{kSmokeFill, sizeof(kSmokeFill)}, {kSmokeLight, sizeof(kSmokeLight)}, {kSmokeShade, sizeof(kSmokeShade)}, {kSmokeMarch, sizeof(kSmokeMarch)}, {kFog, sizeof(kFog)}, {kFogSmooth, sizeof(kFogSmooth)}}};
}
}  // namespace vern
