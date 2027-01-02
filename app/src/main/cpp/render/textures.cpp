#include "textures.h"

#include <algorithm>
#include <cstring>
#include <vector>

extern "C" {
extern const unsigned char vern_surfaces_color[], vern_surfaces_color_end[];
extern const unsigned char vern_surfaces_normal[], vern_surfaces_normal_end[];
extern const unsigned char vern_sky[], vern_sky_end[];
extern const unsigned char vern_around[], vern_around_end[];
extern const unsigned char vern_font[], vern_font_end[];
extern const unsigned char vern_noise[], vern_noise_end[];
extern const unsigned char vern_gear_fine_color[], vern_gear_fine_color_end[], vern_gear_fine_normal[], vern_gear_fine_normal_end[], vern_gear_fine_mask[], vern_gear_fine_mask_end[];
extern const unsigned char vern_gear_props_color[], vern_gear_props_color_end[], vern_gear_props_normal[], vern_gear_props_normal_end[], vern_gear_props_mask[], vern_gear_props_mask_end[];
}

namespace vern {

TextureFile surfaceColorFile() { return {vern_surfaces_color, size_t(vern_surfaces_color_end - vern_surfaces_color)}; }
TextureFile surfaceNormalFile() { return {vern_surfaces_normal, size_t(vern_surfaces_normal_end - vern_surfaces_normal)}; }
TextureFile skyFile() { return {vern_sky, size_t(vern_sky_end - vern_sky)}; }
TextureFile gearFile(bool props, int which) {
    const unsigned char* const files[2][3][2] = {{{vern_gear_fine_color, vern_gear_fine_color_end}, {vern_gear_fine_normal, vern_gear_fine_normal_end}, {vern_gear_fine_mask, vern_gear_fine_mask_end}},
                                                 {{vern_gear_props_color, vern_gear_props_color_end}, {vern_gear_props_normal, vern_gear_props_normal_end}, {vern_gear_props_mask, vern_gear_props_mask_end}}};
    return {files[props][which][0], size_t(files[props][which][1] - files[props][which][0])};
}
TextureFile fontFile() { return {vern_font, size_t(vern_font_end - vern_font)}; }
TextureFile aroundFile() { return {vern_around, size_t(vern_around_end - vern_around)}; }

namespace {

// Into the GPU's own memory, by way of a buffer that both can reach.
bool send(const Gpu& gpu, VkCommandBuffer commands, const unsigned char* data, VkDeviceSize bytes, const Image& to, const ImageShape& shape, const std::vector<VkBufferImageCopy>& copies) {
    Buffer staging;
    void* mapped = nullptr;
    bool ok = gpu.shared(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &staging, &mapped);
    if (ok) {
        std::memcpy(mapped, data, size_t(bytes));
        ok = gpu.once(commands, [&](VkCommandBuffer cmd) {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = to.handle;
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, shape.levels, 0, shape.layers};
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            vkCmdCopyBufferToImage(cmd, staging.handle, to.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copies.size()), copies.data());
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            return true;
        });
    }
    gpu.free(&staging);
    return ok;
}

}  // namespace

bool uploadTexture(const Gpu& gpu, VkCommandBuffer commands, TextureFile file, bool cubes, Image* out, ImageShape* shape) {
    struct Head { char mark[4]; int32_t version, color, block, width, height, layers, levels; } h;
    if (file.size < sizeof(h)) return false;
    std::memcpy(&h, file.data, sizeof(h));
    if (std::memcmp(h.mark, "VTEX", 4) != 0 || h.version != 1) { VLOGE("A picture file does not belong to this version"); return false; }
    VkFormat format = VK_FORMAT_UNDEFINED;
    if (h.block == 1) format = h.color ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
    else if (h.block == 4) format = h.color ? VK_FORMAT_ASTC_4x4_SRGB_BLOCK : VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    else if (h.block == 5) format = h.color ? VK_FORMAT_ASTC_5x5_SRGB_BLOCK : VK_FORMAT_ASTC_5x5_UNORM_BLOCK;
    else if (h.block == 6) format = h.color ? VK_FORMAT_ASTC_6x6_SRGB_BLOCK : VK_FORMAT_ASTC_6x6_UNORM_BLOCK;
    else if (h.block == 8) format = h.color ? VK_FORMAT_ASTC_8x8_SRGB_BLOCK : VK_FORMAT_ASTC_8x8_UNORM_BLOCK;
    if (format == VK_FORMAT_UNDEFINED || !gpu.can(format, VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) { VLOGE("This GPU cannot read pictures of kind %d", h.block); return false; }

    shape->format = format;
    shape->size = {uint32_t(h.width), uint32_t(h.height)};
    shape->layers = uint32_t(h.layers);
    shape->levels = uint32_t(h.levels);
    shape->usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    shape->cubes = cubes;
    if (!gpu.image(*shape, out)) return false;

    std::vector<VkBufferImageCopy> copies;
    VkDeviceSize at = 0;
    for (uint32_t layer = 0; layer < shape->layers; ++layer)
        for (uint32_t level = 0; level < shape->levels; ++level) {
            const uint32_t w = std::max(1u, shape->size.width >> level), t = std::max(1u, shape->size.height >> level), b = uint32_t(h.block);
            VkBufferImageCopy c{};
            c.bufferOffset = at;
            c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, layer, 1};
            c.imageExtent = {w, t, 1};
            copies.push_back(c);
            at += b == 1 ? VkDeviceSize(w) * t * 4 : VkDeviceSize((w + b - 1) / b) * ((t + b - 1) / b) * 16;
        }
    if (at + sizeof(h) != file.size) { VLOGE("A picture file is cut short"); return false; }

    return send(gpu, commands, file.data + sizeof(h), at, *out, *shape, copies);
}

bool uploadNoise(const Gpu& gpu, VkCommandBuffer commands, Image* out) {
    constexpr uint32_t kSide = 64;
    ImageShape shape;
    shape.format = VK_FORMAT_R8G8B8A8_UNORM;
    shape.size = {kSide, kSide};
    shape.depth = kSide;
    shape.view = VK_IMAGE_VIEW_TYPE_3D;
    shape.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    std::vector<VkBufferImageCopy> copies;
    VkDeviceSize at = 0;
    for (uint32_t side = kSide, level = 0; side; side /= 2, ++level) {
        VkBufferImageCopy c{};
        c.bufferOffset = at;
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
        c.imageExtent = {side, side, side};
        copies.push_back(c);
        at += VkDeviceSize(side) * side * side * 4;
    }
    shape.levels = uint32_t(copies.size());
    if (at != VkDeviceSize(vern_noise_end - vern_noise)) { VLOGE("The smoke's noise does not belong to this version"); return false; }
    return gpu.image(shape, out) && send(gpu, commands, vern_noise, at, *out, shape, copies);
}

}  // namespace vern
