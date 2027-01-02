// What the sun sees: three pictures of how far its light gets. One is sharp and
// covers the streets around you, one covers the whole map, and both are kept
// until you have moved on or the hour has changed. The third is drawn every
// frame and holds whatever moves.
#pragma once

#include "../core/math.h"
#include "gpu.h"

namespace vern {

struct ShadowMap {
    Image image;
    VkFramebuffer frame = VK_NULL_HANDLE;
    uint32_t size = 0;
    float half = 1;          // metres from its middle to its edge
    float ahead = 1, behind = 1;  // metres it reaches toward the sun and away from it
    Vec3 middle;
    Mat4 view;               // from the world to the picture, as a shader's position
    bool ready = false;

    bool create(const Gpu& gpu, VkRenderPass pass, uint32_t pixels, float halfMetres, float towardSun, float awayFromSun);
    void destroy(const Gpu& gpu);
    // Points it at a place. Moves in whole pixels, so that edges stand still.
    void aim(Vec3 place, Vec3 towardSun);
    // Three rows that take a point of the world to (across, down, depth) in the picture.
    void rows(float out[3][4]) const;
};

bool createShadowPass(const Gpu& gpu, VkRenderPass* out);
VkFormat shadowFormat();
bool createShadowSampler(const Gpu& gpu, VkSampler* out);

}  // namespace vern
