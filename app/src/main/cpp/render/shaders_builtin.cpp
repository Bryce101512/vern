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
}  // namespace

ShaderSet builtinShaders() {
    return {{kWorldVert, sizeof(kWorldVert)}, {kWorldFrag, sizeof(kWorldFrag)},
            {kSkyVert, sizeof(kSkyVert)}, {kSkyFrag, sizeof(kSkyFrag)}};
}
}  // namespace vern
