#include "smoke_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "textures.h"

namespace vern {
namespace {

// Mirrors the buffer in shaders/smoke.glsl; the parcels follow.
struct Head {
    int32_t counts[4];
    float view[4], shadeMiddle[4], shadeAcross[4], shadeDown[4];
    SmokeVolume volumes[kMostVolumes];
};
static_assert(sizeof(Head) + kMostSmokeParcels * sizeof(SmokeParcel) == SmokeRenderer::kBufferBytes);

constexpr VkFormat kExact = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr int32_t kSightPixel = 4;

// For bindings 19 to 29.
constexpr VkDescriptorType kTypes[SmokeRenderer::kBindings] = {
    VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_SAMPLER, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
    VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
constexpr VkShaderStageFlags kCompute = VK_SHADER_STAGE_COMPUTE_BIT, kFragment = VK_SHADER_STAGE_FRAGMENT_BIT, kStages[SmokeRenderer::kBindings] = {
    kCompute, kCompute | kFragment, kCompute | kFragment, kCompute, kCompute, kCompute | kFragment, kFragment, kCompute, kCompute, kCompute, kCompute};

uint32_t groups(uint32_t things, uint32_t each) { return (things + each - 1) / each; }

}  // namespace

VkDescriptorType SmokeRenderer::type(uint32_t binding) { return kTypes[binding - kFirstBinding]; }
VkShaderStageFlags SmokeRenderer::stages(uint32_t binding) { return kStages[binding - kFirstBinding]; }

bool SmokeRenderer::create(const Gpu& gpu, VkCommandBuffer commands, VkExtent2D eyes, VkExtent2D sight) {
    if (!uploadNoise(gpu, commands, &lumps_)) return false;
    const auto make = [&](VkFormat format, VkExtent2D size, uint32_t depth, uint32_t layers, VkImageViewType view, Image* out) {
        ImageShape s;
        s.format = format;
        s.size = size;
        s.depth = depth;
        s.layers = layers;
        s.view = view;
        s.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        return gpu.image(s, out);
    };
    size_ = {groups(eyes.width, 4), groups(eyes.height, 4)};
    sightSize_ = {groups(sight.width, kSightPixel), groups(sight.height, kSightPixel)};
    if (!make(VK_FORMAT_R8G8B8A8_UNORM, {kGridWide, kGridHigh}, kGridDeep, 1, VK_IMAGE_VIEW_TYPE_3D, &grid_) || !make(kExact, {kGridWide / 2, kGridHigh / 2}, kGridDeep / 2, 1, VK_IMAGE_VIEW_TYPE_3D, &light_) ||
        !make(kExact, {kShade, kShade}, 1, 1, VK_IMAGE_VIEW_TYPE_2D, &shade_) || !make(kExact, size_, 1, 8, VK_IMAGE_VIEW_TYPE_2D_ARRAY, &picture_) ||
        !make(kExact, sightSize_, 1, 8, VK_IMAGE_VIEW_TYPE_2D_ARRAY, &sightPicture_))
        return false;
    VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_TRY(vkCreateSampler(gpu.on.device, &s, nullptr, &edge_));
    // They are written and read in turn, every frame: one arrangement in memory serves for both.
    return gpu.once(commands, [&](VkCommandBuffer cmd) {
        VkImageMemoryBarrier b[5]{};
        const Image* all[5] = {&grid_, &light_, &shade_, &picture_, &sightPicture_};
        for (int i = 0; i < 5; ++i) {
            b[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b[i].srcQueueFamilyIndex = b[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[i].image = all[i]->handle;
            b[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
            b[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
            b[i].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        }
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 5, b);
        return true;
    });
}

bool SmokeRenderer::createPipelines(const Gpu& gpu, VkDescriptorSetLayout set, const Programs& code) {
    const VkPushConstantRange which{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(int32_t)};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &set;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &which;
    VK_TRY(vkCreatePipelineLayout(gpu.on.device, &layout, nullptr, &layout_));
    const struct { const ShaderCode& code; VkPipeline* out; } all[] = {{code.fill, &fill_}, {code.light, &lightUp_}, {code.shade, &throwShade_}, {code.march, &march_}, {code.fog, &mist_}, {code.smooth, &smooth_}};
    for (const auto& p : all) {
        VkShaderModuleCreateInfo words{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        words.codeSize = p.code.sizeBytes;
        words.pCode = p.code.words;
        VkShaderModule module = VK_NULL_HANDLE;
        VK_TRY(vkCreateShaderModule(gpu.on.device, &words, nullptr, &module));
        VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        info.stage.module = module;
        info.stage.pName = "main";
        info.layout = layout_;
        const VkResult result = vkCreateComputePipelines(gpu.on.device, VK_NULL_HANDLE, 1, &info, nullptr, p.out);
        vkDestroyShaderModule(gpu.on.device, module, nullptr);
        VK_TRY(result);
    }
    return true;
}

void SmokeRenderer::describe(const Gpu& gpu, VkDescriptorSet set, VkBuffer buffer, bool sight) const {
    const VkDescriptorBufferInfo parcels{buffer, 0, kBufferBytes};
    const VkImageView seen = sight ? sightPicture_.view : picture_.view;
    constexpr VkImageLayout any = VK_IMAGE_LAYOUT_GENERAL;
    const VkDescriptorImageInfo pictures[kBindings] = {{}, {edge_, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED}, {VK_NULL_HANDLE, lumps_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, {VK_NULL_HANDLE, grid_.view, any},
        {VK_NULL_HANDLE, light_.view, any}, {VK_NULL_HANDLE, seen, any}, {VK_NULL_HANDLE, shade_.view, any}, {VK_NULL_HANDLE, grid_.view, any}, {VK_NULL_HANDLE, light_.view, any}, {VK_NULL_HANDLE, shade_.view, any}, {VK_NULL_HANDLE, seen, any}};
    VkWriteDescriptorSet writes[kBindings]{};
    for (uint32_t i = 0; i < kBindings; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = kFirstBinding + i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = kTypes[i];
        if (i == 0) writes[i].pBufferInfo = &parcels; else writes[i].pImageInfo = &pictures[i];
    }
    vkUpdateDescriptorSets(gpu.on.device, kBindings, writes, 0, nullptr);
}

bool SmokeRenderer::prepare(const DrawList& objects, const ShadowMap& sun, bool sunny, VkExtent2D area, VkExtent2D sight, void* forEyes, void* forSight) {
    volumes_ = objects.volumes;
    if (volumes_.size() > kMostVolumes) volumes_.resize(kMostVolumes);
    shaded_ = false;
    fog_ = objects.day.fog;
    if (volumes_.empty() && fog_ <= 0) return false;

    // Right inside, or with smoke all over the view, everything is soft: fewer lines do.
    float cover = 0;
    for (const SmokeVolume& v : volumes_) {
        const Vec3 lo{v.lo[0], v.lo[1], v.lo[2]}, size = Vec3{v.hi[0], v.hi[1], v.hi[2]} - lo, eye = objects.eye;
        const Vec3 near{clampf(eye.x, lo.x, lo.x + size.x), clampf(eye.y, lo.y, lo.y + size.y), clampf(eye.z, lo.z, lo.z + size.z)};
        const float far = length(eye - near) + 0.5f * std::min({size.x, size.y, size.z});
        cover += std::min(1.0f, size.y * std::max(size.x, size.z) / (far * far * 4.5f));
        if (sunny && length(flat(lo + size * 0.5f - sun.middle)) < sun.half * 1.5f + length(size)) shaded_ = true;
    }
    coarse_ = cover > (coarse_ ? 0.45f : 0.65f);
    pixel_ = coarse_ ? 6 : 4;
    const auto part = [](VkExtent2D area, int32_t pixel, VkExtent2D most) {  // one more than needed, because looking into it blends neighbours
        return VkExtent2D{std::min(groups(area.width, uint32_t(pixel)) + 1, most.width), std::min(groups(area.height, uint32_t(pixel)) + 1, most.height)};
    };
    seen_ = part(area, pixel_, size_);
    sightSeen_ = part(sight, kSightPixel, sightSize_);

    Head head{};
    head.counts[0] = int32_t(volumes_.size());
    head.counts[1] = 64;
    const Vec3 across{sun.view.m[0], sun.view.m[4], sun.view.m[8]}, down{sun.view.m[1], sun.view.m[5], sun.view.m[9]};  // unit directions divided by half its size
    const auto four = [](float* to, Vec3 v) { to[0] = v.x; to[1] = v.y; to[2] = v.z; };
    four(head.shadeMiddle, sun.middle);
    four(head.shadeAcross, across * (sun.half * sun.half));
    four(head.shadeDown, down * (sun.half * sun.half));
    std::memcpy(head.volumes, volumes_.data(), volumes_.size() * sizeof(SmokeVolume));
    const size_t count = std::min(objects.parcels.size(), kMostSmokeParcels);
    for (const bool looking : {false, true}) {
        void* to = looking ? forSight : forEyes;
        if (!to) continue;
        const VkExtent2D all = looking ? sight : area, small = looking ? sightSeen_ : seen_;
        head.counts[2] = looking ? kSightPixel : pixel_;
        head.view[0] = float(all.width); head.view[1] = float(all.height); head.view[2] = float(small.width); head.view[3] = float(small.height);
        std::memcpy(to, &head, sizeof(head));
        std::memcpy(static_cast<char*>(to) + sizeof(head), objects.parcels.data(), count * sizeof(SmokeParcel));
    }
    return true;
}

void SmokeRenderer::uniforms(bool sight, float volume[4], float fog[4]) const {
    const float pixel = float(sight ? kSightPixel : pixel_);
    const VkExtent2D size = sight ? sightSize_ : size_;
    volume[0] = volumes_.empty() ? 0.0f : 1.0f;
    volume[1] = shaded_ ? 1.0f : 0.0f;
    volume[2] = 1.0f / (pixel * float(size.width));
    volume[3] = 1.0f / (pixel * float(size.height));
    fog[0] = fog_ * 0.024f;
    fog[1] = 1.0f / 8.0f;
    fog[2] = volume[2] * 0.5f;  // mist has no fine detail: one line of sight for every two each way
    fog[3] = volume[3] * 0.5f;
}

void SmokeRenderer::record(VkCommandBuffer cmd, VkDescriptorSet eyes, VkDescriptorSet sight) const {
    if (volumes_.empty() && fog_ <= 0) return;
    const auto wait = [&](VkPipelineStageFlags before, VkAccessFlags wrote, VkPipelineStageFlags after, VkAccessFlags reads) {
        VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        b.srcAccessMask = wrote;
        b.dstAccessMask = reads;
        vkCmdPipelineBarrier(cmd, before, after, 0, 1, &b, 0, nullptr, 0, nullptr);
    };
    constexpr VkPipelineStageFlags compute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, fragment = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    constexpr VkAccessFlags write = VK_ACCESS_SHADER_WRITE_BIT, read = VK_ACCESS_SHADER_READ_BIT;
    const auto step = [&] { wait(compute, write, compute, read); };
    const auto each = [&](VkPipeline program, int32_t cells) {  // cells: how many of the big grid's make one step
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, program);
        for (int32_t i = 0; i < int32_t(volumes_.size()); ++i) {
            const int32_t* size = volumes_[size_t(i)].size;
            vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(i), &i);
            vkCmdDispatch(cmd, groups(uint32_t(size[0] / cells), 4), groups(uint32_t(size[1] / cells), 4), groups(uint32_t(size[2] / cells), 4));
        }
    };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &eyes, 0, nullptr);
    wait(fragment | compute, write, compute, read | write);  // the last frame may still be looking
    if (!volumes_.empty()) each(fill_, 1);
    const auto mist = [&](VkPipeline program, uint32_t rim) {
        if (fog_ <= 0) return;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, program);
        for (const bool looking : {false, true}) {
            if (looking && !sight) continue;
            const VkExtent2D size = looking ? sightSeen_ : seen_;
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, looking ? &sight : &eyes, 0, nullptr);
            vkCmdDispatch(cmd, groups(size.width / 2 + rim, 8), groups(size.height / 2 + rim, 8), 2);
        }
    };
    mist(mist_, 4);
    step();
    mist(smooth_, 2);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &eyes, 0, nullptr);
    if (!volumes_.empty()) {
        each(lightUp_, 2);
        step();
        if (shaded_) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, throwShade_);
            vkCmdDispatch(cmd, kShade / 8, kShade / 8, 1);
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, march_);
        vkCmdDispatch(cmd, groups(seen_.width, 8), groups(seen_.height, 8), 2);
        if (sight) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &sight, 0, nullptr);
            vkCmdDispatch(cmd, groups(sightSeen_.width, 8), groups(sightSeen_.height, 8), 2);
        }
    }
    wait(compute, write, fragment, read);
}

void SmokeRenderer::destroy(const Gpu& gpu) {
    for (Image* i : {&lumps_, &grid_, &light_, &shade_, &picture_, &sightPicture_}) gpu.free(i);
    vkDestroySampler(gpu.on.device, edge_, nullptr);
    for (VkPipeline p : {fill_, lightUp_, throwShade_, march_, mist_, smooth_}) vkDestroyPipeline(gpu.on.device, p, nullptr);
    vkDestroyPipelineLayout(gpu.on.device, layout_, nullptr);
    *this = {};
}

}  // namespace vern
