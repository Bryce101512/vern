// The photographed surfaces, skies and painted models' pictures, built into the
// program by textures.S and made by tools/textures.
#pragma once

#include "gpu.h"

namespace vern {

struct TextureFile {
    const unsigned char* data;
    size_t size;
};
TextureFile surfaceColorFile();
TextureFile surfaceNormalFile();
TextureFile skyFile();
TextureFile aroundFile();
TextureFile fontFile();
// The unevenness of smoke: a block of numbers that repeats in every direction (tools/textures/noise.py).
bool uploadNoise(const Gpu& gpu, VkCommandBuffer commands, Image* out);
// For tools/gear: colour, slope, and crevices / roughness / metal; the fine ones and those for props.
TextureFile gearFile(bool props, int which);

// Puts one of them into the GPU's own memory. `layers` comes back as how many pictures it holds.
bool uploadTexture(const Gpu& gpu, VkCommandBuffer commands, TextureFile file, bool cubes, Image* out, ImageShape* shape);

}  // namespace vern
