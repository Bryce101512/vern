#include "renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "../core/log.h"
#include "shapes.h"
#include "skins.h"
#include "sky_light.h"
#include "textures.h"

namespace vern {
namespace {

// Mirrors shaders/frame.glsl (std140).
struct FrameUniforms {
    Mat4 viewProj[2];
    Mat4 skyRay[2];
    float eye[2][4];
    float sunAndTime[4];
    float mood[4];
    float volume[4];
    float fog[4];
    float sunlight[4];
    float sky[4];
    float horizon[4];
    float soft[9][4];
    float shadow[3][3][4];  // near, far, moving
    float lights[3 * DrawList::kMaxLights][4];
};
static_assert(sizeof(FrameUniforms) == 64 * 4 + 16 * (2 + 7 + 9 + 9 + 18));

constexpr uint32_t kBothEyes = 0b11;
constexpr int kHourCount = int(sizeof(kSkyLight) / sizeof(kSkyLight[0]));

constexpr size_t kCarInstances = DrawList::kMaxCars * kCarParts;
// What is drawn, then the same things once more as the sun sees them.
constexpr uint32_t kDrawn = DrawList::kMaxInstances, kCasting = 3072;
constexpr uint32_t kFirstCar = kDrawn + kCasting, kFirstPerson = kFirstCar + kCarInstances;
constexpr VkDeviceSize kInstanceBytes = (kFirstPerson + DrawList::kMaxPeople) * sizeof(Instance);
constexpr VkDeviceSize kMetalBytes = DrawList::kMaxCars * DrawList::kCageNodes * 4 * sizeof(float);
constexpr VkDeviceSize kBoneBytes = DrawList::kMaxPeople * kBones * sizeof(BoneMatrix);
static_assert(kBoneBytes <= 65536);  // as much as one uniform buffer holds on the Quest
constexpr VkDeviceSize kShadowBytes = DrawList::kMaxShadows * sizeof(ContactShadow);
constexpr VkDeviceSize kPuffBytes = DrawList::kMaxPuffs * sizeof(Puff);

// The numbers of what shaders can look at: see describe(). Those of the smoke come after them.
constexpr uint32_t kBindings = SmokeRenderer::kFirstBinding, kAllBindings = kBindings + SmokeRenderer::kBindings, kMetalAt = 17;
VkDescriptorType bindingType(uint32_t i) {
    return i >= kBindings ? SmokeRenderer::type(i) : i < 2 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : i == kMetalAt ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : i == 10 ? VK_DESCRIPTOR_TYPE_SAMPLER : i > 10 && i < 17 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
}

VkShaderStageFlags bindingStages(uint32_t i) {
    constexpr VkShaderStageFlags vertex = VK_SHADER_STAGE_VERTEX_BIT, fragment = VK_SHADER_STAGE_FRAGMENT_BIT, compute = VK_SHADER_STAGE_COMPUTE_BIT;
    return i >= kBindings ? SmokeRenderer::stages(i) : i == 0 ? vertex | fragment | compute : i == 1 || i == kMetalAt ? vertex : i >= 3 && i <= 10 ? fragment | compute : fragment;  // smoke is lit like everything else
}

uint8_t byte(float v) { return uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f); }

}  // namespace

// -------------------------------------------------------------- render pass

bool Renderer::createRenderPass(VkFormat colorFormat, bool forScope, VkRenderPass* out) {
    VkAttachmentDescription attachments[3]{};
    // 0: multisampled colour, resolved then thrown away.
    attachments[0].format = colorFormat;
    attachments[0].samples = kSamples;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    // 1: depth, also thrown away.
    attachments[1] = attachments[0];
    attachments[1].format = kDepthFormat;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    // 2: the headset's image. OpenXR wants it back in COLOR_ATTACHMENT_OPTIMAL.
    attachments[2] = attachments[0];
    attachments[2].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    if (forScope) attachments[2].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    const VkAttachmentReference color{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depth{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference resolve{2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color;
    subpass.pResolveAttachments = &resolve;
    subpass.pDepthStencilAttachment = &depth;

    // Consecutive frames share the MSAA and depth images, so make them queue up.
    VkSubpassDependency dependencies[2]{};
    VkSubpassDependency& dependency = dependencies[0];
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.dstStageMask = dependency.srcStageMask;
    dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    // The sight's picture is finished before anybody looks at it. Both kinds of pass have this, or the same pipelines would not fit both.
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    // Multiview: every draw call is broadcast to both layers (both eyes).
    VkRenderPassMultiviewCreateInfo multiview{VK_STRUCTURE_TYPE_RENDER_PASS_MULTIVIEW_CREATE_INFO};
    multiview.subpassCount = 1;
    multiview.pViewMasks = &kBothEyes;
    multiview.correlationMaskCount = 1;
    multiview.pCorrelationMasks = &kBothEyes;

    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.pNext = &multiview;
    info.attachmentCount = 3;
    info.pAttachments = attachments;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 2;
    info.pDependencies = dependencies;
    VK_TRY(vkCreateRenderPass(gpu_.on.device, &info, nullptr, out));
    return true;
}

// The same kind of pass as the main one, so every pipeline works in both. It borrows the
// main pass's own colour and depth images, which are larger, and keeps only the finished picture.
bool Renderer::createScope(VkFormat colorFormat) {
    ImageShape shape;
    shape.format = colorFormat;
    shape.size = {std::min(kScopeSize, size_.width), std::min(kScopeSize, size_.height)};
    shape.layers = 2;
    shape.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!gpu_.image(shape, &scopeImage_)) return false;

    const VkImageView views[3] = {msaaColor_.view, depth_.view, scopeImage_.view};
    VkFramebufferCreateInfo frame{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    frame.renderPass = scopePass_;
    frame.attachmentCount = 3;
    frame.pAttachments = views;
    frame.width = shape.size.width;
    frame.height = shape.size.height;
    frame.layers = 1;
    VK_TRY(vkCreateFramebuffer(gpu_.on.device, &frame, nullptr, &scopeFramebuffer_));

    return true;
}

bool Renderer::createFramebuffers(VkFormat colorFormat, const std::vector<VkImage>& targets) {
    targetViews_.assign(targets.size(), VK_NULL_HANDLE);
    framebuffers_.assign(targets.size(), VK_NULL_HANDLE);
    for (size_t i = 0; i < targets.size(); ++i) {
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = targets[i];
        view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        view.format = colorFormat;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 2};
        VK_TRY(vkCreateImageView(gpu_.on.device, &view, nullptr, &targetViews_[i]));

        const VkImageView views[3] = {msaaColor_.view, depth_.view, targetViews_[i]};
        VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        info.renderPass = renderPass_;
        info.attachmentCount = 3;
        info.pAttachments = views;
        info.width = size_.width;
        info.height = size_.height;
        info.layers = 1;  // must be 1 with multiview; the view mask picks the layers
        VK_TRY(vkCreateFramebuffer(gpu_.on.device, &info, nullptr, &framebuffers_[i]));
    }
    return true;
}

// ------------------------------------------------------- per-frame resources

bool Renderer::createCommands() {
    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = gpu_.on.queueFamily;
    VK_TRY(vkCreateCommandPool(gpu_.on.device, &pool, nullptr, &commandPool_));
    for (Frame& f : frames_) {
        VkCommandBufferAllocateInfo cmd{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cmd.commandPool = commandPool_;
        cmd.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmd.commandBufferCount = 1;
        VK_TRY(vkAllocateCommandBuffers(gpu_.on.device, &cmd, &f.commands));
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;  // so the first wait returns at once
        VK_TRY(vkCreateFence(gpu_.on.device, &fence, nullptr, &f.fence));
    }
    return true;
}

// The photographs, and the empty shadow maps.
bool Renderer::createPictures() {
    const VkCommandBuffer cmd = frames_[0].commands;  // nothing is in flight yet
    ImageShape color, normal, sky, around, font;
    if (!uploadTexture(gpu_, cmd, surfaceColorFile(), false, &surfaceColor_, &color) || !uploadTexture(gpu_, cmd, surfaceNormalFile(), false, &surfaceNormal_, &normal) ||
        !uploadTexture(gpu_, cmd, skyFile(), false, &sky_, &sky) || !uploadTexture(gpu_, cmd, aroundFile(), true, &around_, &around) ||
        !uploadTexture(gpu_, cmd, fontFile(), false, &font_, &font))
        return false;
    for (int props = 0; props < 2; ++props)
        for (int which = 0; which < 3; ++which) {
            ImageShape shape;
            if (!uploadTexture(gpu_, cmd, gearFile(props, which), false, &gearPictures_[props][which], &shape)) return false;
            if (shape.layers != uint32_t(kGearPictures[props])) { VLOGE("The models' pictures do not belong to this version"); return false; }
        }
    if (color.layers != uint32_t(Skin::Count) || normal.layers != color.layers || sky.layers != uint32_t(kHourCount) || around.layers != uint32_t(kHourCount * 6)) { VLOGE("The pictures do not belong to this version"); return false; }
    skyAt_.assign(kHourCount, VK_NULL_HANDLE);
    aroundAt_.assign(kHourCount, VK_NULL_HANDLE);
    for (uint32_t h = 0; h < uint32_t(kHourCount); ++h)
        if (!gpu_.view(sky_.handle, sky, h, 1, VK_IMAGE_VIEW_TYPE_2D, &skyAt_[h]) || !gpu_.view(around_.handle, around, h * 6, 6, VK_IMAGE_VIEW_TYPE_CUBE, &aroundAt_[h])) return false;

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu_.on.physicalDevice, &props);
    VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    s.maxLod = VK_LOD_CLAMP_NONE;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_TRY(vkCreateSampler(gpu_.on.device, &s, nullptr, &smooth_));
    s.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    VK_TRY(vkCreateSampler(gpu_.on.device, &s, nullptr, &skySampler_));
    s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    s.anisotropyEnable = gpu_.on.anisotropy ? VK_TRUE : VK_FALSE;  // streets stay sharp when seen at a slant
    s.maxAnisotropy = std::min(4.0f, props.limits.maxSamplerAnisotropy);
    VK_TRY(vkCreateSampler(gpu_.on.device, &s, nullptr, &repeat_));
    return createShadowPass(gpu_, &shadowPass_) && createShadowSampler(gpu_, &compare_) && near_.create(gpu_, shadowPass_, 2048, 42, 160, 160) &&
           far_.create(gpu_, shadowPass_, 4096, 470, 620, 620) && moving_.create(gpu_, shadowPass_, 2048, 20, 40, 260);
}

// Everything a shader can look at, in the order of the numbers in shaders/*.glsl.
void Renderer::describe(Frame& f, int hour) {
    f.hour = hour;
    for (const bool scope : {false, true}) {
        const VkDescriptorBufferInfo buffers[2] = {{scope ? f.scopeUniforms.handle : f.uniforms.handle, 0, sizeof(FrameUniforms)}, {f.bones.handle, 0, kBoneBytes}}, metal{f.metal.handle, 0, kMetalBytes};
        constexpr VkImageLayout read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, depth = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        const VkDescriptorImageInfo pictures[kBindings - 2] = {
            {smooth_, scopeImage_.view, read}, {repeat_, surfaceColor_.view, read}, {repeat_, surfaceNormal_.view, read}, {skySampler_, skyAt_[size_t(hour)], read},
            {smooth_, aroundAt_[size_t(hour)], read}, {compare_, near_.image.view, depth}, {compare_, far_.image.view, depth}, {compare_, moving_.image.view, depth},
            {repeat_, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED},
            {VK_NULL_HANDLE, gearPictures_[0][0].view, read}, {VK_NULL_HANDLE, gearPictures_[0][1].view, read}, {VK_NULL_HANDLE, gearPictures_[0][2].view, read},
            {VK_NULL_HANDLE, gearPictures_[1][0].view, read}, {VK_NULL_HANDLE, gearPictures_[1][1].view, read}, {VK_NULL_HANDLE, gearPictures_[1][2].view, read}, {}, {smooth_, font_.view, read}};
        VkWriteDescriptorSet writes[kBindings]{};
        for (uint32_t i = 0; i < kBindings; ++i) {
            writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet = scope ? f.scopeDescriptors : f.descriptors;
            writes[i].dstBinding = i;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = bindingType(i);
            if (i < 2) writes[i].pBufferInfo = &buffers[i];
            else if (i == kMetalAt) writes[i].pBufferInfo = &metal;
            else writes[i].pImageInfo = &pictures[i - 2];
        }
        vkUpdateDescriptorSets(gpu_.on.device, kBindings, writes, 0, nullptr);
        smoke_.describe(gpu_, scope ? f.scopeDescriptors : f.descriptors, scope ? f.scopeSmoke.handle : f.smoke.handle, scope);
    }
}

bool Renderer::createFrames() {
    VkDescriptorSetLayoutBinding bindings[kAllBindings]{};
    for (uint32_t i = 0; i < kAllBindings; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = bindingType(i);
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = bindingStages(i);
    }
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = kAllBindings;
    layout.pBindings = bindings;
    VK_TRY(vkCreateDescriptorSetLayout(gpu_.on.device, &layout, nullptr, &setLayout_));

    const VkDescriptorPoolSize poolSizes[6] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 * kFramesInFlight}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4 * kFramesInFlight}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * kBindings * kFramesInFlight},
                                               {VK_DESCRIPTOR_TYPE_SAMPLER, 4 * kFramesInFlight}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2 * kBindings * kFramesInFlight}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * SmokeRenderer::kBindings * kFramesInFlight}};
    VkDescriptorPoolCreateInfo descPool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    descPool.maxSets = 2 * kFramesInFlight;
    descPool.poolSizeCount = 6;
    descPool.pPoolSizes = poolSizes;
    VK_TRY(vkCreateDescriptorPool(gpu_.on.device, &descPool, nullptr, &descriptorPool_));

    for (Frame& f : frames_) {
        if (!gpu_.shared(sizeof(FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &f.uniforms, &f.mapped) ||
            !gpu_.shared(sizeof(FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &f.scopeUniforms, &f.scopeMapped) ||
            !gpu_.shared(kInstanceBytes + kShadowBytes + kPuffBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &f.moving, &f.movingMapped) ||
            !gpu_.shared(kMetalBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &f.metal, &f.metalMapped) || !gpu_.shared(kBoneBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &f.bones, &f.bonesMapped) ||
            !gpu_.shared(SmokeRenderer::kBufferBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &f.smoke, &f.smokeMapped) || !gpu_.shared(SmokeRenderer::kBufferBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &f.scopeSmoke, &f.scopeSmokeMapped))
            return false;
        for (VkDescriptorSet* target : {&f.descriptors, &f.scopeDescriptors}) {
            VkDescriptorSetAllocateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            set.descriptorPool = descriptorPool_;
            set.descriptorSetCount = 1;
            set.pSetLayouts = &setLayout_;
            VK_TRY(vkAllocateDescriptorSets(gpu_.on.device, &set, target));
        }
        describe(f, 1);
    }
    return true;
}

// ---------------------------------------------------------------- pipelines

bool Renderer::createPipelines(const ShaderSet& shaders) {
    const VkPushConstantRange sunView{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Mat4)};  // for the shadow maps
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &setLayout_;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &sunView;
    VK_TRY(vkCreatePipelineLayout(gpu_.on.device, &layout, nullptr, &pipelineLayout_));
    const struct { Layout layout; const ShaderCode& vert; const ShaderCode* frag; } all[] = {
        {Layout::None, shaders.skyVert, &shaders.skyFrag},           {Layout::World, shaders.worldVert, &shaders.worldFrag},    {Layout::Object, shaders.objectVert, &shaders.objectFrag},
        {Layout::Shadow, shaders.shadowVert, &shaders.shadowFrag}, {Layout::Puff, shaders.puffVert, &shaders.puffFrag},
        {Layout::Letter, shaders.letterVert, &shaders.letterFrag},   {Layout::Person, shaders.personVert, &shaders.gearFrag},  {Layout::Glass, shaders.glassVert, &shaders.glassFrag},
        {Layout::Depth, shaders.depthVert, nullptr},                 {Layout::DepthObject, shaders.depthCopyVert, nullptr},     {Layout::DepthModel, shaders.depthCopyVert, nullptr},
        {Layout::DepthPerson, shaders.depthPersonVert, nullptr},     {Layout::GearFine, shaders.gearVert, &shaders.gearFrag},  {Layout::GearProps, shaders.gearVert, &shaders.gearFrag},
        {Layout::Leaves, shaders.gearVert, &shaders.gearFrag},       {Layout::DepthLeaves, shaders.depthLeafVert, &shaders.depthLeafFrag}, {Layout::CarFine, shaders.gearVert, &shaders.gearFrag},
        {Layout::CarProps, shaders.gearVert, &shaders.gearFrag},     {Layout::Bent, shaders.carVert, &shaders.gearFrag},        {Layout::DepthBent, shaders.depthCarVert, nullptr},
        {Layout::Pane, shaders.carVert, &shaders.paneFrag}};
    for (const auto& p : all) if (!createPipeline(p.vert, p.frag, p.layout, &pipelines_[int(p.layout)])) return false;
    return smoke_.createPipelines(gpu_, setLayout_, shaders.smoke);
}

bool Renderer::createPipeline(const ShaderCode& vert, const ShaderCode* frag, Layout layout, VkPipeline* out) {
    VkShaderModule modules[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    const ShaderCode* code[2] = {&vert, frag};
    const uint32_t stageCount = frag ? 2 : 1;
    for (uint32_t i = 0; i < stageCount; ++i) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = code[i]->sizeBytes;
        info.pCode = code[i]->words;
        const VkResult r = vkCreateShaderModule(gpu_.on.device, &info, nullptr, &modules[i]);
        if (r != VK_SUCCESS) {
            VLOGE("Shader module creation failed: %d", int(r));
            vkDestroyShaderModule(gpu_.on.device, modules[0], nullptr);
            return false;
        }
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    for (uint32_t i = 0; i < stageCount; ++i) {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[i].module = modules[i];
        stages[i].pName = "main";
    }
    // All kinds of picture-covered models share their shaders.
    const bool person = layout == Layout::Person, pane = layout == Layout::Pane, bent = layout == Layout::Bent || pane, gear = person || (layout >= Layout::GearFine && layout <= Layout::Pane);
    const int32_t kind = person ? 0 : bent ? int(GearKind::CarFine) : int(layout) - int(Layout::GearFine);
    const VkSpecializationMapEntry entry{0, 0, sizeof(kind)};
    const VkSpecializationInfo which{1, &entry, sizeof(kind), &kind};
    if (gear) stages[0].pSpecializationInfo = stages[1].pSpecializationInfo = &which;

    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attributes;
    const auto field = [&](uint32_t binding, VkFormat format, size_t offset) {
        attributes.push_back({uint32_t(attributes.size()), binding, format, uint32_t(offset)});
    };
    const bool mesh = layout == Layout::Object, sunOnly = layout >= Layout::Depth;
    if (layout == Layout::World || mesh) {
        bindings.push_back({0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX});
        field(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position));
        field(0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(Vertex, normal));
    }
    const bool glass = layout == Layout::Glass;
    if (glass) {
        bindings.push_back({0, sizeof(ModelVertex), VK_VERTEX_INPUT_RATE_VERTEX});
        field(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(ModelVertex, position));
        field(0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(ModelVertex, normal));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(ModelVertex, color));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(ModelVertex, surface));
    }
    if (gear) {
        bindings.push_back({0, person ? uint32_t(sizeof(PersonVertex)) : uint32_t(sizeof(GearVertex)), VK_VERTEX_INPUT_RATE_VERTEX});
        field(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(GearVertex, position));
        field(0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(GearVertex, normal));
        field(0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(GearVertex, tangent));
        field(0, VK_FORMAT_R16G16_SNORM, offsetof(GearVertex, uv));
    }
    if (layout == Layout::World) {
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, surface));
        field(0, VK_FORMAT_R16G16_SNORM, offsetof(Vertex, place));
    } else if (sunOnly) {
        const uint32_t stride = layout == Layout::DepthModel || layout == Layout::DepthLeaves || layout == Layout::DepthBent ? sizeof(ModelVertex) : layout == Layout::DepthPerson ? sizeof(PersonVertex) : sizeof(Vertex);
        bindings.push_back({0, stride, VK_VERTEX_INPUT_RATE_VERTEX});
        field(0, VK_FORMAT_R32G32B32_SFLOAT, 0);
        if (layout != Layout::Depth) bindings.push_back({1, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE});
        if (layout != Layout::Depth && layout != Layout::DepthPerson) for (size_t row = 0; row < 3; ++row) field(1, VK_FORMAT_R32G32B32A32_SFLOAT, row * 4 * sizeof(float));
        if (layout == Layout::DepthLeaves) {
            field(0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(GearVertex, tangent));
            field(0, VK_FORMAT_R16G16_SNORM, offsetof(GearVertex, uv));
        }
        if (layout == Layout::DepthBent) {
            field(1, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, surface));
            bindings.push_back({2, sizeof(BendVertex), VK_VERTEX_INPUT_RATE_VERTEX});
            field(2, VK_FORMAT_R16G16B16A16_UINT, offsetof(BendVertex, node));
            field(2, VK_FORMAT_R8G8B8A8_UNORM, offsetof(BendVertex, weight));
        }
        if (layout == Layout::DepthPerson) {
            field(1, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, surface));
            field(0, VK_FORMAT_R8G8B8A8_UINT, offsetof(PersonVertex, bone));
            field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(PersonVertex, weight));
        }
    } else if (mesh || glass || gear) {
        bindings.push_back({1, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE});
        for (size_t row = 0; row < 3; ++row) field(1, VK_FORMAT_R32G32B32A32_SFLOAT, row * 4 * sizeof(float));
        field(1, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, color));
        field(1, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, surface));
        if (layout == Layout::Person) {
            field(0, VK_FORMAT_R8G8B8A8_UINT, offsetof(PersonVertex, bone));
            field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(PersonVertex, weight));
        }
        if (bent) {
            bindings.push_back({2, sizeof(BendVertex), VK_VERTEX_INPUT_RATE_VERTEX});
            field(2, VK_FORMAT_R16G16B16A16_UINT, offsetof(BendVertex, node));
            field(2, VK_FORMAT_R8G8B8A8_UNORM, offsetof(BendVertex, weight));
        }
    } else if (layout == Layout::Shadow) {
        bindings.push_back({0, sizeof(ContactShadow), VK_VERTEX_INPUT_RATE_INSTANCE});
        field(0, VK_FORMAT_R32G32B32A32_SFLOAT, 0);
        field(0, VK_FORMAT_R32G32B32A32_SFLOAT, 4 * sizeof(float));
    } else if (layout == Layout::Letter) {
        bindings.push_back({0, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE});
        for (size_t row = 0; row < 3; ++row) field(0, VK_FORMAT_R32G32B32A32_SFLOAT, row * 4 * sizeof(float));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, color));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, surface));
    } else if (layout == Layout::Puff) {
        bindings.push_back({0, sizeof(Puff), VK_VERTEX_INPUT_RATE_INSTANCE});
        field(0, VK_FORMAT_R32G32B32A32_SFLOAT, 0);
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Puff, color));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Puff, shape));
        field(0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(Puff, plane));
        field(0, VK_FORMAT_R32_SFLOAT, offsetof(Puff, above));
    }
    VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertexInput.vertexBindingDescriptionCount = uint32_t(bindings.size());
    vertexInput.pVertexBindingDescriptions = bindings.data();
    vertexInput.vertexAttributeDescriptionCount = uint32_t(attributes.size());
    vertexInput.pVertexAttributeDescriptions = attributes.data();
    const bool solid = layout == Layout::World || mesh || (gear && !pane);

    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = layout == Layout::Shadow || layout == Layout::Puff || layout == Layout::Letter ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    if (sunOnly) {  // pushed back a little, so that lit surfaces do not shade themselves
        raster.depthBiasEnable = VK_TRUE;
        raster.depthBiasConstantFactor = 2.0f;
        raster.depthBiasSlopeFactor = 2.2f;
    }
    raster.cullMode = (solid && !bent && layout != Layout::Leaves) || layout == Layout::Letter ? VkCullModeFlags(VK_CULL_MODE_BACK_BIT) : VkCullModeFlags(VK_CULL_MODE_NONE);
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = sunOnly ? VK_SAMPLE_COUNT_1_BIT : kSamples;
    multisample.alphaToCoverageEnable = layout == Layout::Leaves ? VK_TRUE : VK_FALSE;

    // Reversed depth: nearer is GREATER. The sky sits at exactly 0 and is drawn
    // last, so it only shades pixels that nothing else covered.
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = sunOnly || solid ? VK_TRUE : VK_FALSE;
    depth.depthCompareOp = sunOnly ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_GREATER_OR_EQUAL;

    VkPipelineColorBlendAttachmentState blendAttachment{};
    if (!sunOnly && !solid && layout != Layout::None) {
        blendAttachment.blendEnable = VK_TRUE;
        blendAttachment.srcColorBlendFactor = layout != Layout::Shadow ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA;
        blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
        blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = sunOnly ? 0 : 1;
    blend.pAttachments = &blendAttachment;

    // Viewport and scissor are set per frame, ready for dynamic resolution.
    const VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;

    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = stageCount;
    info.pStages = stages;
    info.pVertexInputState = &vertexInput;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dynamic;
    info.layout = pipelineLayout_;
    info.renderPass = sunOnly ? shadowPass_ : renderPass_;
    const VkResult result = vkCreateGraphicsPipelines(gpu_.on.device, VK_NULL_HANDLE, 1, &info, nullptr, out);
    for (VkShaderModule m : modules) vkDestroyShaderModule(gpu_.on.device, m, nullptr);
    if (result != VK_SUCCESS) VLOGE("Pipeline %d was refused", int(layout));
    VK_TRY(result);
    return true;
}

// ------------------------------------------------------------- scene upload

bool Renderer::uploadScene(const SceneMesh& scene) {
    // The unit shapes share the map's buffers, placed after it.
    SceneMesh shapes;
    indexCount_ = uint32_t(scene.indices.size());
    chunks_ = scene.chunks;
    for (size_t i = 0; i < size_t(Shape::Count); ++i) {
        const size_t before = shapes.indices.size();
        appendShape(Shape(i), shapes);
        shapes_[i] = {indexCount_ + uint32_t(before), uint32_t(shapes.indices.size() - before), int32_t(scene.vertices.size())};
    }
    const VkDeviceSize sceneVertexBytes = scene.vertices.size() * sizeof(Vertex);
    const VkDeviceSize sceneIndexBytes = scene.indices.size() * sizeof(uint32_t);
    const VkDeviceSize vertexBytes = sceneVertexBytes + shapes.vertices.size() * sizeof(Vertex);
    const VkDeviceSize indexBytes = sceneIndexBytes + shapes.indices.size() * sizeof(uint32_t);

    std::vector<char> vertices(vertexBytes), indices(indexBytes);
    std::memcpy(vertices.data(), scene.vertices.data(), size_t(sceneVertexBytes));
    std::memcpy(vertices.data() + sceneVertexBytes, shapes.vertices.data(), size_t(vertexBytes - sceneVertexBytes));
    std::memcpy(indices.data(), scene.indices.data(), size_t(sceneIndexBytes));
    std::memcpy(indices.data() + sceneIndexBytes, shapes.indices.data(), size_t(indexBytes - sceneIndexBytes));
    return upload(vertices.data(), vertexBytes, indices.data(), indexBytes, &vertices_, &indices_);
}

bool Renderer::uploadModels() {
    if (!loadModels(&models_) || !loadGear(&gear_) || !loadPerson(&person_)) { VLOGE("The detailed models do not belong to this version"); return false; }
    return upload(person_.vertices, person_.vertexCount * sizeof(PersonVertex), person_.indices, person_.indexCount * sizeof(uint32_t), &personVertices_, &personIndices_) &&
           upload(models_.vertices, models_.vertexCount * sizeof(ModelVertex), models_.indices, models_.indexCount * sizeof(uint32_t), &modelVertices_, &modelIndices_) &&
           upload(gear_.vertices, gear_.vertexCount * sizeof(GearVertex), gear_.indices, gear_.indexCount * sizeof(uint32_t), &gearVertices_, &gearIndices_);
}

// The vehicles, and for every corner the four points of the cage it hangs from.
bool Renderer::uploadVehicles() {
    if (!loadVehicles(&vehicles_)) { VLOGE("The vehicles do not belong to this version"); return false; }
    std::vector<BendVertex> bends(vehicles_.vertexCount);
    const CarModel* cages[kVehicles] = {&jeepModel(), &sedanModel(), &heliModel()};
    for (int v = 0; v < kVehicles; ++v) {
        if (cages[v]->cage.nodes.size() > DrawList::kCageNodes) { VLOGE("Vehicle %d has too large a cage", v); return false; }
        for (const VehicleFile::Version& version : vehicles_.version[v])
            for (uint32_t i = 0; i < version.all.vertexCount; ++i) {
                const float* p = vehicles_.vertices[uint32_t(version.all.firstVertex) + i].position;
                const Binding b = cages[v]->bind({p[0], p[1], p[2]});
                BendVertex& out = bends[uint32_t(version.all.firstVertex) + i];
                for (size_t k = 0; k < 4; ++k) { out.node[k] = b.node[k]; out.weight[k] = byte(b.weight[k]); }
            }
    }
    const uint32_t nothing = 0;
    Buffer unused;
    const bool ok = upload(vehicles_.vertices, vehicles_.vertexCount * sizeof(GearVertex), vehicles_.indices, vehicles_.indexCount * sizeof(uint32_t), &vehicleVertices_, &vehicleIndices_) &&
                    upload(bends.data(), bends.size() * sizeof(BendVertex), &nothing, sizeof(nothing), &vehicleBends_, &unused);
    gpu_.free(&unused);
    return ok;
}

// Into the GPU's own memory, by way of a buffer that both can reach.
bool Renderer::upload(const void* vertices, VkDeviceSize vertexBytes, const void* indices, VkDeviceSize indexBytes, Buffer* vertexBuffer, Buffer* indexBuffer) {
    if (!gpu_.buffer(vertexBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, vertexBuffer) ||
        !gpu_.buffer(indexBytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, indexBuffer))
        return false;
    Buffer staging;
    void* mapped = nullptr;
    bool ok = gpu_.shared(vertexBytes + indexBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &staging, &mapped);
    if (ok) {
        std::memcpy(mapped, vertices, size_t(vertexBytes));
        std::memcpy(static_cast<char*>(mapped) + vertexBytes, indices, size_t(indexBytes));
        // Borrow the first frame's command buffer; nothing is in flight yet.
        ok = gpu_.once(frames_[0].commands, [&](VkCommandBuffer cmd) {
            const VkBufferCopy vertexCopy{0, 0, vertexBytes}, indexCopy{vertexBytes, 0, indexBytes};
            vkCmdCopyBuffer(cmd, staging.handle, vertexBuffer->handle, 1, &vertexCopy);
            vkCmdCopyBuffer(cmd, staging.handle, indexBuffer->handle, 1, &indexCopy);
            VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
            return true;
        });
    }
    gpu_.free(&staging);
    return ok;
}

// --------------------------------------------------------------- public API

bool Renderer::init(const GraphicsDevice& gpu, VkFormat colorFormat, VkExtent2D size,
                    const std::vector<VkImage>& targets, const ShaderSet& shaders, const SceneMesh& scene) {
    gpu_.start(gpu);
    size_ = size;
    ImageShape shared;  // colour and depth live only in the GPU's on-chip tile memory, which saves bandwidth
    shared.size = size_;
    shared.layers = 2;
    shared.samples = kSamples;
    shared.onlyOnChip = true;
    ImageShape color = shared, depth = shared;
    color.format = colorFormat;
    color.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    depth.format = kDepthFormat;
    depth.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    depth.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    const bool ok = gpu_.image(color, &msaaColor_) && gpu_.image(depth, &depth_) && createRenderPass(colorFormat, false, &renderPass_) && createRenderPass(colorFormat, true, &scopePass_) &&
                    createFramebuffers(colorFormat, targets) && createCommands() && createScope(colorFormat) && createPictures() && smoke_.create(gpu_, frames_[0].commands, size_, {kScopeSize, kScopeSize}) && createFrames() && createPipelines(shaders) &&
                    uploadScene(scene) && uploadModels() && uploadVehicles() && placeScenery(scene);
    if (ok) VLOGI("Renderer ready: %ux%u per eye, 4x MSAA, %u triangles", size.width, size.height, indexCount_ / 3);
    return ok;
}

// Trees and street furniture, sorted by model, in a buffer of their own.
bool Renderer::placeScenery(const SceneMesh& scene) {
    scenery_.clear();
    for (const SceneMesh::Furniture& f : scene.furniture) {
        Standing s{};
        s.gear = f.model;
        const Pose at{f.at, f.lying ? yawRotation(f.yaw) * Quat{0.70710678f, 0, 0, 0.70710678f} : yawRotation(f.yaw)};
        s.copy = DrawList::copyAt(at, {f.paint}, {f.scale, f.scale, f.scale}, 0, f.sky);
        s.copy.surface[3] = uint8_t(clampf(f.lamp, 0, 1) * 255.0f + 0.5f);  // only when street lamps are up
        s.radius = kGearRadius[f.model] * f.scale;
        s.centre = at.position + rotate(at.rotation, kGearCentre[f.model] * f.scale);
        s.reach = f.reach;
        s.fine = s.radius * (GearKind(kGearKind[f.model]) >= GearKind::CarFine ? DrawList::kCarFine : 1.0f);
        scenery_.push_back(s);
    }
    std::stable_sort(scenery_.begin(), scenery_.end(), [](const Standing& p, const Standing& q) { return p.gear < q.gear; });
    std::vector<Instance> copies(std::max<size_t>(scenery_.size(), 1));
    for (size_t i = 0; i < scenery_.size(); ++i) copies[i] = scenery_[i].copy;
    const uint32_t nothing = 0;
    Buffer unused;
    const bool ok = upload(copies.data(), copies.size() * sizeof(Instance), &nothing, sizeof(nothing), &sceneryCopies_, &unused);
    gpu_.free(&unused);
    return ok;
}

template <class Seen> void Renderer::gather(const DrawList& objects, Instance* instances, uint32_t* used, uint32_t limit, int coarser, const Seen& seen, std::vector<Copies>* glass, std::vector<Copies>* gear) const {
    const auto add = [&](const std::vector<Instance>& list, Vec3 c, float radius, const ModelRange& range, std::vector<Copies>* out) {
        const uint32_t first = *used;
        for (const Instance& i : list) {
            if (*used >= limit) break;
            const Vec3 at{i.rows[0][0] * c.x + i.rows[0][1] * c.y + i.rows[0][2] * c.z + i.rows[0][3], i.rows[1][0] * c.x + i.rows[1][1] * c.y + i.rows[1][2] * c.z + i.rows[1][3],
                          i.rows[2][0] * c.x + i.rows[2][1] * c.y + i.rows[2][2] * c.z + i.rows[2][3]};
            if (seen(at, radius)) instances[(*used)++] = i;
        }
        if (*used > first && range.indexCount) out->push_back({range, first, *used - first});
    };
    if (glass)
        for (int m = 0; m < kModels; ++m)
            for (int lod = 0; lod < kLods; ++lod) add(objects.models[m][lod], kModelCentre[m], kModelRadius[m], models_.range[m][std::min(lod + coarser, kLods - 1)], glass);
    for (int g = 0; g < kGears; ++g)
        for (int lod = 0; lod < kLods; ++lod) add(objects.gear[g][lod], kGearCentre[g], kGearRadius[g], gear_.range[g][std::min(lod + coarser, kLods - 1)], &gear[kGearKind[g]]);
}

template <class Seen> void Renderer::gatherScenery(const DrawList& objects, Instance* instances, uint32_t* used, uint32_t limit, const Seen& seen, std::vector<Copies>* gear) const {
    for (size_t i = 0; i < scenery_.size();) {
        const uint32_t g = scenery_[i].gear;
        size_t end = i;
        while (end < scenery_.size() && scenery_[end].gear == g) ++end;
        for (int lod = 0; lod < kLods; ++lod) {
            const uint32_t first = *used;
            for (size_t k = i; k < end && *used < limit; ++k) {
                const Standing& s = scenery_[k];
                const float far = objects.nearness(s.centre);
                if (far > s.reach || DrawList::lodFor(far, s.fine) != lod || !seen(s.centre, s.radius)) continue;
                instances[(*used)++] = s.copy;
            }
            if (*used > first && gear_.range[g][lod].indexCount) gear[kGearKind[g]].push_back({gear_.range[g][lod], first, *used - first});
        }
        i = end;
    }
}

bool Renderer::render(uint32_t targetIndex, const EyeView eyes[2], float timeSeconds, const DrawList& objects, VkExtent2D area) {
    if (!area.width || !area.height) area = size_;
    Frame& f = frames_[frameIndex_];
    frameIndex_ = (frameIndex_ + 1) % kFramesInFlight;
    VK_TRY(vkWaitForFences(gpu_.on.device, 1, &f.fence, VK_TRUE, UINT64_MAX));

    const int hour = std::clamp(objects.day.hour, 0, kHourCount - 1);
    const SkyLight& light = kSkyLight[hour];
    if (f.hour != hour) describe(f, hour);  // nothing uses this frame's descriptors now
    const Vec3 head = (eyes[0].position + eyes[1].position) * 0.5f;

    // Point the sun's cameras.
    const bool newHour = shadowHour_ != hour;
    shadowHour_ = hour;
    if (newHour) { near_.ready = far_.ready = false; }
    const Vec3 around{head.x, head.y < 45 ? head.y : 0, head.z};  // from high up, the sharp map stays on the streets
    if (!near_.ready || length(near_.middle - around) > 9) { near_.aim(around, light.toward); near_.ready = false; }
    if (!far_.ready) far_.aim({0, 0, -50}, light.toward);
    const Vec3 look = flat(rotate(eyes[0].orientation, {0, 0, -1}));
    moving_.aim(head + look * 7.0f, light.toward);

    FrameUniforms u;
    for (int e = 0; e < 2; ++e) {
        const EyeView& eye = eyes[e];
        u.viewProj[e] = projectionFromFov(eye.fov, kNearPlane) * viewFromPose(eye.position, eye.orientation);
        u.skyRay[e] = skyRayMatrix(eye.orientation, eye.fov);
        u.eye[e][0] = eye.position.x; u.eye[e][1] = eye.position.y; u.eye[e][2] = eye.position.z; u.eye[e][3] = 1;
    }
    const auto four = [](float* to, Vec3 v, float w) { to[0] = v.x; to[1] = v.y; to[2] = v.z; to[3] = w; };
    const size_t lights = std::min(objects.lights.size(), DrawList::kMaxLights);
    four(u.sunAndTime, light.toward, timeSeconds);
    u.mood[0] = objects.hurt; u.mood[1] = objects.dark; u.mood[2] = 1.0f / float(area.width); u.mood[3] = 1.0f / float(area.height);
    four(u.sunlight, light.sun, objects.day.night);
    four(u.sky, {light.range, light.haze * 0.0020f, objects.day.lamps}, float(lights));
    four(u.horizon, light.horizon, light.exposure);
    for (int i = 0; i < 9; ++i) {
        constexpr float k[9] = {0.282095f, 0.488603f, 0.488603f, 0.488603f, 1.092548f, 1.092548f, 0.315392f, 1.092548f, 0.546274f};
        four(u.soft[i], light.soft[i] * k[i], 0);
    }
    const ShadowMap* maps[3] = {&near_, &far_, &moving_};
    for (int i = 0; i < 3; ++i) maps[i]->rows(u.shadow[i]);
    for (size_t i = 0; i < DrawList::kMaxLights; ++i) {
        const SpotLight l = i < lights ? objects.lights[i] : SpotLight{};
        four(u.lights[i * 3], l.from, l.reach);
        four(u.lights[i * 3 + 1], l.along, std::cos(l.halfAngle));
        four(u.lights[i * 3 + 2], l.color, 0);
    }
    const bool scope = objects.scope.on;
    const VkExtent2D small{std::min(kScopeSize, size_.width), std::min(kScopeSize, size_.height)};
    const bool smoky = smoke_.prepare(objects, near_, light.sun.x + light.sun.y + light.sun.z > 0, area, small, f.smokeMapped, scope ? f.scopeSmokeMapped : nullptr);
    smoke_.uniforms(false, u.volume, u.fog);
    std::memcpy(f.mapped, &u, sizeof(u));
    Mat4 scopeViews[2];
    if (scope) {
        FrameUniforms sight = u;
        const float a = objects.scope.halfAngle;
        const FovTan fov{-a, a, a, -a};
        for (int e = 0; e < 2; ++e) {
            sight.viewProj[e] = scopeViews[e] = projectionFromFov(fov, 0.3f) * viewFromPose(objects.scope.from.position, objects.scope.from.rotation);
            sight.skyRay[e] = skyRayMatrix(objects.scope.from.rotation, fov);
            sight.eye[e][0] = objects.scope.from.position.x; sight.eye[e][1] = objects.scope.from.position.y; sight.eye[e][2] = objects.scope.from.position.z;
        }
        sight.mood[0] = sight.mood[1] = 0;
        smoke_.uniforms(true, sight.volume, sight.fog);
        std::memcpy(f.scopeMapped, &sight, sizeof(sight));
    }

    uint32_t firstInstance[size_t(Shape::Count)], instanceCount[size_t(Shape::Count)], used = 0;
    Instance* instances = static_cast<Instance*>(f.movingMapped);
    for (size_t i = 0; i < size_t(Shape::Count); ++i) {
        const std::vector<Instance>& list = objects.shapes[i];
        firstInstance[i] = used;
        instanceCount[i] = uint32_t(std::min(list.size(), size_t(kDrawn - used)));
        if (instanceCount[i]) std::memcpy(instances + used, list.data(), instanceCount[i] * sizeof(Instance));
        used += instanceCount[i];
    }
    const uint32_t firstLetter = used, letterCount = uint32_t(std::min(objects.letters.size(), size_t(kDrawn - used)));
    if (letterCount) std::memcpy(instances + used, objects.letters.data(), letterCount * sizeof(Instance));
    used += letterCount;
    // Is it in front of an eye, or does it throw a shadow near us?
    const auto inSight = [&](Vec3 at, float r) { const Vec3 reach{r, r, r}; return boxInView(u.viewProj[0], at - reach, at + reach) || boxInView(u.viewProj[1], at - reach, at + reach); };
    const auto casts = [&](Vec3 at, float r) { const Vec3 reach{r, r, r}; return boxInView(moving_.view, at - reach, at + reach); };
    glass_.clear();
    for (std::vector<Copies>& g : gearCopies_) g.clear();
    for (std::vector<Copies>& g : gearCasters_) g.clear();
    gather(objects, instances, &used, kDrawn, 0, inSight, &glass_, gearCopies_);
    gatherScenery(objects, instances, &used, kDrawn, inSight, gearCopies_);
    uint32_t casting = kDrawn;
    gather(objects, instances, &casting, kDrawn + kCasting, 1, casts, nullptr, gearCasters_);

    // Vehicles. Where the points of a cage are now is sent only when that has changed since this frame slot last saw it.
    struct Panel { ModelRange range; uint32_t instance; bool seen, casts, pane; };  // pane: seen through, so drawn last
    Panel panels[kCarInstances];
    size_t panelCount = 0;
    for (const CarDraw& car : objects.cars) {
        if (car.slot >= DrawList::kMaxCars || !car.metal) continue;
        const float far = car.model == Vehicle::Helicopter ? 6.5f : 2.5f;
        const bool seen = inSight(car.pose.position, far), shades = casts(car.pose.position, far);
        if (!seen && !shades) continue;
        const bool dented = car.metal->isDented();
        if (dented && f.carVersion[car.slot] != car.metal->version()) {
            f.carVersion[car.slot] = car.metal->version();
            float(*to)[4] = static_cast<float(*)[4]>(f.metalMapped) + car.slot * DrawList::kCageNodes;
            for (size_t i = 0; i < car.metal->cage().nodes.size(); ++i) { const Vec3 m = car.metal->moved(i); to[i][0] = m.x; to[i][1] = m.y; to[i][2] = m.z; to[i][3] = 0; }
        }
        const Instance copy = DrawList::copyAt(car.pose, {car.paint, 0, car.burnt}, {1, 1, 1}, car.lamp, car.ambient);
        const int lod = DrawList::lodFor(objects.nearness(car.pose.position), far * DrawList::kCarFine);
        const auto add = [&](const ModelRange& range, float shine, bool pane = false) {
            if (!range.indexCount || panelCount >= kCarInstances) return;
            const uint32_t slot = uint32_t(kFirstCar + panelCount);
            instances[slot] = copy;
            instances[slot].color[3] = byte(shine);
            instances[slot].surface[3] = dented ? car.slot : 255;
            panels[panelCount++] = {range, slot, seen, shades && !pane, pane};
        };
        // Parts that lie next to each other and look the same go together.
        const VehicleFile::Version& version = vehicles_.version[int(car.model)][lod];
        size_t order[kCarParts];
        for (size_t p = 0; p < kCarParts; ++p) order[p] = p;
        std::sort(order, order + kCarParts, [&](size_t a, size_t b) { return version.part[a].firstIndex < version.part[b].firstIndex; });
        ModelRange run;
        float shine = 0;
        for (size_t p : order) {
            const ModelRange& part = version.part[p];
            if (car.hidden[p] || !part.indexCount) continue;
            if (car.model == Vehicle::Helicopter && p == size_t(CarPart::GlassFront)) { add(part, 0, true); continue; }
            if (run.indexCount && run.firstIndex + run.indexCount == part.firstIndex && shine == car.shine[p]) { run.indexCount += part.indexCount; continue; }
            add(run, shine);
            run = part;
            shine = car.shine[p];
        }
        add(run, shine);
    }
    // People. Their place in the list of bones travels in the last byte of their instance.
    struct Worn { ModelRange range, plain; uint32_t instance; bool seen, casts; };
    Worn worn[DrawList::kMaxPeople * kPersonParts];
    size_t wornCount = 0, personCount = 0;
    for (const PersonDraw& p : objects.people) {
        if (personCount >= DrawList::kMaxPeople) break;
        const bool seen = inSight(p.centre, 1.3f), shades = casts(p.centre, 1.3f);
        if (!seen && !shades) continue;
        std::memcpy(static_cast<BoneMatrix*>(f.bonesMapped) + personCount * kBones, p.bones, sizeof(p.bones));
        const uint32_t slot = uint32_t(kFirstPerson + personCount);
        instances[slot] = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}, {byte(p.coat.paint.x), byte(p.coat.paint.y), byte(p.coat.paint.z), p.coat.camouflage},
                           {byte(p.lamp), byte(p.ambient), byte(p.coat.burnt), uint8_t(personCount)}};
        ++personCount;
        // Your own head is not drawn for you, but it has a shadow.
        for (int part = 0; part < kPersonParts; ++part)
            worn[wornCount++] = {person_.range[part][p.lod[part]], person_.range[part][std::max<int>(1, p.lod[part])], slot, seen && p.shown[part], shades};
    }
    const uint32_t shadowCount = uint32_t(std::min(objects.shadows.size(), DrawList::kMaxShadows));
    if (shadowCount) std::memcpy(static_cast<char*>(f.movingMapped) + kInstanceBytes, objects.shadows.data(), shadowCount * sizeof(ContactShadow));
    const uint32_t puffCount = uint32_t(std::min(objects.puffs.size(), DrawList::kMaxPuffs));
    if (puffCount) std::memcpy(static_cast<char*>(f.movingMapped) + kInstanceBytes + kShadowBytes, objects.puffs.data(), puffCount * sizeof(Puff));

    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(f.commands, &begin));

    const auto bind = [&](Layout l) { vkCmdBindPipeline(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline(l)); };
    const auto source = [&](VkBuffer vertices, VkBuffer indices) {
        const VkBuffer buffers[2] = {vertices, f.moving.handle};
        const VkDeviceSize offsets[2] = {0, 0};
        vkCmdBindVertexBuffers(f.commands, 0, 2, buffers, offsets);
        vkCmdBindIndexBuffer(f.commands, indices, 0, VK_INDEX_TYPE_UINT32);
    };
    const auto vehicles = [&] {
        const VkBuffer buffers[3] = {vehicleVertices_.handle, f.moving.handle, vehicleBends_.handle};
        const VkDeviceSize offsets[3] = {0, 0, 0};
        vkCmdBindVertexBuffers(f.commands, 0, 3, buffers, offsets);
        vkCmdBindIndexBuffer(f.commands, vehicleIndices_.handle, 0, VK_INDEX_TYPE_UINT32);
    };
    const auto frameOf = [&](VkExtent2D size) {
        const VkViewport viewport{0, 0, float(size.width), float(size.height), 0, 1};
        const VkRect2D scissor{{0, 0}, size};
        vkCmdSetViewport(f.commands, 0, 1, &viewport);
        vkCmdSetScissor(f.commands, 0, 1, &scissor);
    };
    vkCmdBindDescriptorSets(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, &f.descriptors, 0, nullptr);

    // First what the sun sees.
    const auto fromTheSun = [&](const ShadowMap& map, const auto& draw) {
        VkClearValue clear{};
        clear.depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        pass.renderPass = shadowPass_;
        pass.framebuffer = map.frame;
        pass.renderArea = {{0, 0}, {map.size, map.size}};
        pass.clearValueCount = 1;
        pass.pClearValues = &clear;
        vkCmdBeginRenderPass(f.commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
        frameOf({map.size, map.size});
        vkCmdPushConstants(f.commands, pipelineLayout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Mat4), &map.view);
        draw();
        vkCmdEndRenderPass(f.commands);
    };
    for (ShadowMap* map : {&near_, &far_}) {
        if (map->ready) continue;
        map->ready = true;
        fromTheSun(*map, [&] {
            source(vertices_.handle, indices_.handle);
            bind(Layout::Depth);
            const Mat4 both[2] = {map->view, map->view};
            findVisible(chunks_, both, map->middle, &shaded_, map == &near_ ? kNearDetail : 0.0f);
            for (const DrawRange& r : shaded_) vkCmdDrawIndexed(f.commands, r.count, 1, r.first, 0, 0);
            // Trees and street furniture, which keep to buffers of their own.
            const VkBuffer buffers[2] = {gearVertices_.handle, sceneryCopies_.handle};
            const VkDeviceSize offsets[2] = {0, 0};
            vkCmdBindVertexBuffers(f.commands, 0, 2, buffers, offsets);
            vkCmdBindIndexBuffer(f.commands, gearIndices_.handle, 0, VK_INDEX_TYPE_UINT32);
            for (const bool leaves : {false, true}) {
                bind(leaves ? Layout::DepthLeaves : Layout::DepthModel);
                for (size_t i = 0; i < scenery_.size(); ++i) {
                    const Standing& s = scenery_[i];
                    if ((GearKind(kGearKind[s.gear]) == GearKind::Leaves) != leaves) continue;
                    if (map == &near_ && !boxInView(map->view, s.centre - Vec3{s.radius, s.radius, s.radius}, s.centre + Vec3{s.radius, s.radius, s.radius})) continue;
                    size_t end = i + 1;  // the far map takes them all, in one go for each kind
                    if (map == &far_) while (end < scenery_.size() && scenery_[end].gear == s.gear) ++end;
                    const ModelRange& r = gear_.range[s.gear][map == &near_ ? 1 : 2];
                    if (r.indexCount) vkCmdDrawIndexed(f.commands, r.indexCount, uint32_t(end - i), r.firstIndex, r.firstVertex, uint32_t(i));
                    i = end - 1;
                }
            }
        });
    }
    fromTheSun(moving_, [&] {
        source(vertices_.handle, indices_.handle);
        bind(Layout::DepthObject);
        for (size_t i = 0; i < size_t(Shape::Count); ++i)
            if (instanceCount[i]) vkCmdDrawIndexed(f.commands, shapes_[i].indexCount, instanceCount[i], shapes_[i].firstIndex, shapes_[i].firstVertex, firstInstance[i]);
        if (panelCount) {
            bind(Layout::DepthBent);
            vehicles();
            for (size_t i = 0; i < panelCount; ++i) if (panels[i].casts) vkCmdDrawIndexed(f.commands, panels[i].range.indexCount, 1, panels[i].range.firstIndex, panels[i].range.firstVertex, panels[i].instance);
        }
        for (int kind = 0; kind < kGearKinds; ++kind) {
            if (gearCasters_[kind].empty()) continue;
            bind(kind == 2 ? Layout::DepthLeaves : Layout::DepthModel);
            source(gearVertices_.handle, gearIndices_.handle);
            for (const Copies& c : gearCasters_[kind]) vkCmdDrawIndexed(f.commands, c.range.indexCount, c.count, c.range.firstIndex, c.range.firstVertex, c.first);
        }
        if (wornCount) {
            bind(Layout::DepthPerson);
            source(personVertices_.handle, personIndices_.handle);
            for (size_t i = 0; i < wornCount; ++i) if (worn[i].casts) vkCmdDrawIndexed(f.commands, worn[i].plain.indexCount, 1, worn[i].plain.firstIndex, worn[i].plain.firstVertex, worn[i].instance);
        }
    });

    if (smoky) smoke_.record(f.commands, f.descriptors, scope ? f.scopeDescriptors : VK_NULL_HANDLE);

    VkClearValue clears[3]{};
    clears[0].color = {{0, 0, 0, 1}};
    clears[1].depthStencil = {0.0f, 0};  // reversed depth: 0 is "infinitely far"
    trianglesDrawn_ = 0;
    const auto paint = [&](bool sight, bool empty, VkExtent2D area) {
        VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        pass.renderPass = sight ? scopePass_ : renderPass_;
        pass.framebuffer = sight ? scopeFramebuffer_ : framebuffers_[targetIndex];
        pass.renderArea = {{0, 0}, area};
        pass.clearValueCount = 3;
        pass.pClearValues = clears;
        vkCmdBeginRenderPass(f.commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
        frameOf(area);
        vkCmdBindDescriptorSets(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, sight ? &f.scopeDescriptors : &f.descriptors, 0, nullptr);
        if (empty) { vkCmdEndRenderPass(f.commands); return; }

        // Nearest things first, so hands and body hide the map behind them cheaply.
        source(vertices_.handle, indices_.handle);
        bind(Layout::Object);
        for (size_t i = 0; i < size_t(Shape::Count); ++i)
            if (instanceCount[i]) vkCmdDrawIndexed(f.commands, shapes_[i].indexCount, instanceCount[i], shapes_[i].firstIndex, shapes_[i].firstVertex, firstInstance[i]);
        const auto gear = [&](int kind) {
            if (gearCopies_[kind].empty()) return;
            bind(Layout(int(Layout::GearFine) + kind));
            source(gearVertices_.handle, gearIndices_.handle);
            for (const Copies& c : gearCopies_[kind]) {
                vkCmdDrawIndexed(f.commands, c.range.indexCount, c.count, c.range.firstIndex, c.range.firstVertex, c.first);
                trianglesDrawn_ += c.range.indexCount / 3 * c.count;
            }
        };
        for (GearKind k : {GearKind::Fine, GearKind::Props, GearKind::CarFine, GearKind::CarProps}) gear(int(k));
        if (wornCount) {
            bind(Layout::Person);
            source(personVertices_.handle, personIndices_.handle);
            for (size_t i = 0; i < wornCount; ++i) {
                if (!worn[i].seen) continue;
                vkCmdDrawIndexed(f.commands, worn[i].range.indexCount, 1, worn[i].range.firstIndex, worn[i].range.firstVertex, worn[i].instance);
                trianglesDrawn_ += worn[i].range.indexCount / 3;
            }
        }
        if (panelCount) {
            bind(Layout::Bent);
            vehicles();
            for (size_t i = 0; i < panelCount; ++i) {
                if (!panels[i].seen || panels[i].pane) continue;
                vkCmdDrawIndexed(f.commands, panels[i].range.indexCount, 1, panels[i].range.firstIndex, panels[i].range.firstVertex, panels[i].instance);
                trianglesDrawn_ += panels[i].range.indexCount / 3;
            }
        }

        bind(Layout::World);
        source(vertices_.handle, indices_.handle);
        std::vector<DrawRange>& visible = sight ? scoped_ : visible_;
        if (sight) findVisible(chunks_, scopeViews, objects.scope.from.position, &visible, kNearDetail * 4);
        else findVisible(chunks_, u.viewProj, head, &visible);
        for (const DrawRange& r : visible) {
            vkCmdDrawIndexed(f.commands, r.count, 1, r.first, 0, 0);
            trianglesDrawn_ += r.count / 3;
        }

        gear(int(GearKind::Leaves));  // leaves last: what is behind them is known by now

        bind(Layout::None);
        vkCmdDraw(f.commands, 3, 1, 0, 0);

        if (shadowCount) {
            bind(Layout::Shadow);
            vkCmdBindVertexBuffers(f.commands, 0, 1, &f.moving.handle, &kInstanceBytes);
            vkCmdDraw(f.commands, 4, shadowCount, 0, 0);
        }
        if (letterCount) {
            bind(Layout::Letter);
            const VkDeviceSize start = 0;
            vkCmdBindVertexBuffers(f.commands, 0, 1, &f.moving.handle, &start);
            vkCmdDraw(f.commands, 4, letterCount, 0, firstLetter);
        }
        if (!glass_.empty() && !sight) {
            bind(Layout::Glass);
            source(modelVertices_.handle, modelIndices_.handle);
            for (const Copies& c : glass_) vkCmdDrawIndexed(f.commands, c.range.indexCount, c.count, c.range.firstIndex, c.range.firstVertex, c.first);
        }
        bool windows = false;
        for (size_t i = 0; i < panelCount; ++i) {
            if (!panels[i].seen || !panels[i].pane) continue;
            if (!windows) { bind(Layout::Pane); vehicles(); windows = true; }
            vkCmdDrawIndexed(f.commands, panels[i].range.indexCount, 1, panels[i].range.firstIndex, panels[i].range.firstVertex, panels[i].instance);
        }
        if (puffCount) {  // last, because you can see through them
            bind(Layout::Puff);
            const VkDeviceSize at = kInstanceBytes + kShadowBytes;
            vkCmdBindVertexBuffers(f.commands, 0, 1, &f.moving.handle, &at);
            vkCmdDraw(f.commands, 4, puffCount, 0, 0);
        }
        vkCmdEndRenderPass(f.commands);
    };
    if (scope || !scopeReady_) paint(true, !scope, small);  // once in any case, so that there is a picture to read
    scopeReady_ = true;
    paint(false, false, area);
    VK_TRY(vkEndCommandBuffer(f.commands));

    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &f.commands;
    // Reset only now: if anything above failed, the fence is still signalled
    // and shutdown cannot hang on it.
    VK_TRY(vkResetFences(gpu_.on.device, 1, &f.fence));
    VK_TRY(vkQueueSubmit(gpu_.on.queue, 1, &submit, f.fence));
    return true;
}

void Renderer::shutdown() {
    const VkDevice d = gpu_.on.device;
    if (d == VK_NULL_HANDLE) return;
    vkDeviceWaitIdle(d);
    for (Buffer* b : {&vertices_, &indices_, &modelVertices_, &modelIndices_, &personVertices_, &personIndices_, &gearVertices_, &gearIndices_, &sceneryCopies_, &vehicleVertices_, &vehicleIndices_, &vehicleBends_}) gpu_.free(b);
    for (Frame& f : frames_) {
        vkDestroyFence(d, f.fence, nullptr);
        for (Buffer* b : {&f.uniforms, &f.moving, &f.metal, &f.bones, &f.scopeUniforms, &f.smoke, &f.scopeSmoke}) gpu_.free(b);
        f = {};
    }
    for (VkPipeline& p : pipelines_) vkDestroyPipeline(d, p, nullptr);
    smoke_.destroy(gpu_);
    for (ShadowMap* m : {&near_, &far_, &moving_}) m->destroy(gpu_);
    for (VkImageView v : skyAt_) vkDestroyImageView(d, v, nullptr);
    for (VkImageView v : aroundAt_) vkDestroyImageView(d, v, nullptr);
    for (auto& kind : gearPictures_) for (Image& i : kind) gpu_.free(&i);
    for (Image* i : {&surfaceColor_, &surfaceNormal_, &sky_, &around_, &font_}) gpu_.free(i);
    for (VkSampler s : {repeat_, skySampler_, smooth_, compare_}) vkDestroySampler(d, s, nullptr);
    vkDestroyRenderPass(d, shadowPass_, nullptr);
    vkDestroyFramebuffer(d, scopeFramebuffer_, nullptr);
    gpu_.free(&scopeImage_);
    vkDestroyRenderPass(d, scopePass_, nullptr);
    vkDestroyPipelineLayout(d, pipelineLayout_, nullptr);
    vkDestroyDescriptorPool(d, descriptorPool_, nullptr);
    vkDestroyDescriptorSetLayout(d, setLayout_, nullptr);
    vkDestroyCommandPool(d, commandPool_, nullptr);
    for (VkFramebuffer fb : framebuffers_) vkDestroyFramebuffer(d, fb, nullptr);
    for (VkImageView v : targetViews_) vkDestroyImageView(d, v, nullptr);
    gpu_.free(&msaaColor_);
    gpu_.free(&depth_);
    vkDestroyRenderPass(d, renderPass_, nullptr);
    *this = Renderer{};
}

}  // namespace vern
