// The .inc files are produced from shaders/*.vert|*.frag by CMake (glslc).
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
const uint32_t kModelVert[] = {
#include "model.vert.inc"
};
const uint32_t kModelFrag[] = {
#include "model.frag.inc"
};
}  // namespace

ShaderSet builtinShaders() {
    return {{kWorldVert, sizeof(kWorldVert)}, {kWorldFrag, sizeof(kWorldFrag)},
            {kSkyVert, sizeof(kSkyVert)}, {kSkyFrag, sizeof(kSkyFrag)},
            {kObjectVert, sizeof(kObjectVert)}, {kObjectFrag, sizeof(kObjectFrag)},
            {kShadowVert, sizeof(kShadowVert)}, {kShadowFrag, sizeof(kShadowFrag)},
            {kPuffVert, sizeof(kPuffVert)}, {kPuffFrag, sizeof(kPuffFrag)},
            {kModelVert, sizeof(kModelVert)}, {kModelFrag, sizeof(kModelFrag)}};
}
}  // namespace vern
