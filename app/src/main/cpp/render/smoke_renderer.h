// The graphics chip's share of smoke (see render/smoke.h) and mist: small programs that run
// before the picture is drawn. They fill one big grid with the parcels, work out how much light
// gets to each part of it, what shadow it throws, and look through it along a line for every few
// pixels of both eyes. What is left is a small picture that all other shaders look into, so that
// anything can be in front of smoke, behind it or halfway in: shaders/smoke_seen.glsl.
#pragma once

#include <vulkan/vulkan.h>

#include "draw_list.h"
#include "gpu.h"
#include "shadow_maps.h"

namespace vern {

class SmokeRenderer {
public:
    // Its part of what shaders can look at: the numbers in shaders/smoke*.glsl.
    static constexpr uint32_t kFirstBinding = 19, kBindings = 11;
    static VkDescriptorType type(uint32_t binding);
    static VkShaderStageFlags stages(uint32_t binding);
    static constexpr VkDeviceSize kBufferBytes = 80 + kMostVolumes * sizeof(SmokeVolume) + kMostSmokeParcels * sizeof(SmokeParcel);

    struct Programs { ShaderCode fill, light, shade, march, fog, smooth; };
    // `eyes` and `sight` are the sizes of the pictures that will be drawn.
    bool create(const Gpu& gpu, VkCommandBuffer commands, VkExtent2D eyes, VkExtent2D sight);
    bool createPipelines(const Gpu& gpu, VkDescriptorSetLayout set, const Programs& code);
    void destroy(const Gpu& gpu);
    void describe(const Gpu& gpu, VkDescriptorSet set, VkBuffer buffer, bool sight) const;

    // Writes down this frame's smoke. Returns false if there is nothing to see of it, nor any mist.
    bool prepare(const DrawList& objects, const ShadowMap& sun, bool sunny, VkExtent2D area, VkExtent2D sight, void* forEyes, void* forSight);
    // For the frame's uniforms: see shaders/frame.glsl.
    void uniforms(bool sight, float volume[4], float fog[4]) const;
    // After the shadow maps and before anything is drawn. `sight`: nothing if nobody looks through one.
    void record(VkCommandBuffer commands, VkDescriptorSet eyes, VkDescriptorSet sight) const;

private:
    static constexpr uint32_t kShade = 256;
    Image lumps_, grid_, light_, shade_, picture_, sightPicture_;
    VkExtent2D size_{}, sightSize_{};
    VkSampler edge_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline fill_ = VK_NULL_HANDLE, lightUp_ = VK_NULL_HANDLE, throwShade_ = VK_NULL_HANDLE, march_ = VK_NULL_HANDLE, mist_ = VK_NULL_HANDLE, smooth_ = VK_NULL_HANDLE;
    // This frame's.
    std::vector<SmokeVolume> volumes_;
    bool shaded_ = false, coarse_ = false;
    float fog_ = 0;
    int32_t pixel_ = 4;
    VkExtent2D seen_{}, sightSeen_{};
};

}  // namespace vern
