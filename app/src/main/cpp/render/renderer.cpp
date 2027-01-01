#include "renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "../core/log.h"
#include "shapes.h"

// Logs the failing call and returns false from the enclosing function.
#define VK_TRY(call)                                                        \
    do {                                                                    \
        const VkResult vkTryResult = (call);                                \
        if (vkTryResult != VK_SUCCESS) {                                    \
            VLOGE("Vulkan error %d at %s:%d: %s", int(vkTryResult), __FILE__, __LINE__, #call); \
            return false;                                                   \
        }                                                                   \
    } while (0)

namespace vern {
namespace {

// Mirrors shaders/frame.glsl (std140).
struct FrameUniforms {
    Mat4 viewProj[2];
    Mat4 skyRay[2];
    float eye[2][4];
    float sunAndTime[4];
    float mood[4];
    float smoke[4];
};
static_assert(sizeof(FrameUniforms) == 64 * 4 + 16 * 5);

constexpr uint32_t kBothEyes = 0b11;

constexpr size_t kCarInstances = DrawList::kMaxCars * kCarParts;
constexpr VkDeviceSize kInstanceBytes = (DrawList::kMaxInstances + kCarInstances) * sizeof(Instance);
constexpr VkDeviceSize kCarBytes = DrawList::kMaxCars * DrawList::kCarVertices * sizeof(Vertex);
constexpr VkDeviceSize kShadowBytes = DrawList::kMaxShadows * sizeof(ContactShadow);
constexpr VkDeviceSize kPuffBytes = DrawList::kMaxPuffs * sizeof(Puff);

}  // namespace

// ------------------------------------------------------------------ memory

bool Renderer::findMemory(uint32_t typeBits, VkMemoryPropertyFlags wanted, uint32_t* index) const {
    for (uint32_t i = 0; i < memory_.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && (memory_.memoryTypes[i].propertyFlags & wanted) == wanted) {
            *index = i;
            return true;
        }
    }
    return false;
}

bool Renderer::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, Buffer* out) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VK_TRY(vkCreateBuffer(gpu_.device, &info, nullptr, &out->handle));

    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(gpu_.device, out->handle, &need);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = need.size;
    if (!findMemory(need.memoryTypeBits, props, &alloc.memoryTypeIndex)) {
        VLOGE("No suitable memory type for a buffer");
        return false;
    }
    VK_TRY(vkAllocateMemory(gpu_.device, &alloc, nullptr, &out->memory));
    VK_TRY(vkBindBufferMemory(gpu_.device, out->handle, out->memory, 0));
    return true;
}

void Renderer::destroyBuffer(Buffer* b) {
    vkDestroyBuffer(gpu_.device, b->handle, nullptr);
    vkFreeMemory(gpu_.device, b->memory, nullptr);
    *b = {};
}

// MSAA colour and depth live only in the GPU's on-chip tile memory: they are
// created "transient" and never written out to RAM, which saves bandwidth.
bool Renderer::createAttachment(VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect, Image* out) {
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {size_.width, size_.height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 2;
    info.samples = kSamples;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_TRY(vkCreateImage(gpu_.device, &info, nullptr, &out->handle));

    VkMemoryRequirements need;
    vkGetImageMemoryRequirements(gpu_.device, out->handle, &need);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = need.size;
    if (!findMemory(need.memoryTypeBits, VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT, &alloc.memoryTypeIndex) &&
        !findMemory(need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &alloc.memoryTypeIndex)) {
        VLOGE("No suitable memory type for an attachment");
        return false;
    }
    VK_TRY(vkAllocateMemory(gpu_.device, &alloc, nullptr, &out->memory));
    VK_TRY(vkBindImageMemory(gpu_.device, out->handle, out->memory, 0));

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = out->handle;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    view.format = format;
    view.subresourceRange = {aspect, 0, 1, 0, 2};
    VK_TRY(vkCreateImageView(gpu_.device, &view, nullptr, &out->view));
    return true;
}

void Renderer::destroyImage(Image* i) {
    vkDestroyImageView(gpu_.device, i->view, nullptr);
    vkDestroyImage(gpu_.device, i->handle, nullptr);
    vkFreeMemory(gpu_.device, i->memory, nullptr);
    *i = {};
}

// -------------------------------------------------------------- render pass

bool Renderer::createRenderPass(VkFormat colorFormat) {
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
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.dstStageMask = dependency.srcStageMask;
    dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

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
    info.dependencyCount = 1;
    info.pDependencies = &dependency;
    VK_TRY(vkCreateRenderPass(gpu_.device, &info, nullptr, &renderPass_));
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
        VK_TRY(vkCreateImageView(gpu_.device, &view, nullptr, &targetViews_[i]));

        const VkImageView views[3] = {msaaColor_.view, depth_.view, targetViews_[i]};
        VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        info.renderPass = renderPass_;
        info.attachmentCount = 3;
        info.pAttachments = views;
        info.width = size_.width;
        info.height = size_.height;
        info.layers = 1;  // must be 1 with multiview; the view mask picks the layers
        VK_TRY(vkCreateFramebuffer(gpu_.device, &info, nullptr, &framebuffers_[i]));
    }
    return true;
}

// ------------------------------------------------------- per-frame resources

bool Renderer::createFrames() {
    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = gpu_.queueFamily;
    VK_TRY(vkCreateCommandPool(gpu_.device, &pool, nullptr, &commandPool_));

    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = 1;
    layout.pBindings = &binding;
    VK_TRY(vkCreateDescriptorSetLayout(gpu_.device, &layout, nullptr, &setLayout_));

    const VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFramesInFlight};
    VkDescriptorPoolCreateInfo descPool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    descPool.maxSets = kFramesInFlight;
    descPool.poolSizeCount = 1;
    descPool.pPoolSizes = &poolSize;
    VK_TRY(vkCreateDescriptorPool(gpu_.device, &descPool, nullptr, &descriptorPool_));

    for (Frame& f : frames_) {
        VkCommandBufferAllocateInfo cmd{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cmd.commandPool = commandPool_;
        cmd.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmd.commandBufferCount = 1;
        VK_TRY(vkAllocateCommandBuffers(gpu_.device, &cmd, &f.commands));

        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;  // so the first wait returns at once
        VK_TRY(vkCreateFence(gpu_.device, &fence, nullptr, &f.fence));

        if (!createBuffer(sizeof(FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &f.uniforms))
            return false;
        VK_TRY(vkMapMemory(gpu_.device, f.uniforms.memory, 0, VK_WHOLE_SIZE, 0, &f.mapped));

        if (!createBuffer(kInstanceBytes + kShadowBytes + kPuffBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &f.moving))
            return false;
        VK_TRY(vkMapMemory(gpu_.device, f.moving.memory, 0, VK_WHOLE_SIZE, 0, &f.movingMapped));
        if (!createBuffer(kCarBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &f.cars))
            return false;
        VK_TRY(vkMapMemory(gpu_.device, f.cars.memory, 0, VK_WHOLE_SIZE, 0, &f.carsMapped));

        VkDescriptorSetAllocateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        set.descriptorPool = descriptorPool_;
        set.descriptorSetCount = 1;
        set.pSetLayouts = &setLayout_;
        VK_TRY(vkAllocateDescriptorSets(gpu_.device, &set, &f.descriptors));

        const VkDescriptorBufferInfo bufferInfo{f.uniforms.handle, 0, sizeof(FrameUniforms)};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = f.descriptors;
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(gpu_.device, 1, &write, 0, nullptr);
    }
    return true;
}

// ---------------------------------------------------------------- pipelines

bool Renderer::createPipelines(const ShaderSet& shaders) {
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &setLayout_;
    VK_TRY(vkCreatePipelineLayout(gpu_.device, &layout, nullptr, &pipelineLayout_));
    return createPipeline(shaders.worldVert, shaders.worldFrag, Layout::World, &worldPipeline_) &&
           createPipeline(shaders.skyVert, shaders.skyFrag, Layout::None, &skyPipeline_) &&
           createPipeline(shaders.objectVert, shaders.objectFrag, Layout::Object, &objectPipeline_) &&
           createPipeline(shaders.objectVert, shaders.objectFrag, Layout::Car, &carPipeline_) &&
           createPipeline(shaders.modelVert, shaders.modelFrag, Layout::Model, &modelPipeline_) &&
           createPipeline(shaders.shadowVert, shaders.shadowFrag, Layout::Shadow, &shadowPipeline_) &&
           createPipeline(shaders.puffVert, shaders.puffFrag, Layout::Puff, &puffPipeline_);
}

bool Renderer::createPipeline(const ShaderCode& vert, const ShaderCode& frag, Layout layout, VkPipeline* out) {
    VkShaderModule modules[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    const ShaderCode* code[2] = {&vert, &frag};
    for (int i = 0; i < 2; ++i) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = code[i]->sizeBytes;
        info.pCode = code[i]->words;
        const VkResult r = vkCreateShaderModule(gpu_.device, &info, nullptr, &modules[i]);
        if (r != VK_SUCCESS) {
            VLOGE("Shader module creation failed: %d", int(r));
            vkDestroyShaderModule(gpu_.device, modules[0], nullptr);
            return false;
        }
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i) {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i == 0 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[i].module = modules[i];
        stages[i].pName = "main";
    }

    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attributes;
    const auto field = [&](uint32_t binding, VkFormat format, size_t offset) {
        attributes.push_back({uint32_t(attributes.size()), binding, format, uint32_t(offset)});
    };
    const bool mesh = layout == Layout::Object || layout == Layout::Car;
    if (layout == Layout::World || mesh) {
        bindings.push_back({0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX});
        field(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position));
        field(0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(Vertex, normal));
    }
    if (layout == Layout::Model) {
        bindings.push_back({0, sizeof(ModelVertex), VK_VERTEX_INPUT_RATE_VERTEX});
        field(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(ModelVertex, position));
        field(0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(ModelVertex, normal));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(ModelVertex, color));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(ModelVertex, surface));
    }
    if (layout == Layout::World) {
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, surface));
    } else if (mesh || layout == Layout::Model) {
        bindings.push_back({1, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE});
        for (size_t row = 0; row < 3; ++row) field(1, VK_FORMAT_R32G32B32A32_SFLOAT, row * 4 * sizeof(float));
        field(1, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, color));
        field(1, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, surface));
    } else if (layout == Layout::Shadow) {
        bindings.push_back({0, sizeof(ContactShadow), VK_VERTEX_INPUT_RATE_INSTANCE});
        field(0, VK_FORMAT_R32G32B32A32_SFLOAT, 0);
        field(0, VK_FORMAT_R32G32B32A32_SFLOAT, 4 * sizeof(float));
    } else if (layout == Layout::Puff) {
        bindings.push_back({0, sizeof(Puff), VK_VERTEX_INPUT_RATE_INSTANCE});
        field(0, VK_FORMAT_R32G32B32A32_SFLOAT, 0);
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Puff, color));
        field(0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Puff, shape));
    }
    VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertexInput.vertexBindingDescriptionCount = uint32_t(bindings.size());
    vertexInput.pVertexBindingDescriptions = bindings.data();
    vertexInput.vertexAttributeDescriptionCount = uint32_t(attributes.size());
    vertexInput.pVertexAttributeDescriptions = attributes.data();
    const bool solid = layout == Layout::World || layout == Layout::Model || mesh;

    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = layout == Layout::Shadow || layout == Layout::Puff ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = solid && layout != Layout::Car ? VkCullModeFlags(VK_CULL_MODE_BACK_BIT) : VkCullModeFlags(VK_CULL_MODE_NONE);
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = kSamples;

    // Reversed depth: nearer is GREATER. The sky sits at exactly 0 and is drawn
    // last, so it only shades pixels that nothing else covered.
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = solid ? VK_TRUE : VK_FALSE;
    depth.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;

    VkPipelineColorBlendAttachmentState blendAttachment{};
    if (layout == Layout::Shadow || layout == Layout::Puff) {
        blendAttachment.blendEnable = VK_TRUE;
        blendAttachment.srcColorBlendFactor = layout == Layout::Puff ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA;
        blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
        blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1;
    blend.pAttachments = &blendAttachment;

    // Viewport and scissor are set per frame, ready for dynamic resolution.
    const VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;

    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = 2;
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
    info.renderPass = renderPass_;
    const VkResult result = vkCreateGraphicsPipelines(gpu_.device, VK_NULL_HANDLE, 1, &info, nullptr, out);
    for (VkShaderModule m : modules) vkDestroyShaderModule(gpu_.device, m, nullptr);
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
    const CarModel* models[3] = {&jeepModel(), &sedanModel(), &heliModel()};
    for (size_t i = 0; i < 3; ++i) {
        if (models[i]->skin.size() > DrawList::kCarVertices) { VLOGE("Car %zu has too many vertices", i); return false; }
        carFirstIndex_[i] = indexCount_ + uint32_t(shapes.indices.size());
        shapes.indices.insert(shapes.indices.end(), models[i]->triangles.begin(), models[i]->triangles.end());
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
    if (!loadModels(&models_)) { VLOGE("The detailed models do not belong to this version"); return false; }
    return upload(models_.vertices, models_.vertexCount * sizeof(ModelVertex), models_.indices, models_.indexCount * sizeof(uint32_t), &modelVertices_, &modelIndices_);
}

// Into the GPU's own memory, by way of a buffer that both can reach.
bool Renderer::upload(const void* vertices, VkDeviceSize vertexBytes, const void* indices, VkDeviceSize indexBytes, Buffer* vertexBuffer, Buffer* indexBuffer) {
    if (!createBuffer(vertexBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, vertexBuffer) ||
        !createBuffer(indexBytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, indexBuffer))
        return false;

    Buffer staging;
    const auto copy = [&]() -> bool {
        if (!createBuffer(vertexBytes + indexBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &staging))
            return false;
        void* mapped = nullptr;
        VK_TRY(vkMapMemory(gpu_.device, staging.memory, 0, VK_WHOLE_SIZE, 0, &mapped));
        std::memcpy(mapped, vertices, size_t(vertexBytes));
        std::memcpy(static_cast<char*>(mapped) + vertexBytes, indices, size_t(indexBytes));
        vkUnmapMemory(gpu_.device, staging.memory);

        // Borrow the first frame's command buffer; nothing is in flight yet.
        const VkCommandBuffer cmd = frames_[0].commands;
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_TRY(vkBeginCommandBuffer(cmd, &begin));
        const VkBufferCopy vertexCopy{0, 0, vertexBytes};
        const VkBufferCopy indexCopy{vertexBytes, 0, indexBytes};
        vkCmdCopyBuffer(cmd, staging.handle, vertexBuffer->handle, 1, &vertexCopy);
        vkCmdCopyBuffer(cmd, staging.handle, indexBuffer->handle, 1, &indexCopy);
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0,
                             1, &barrier, 0, nullptr, 0, nullptr);
        VK_TRY(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        VK_TRY(vkQueueSubmit(gpu_.queue, 1, &submit, VK_NULL_HANDLE));
        VK_TRY(vkQueueWaitIdle(gpu_.queue));
        return true;
    };
    const bool ok = copy();
    destroyBuffer(&staging);
    return ok;
}

// --------------------------------------------------------------- public API

bool Renderer::init(const GraphicsDevice& gpu, VkFormat colorFormat, VkExtent2D size,
                    const std::vector<VkImage>& targets, const ShaderSet& shaders, const SceneMesh& scene) {
    gpu_ = gpu;
    size_ = size;
    vkGetPhysicalDeviceMemoryProperties(gpu_.physicalDevice, &memory_);
    const bool ok =
        createAttachment(colorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, &msaaColor_) &&
        createAttachment(kDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, &depth_) &&
        createRenderPass(colorFormat) && createFramebuffers(colorFormat, targets) && createFrames() &&
        createPipelines(shaders) && uploadScene(scene) && uploadModels();
    if (ok) VLOGI("Renderer ready: %ux%u per eye, 4x MSAA, %u triangles", size.width, size.height, indexCount_ / 3);
    return ok;
}

bool Renderer::render(uint32_t targetIndex, const EyeView eyes[2], float timeSeconds, const DrawList& objects, VkExtent2D area) {
    if (!area.width || !area.height) area = size_;
    Frame& f = frames_[frameIndex_];
    frameIndex_ = (frameIndex_ + 1) % kFramesInFlight;
    VK_TRY(vkWaitForFences(gpu_.device, 1, &f.fence, VK_TRUE, UINT64_MAX));

    FrameUniforms u;
    for (int e = 0; e < 2; ++e) {
        const EyeView& eye = eyes[e];
        u.viewProj[e] = projectionFromFov(eye.fov, kNearPlane) * viewFromPose(eye.position, eye.orientation);
        u.skyRay[e] = skyRayMatrix(eye.orientation, eye.fov);
        u.eye[e][0] = eye.position.x; u.eye[e][1] = eye.position.y; u.eye[e][2] = eye.position.z; u.eye[e][3] = 1;
    }
    const Vec3 sun = sunDirection();
    u.sunAndTime[0] = sun.x; u.sunAndTime[1] = sun.y; u.sunAndTime[2] = sun.z; u.sunAndTime[3] = timeSeconds;
    u.mood[0] = objects.hurt; u.mood[1] = objects.dark; u.mood[2] = 1.0f / float(area.width); u.mood[3] = 1.0f / float(area.height);
    u.smoke[0] = u.smoke[1] = 0.55f; u.smoke[2] = 0.56f; u.smoke[3] = objects.smoke * 0.85f;
    std::memcpy(f.mapped, &u, sizeof(u));

    uint32_t firstInstance[size_t(Shape::Count)], instanceCount[size_t(Shape::Count)], used = 0;
    Instance* instances = static_cast<Instance*>(f.movingMapped);
    for (size_t i = 0; i < size_t(Shape::Count); ++i) {
        const std::vector<Instance>& list = objects.shapes[i];
        firstInstance[i] = used;
        instanceCount[i] = uint32_t(std::min(list.size(), DrawList::kMaxInstances - used));
        if (instanceCount[i]) std::memcpy(instances + used, list.data(), instanceCount[i] * sizeof(Instance));
        used += instanceCount[i];
    }
    // Detailed models: only the copies that either eye can see.
    struct Copies { ModelRange range; uint32_t first, count; };
    Copies copies[kModels * kLods];
    size_t copyCount = 0;
    for (int m = 0; m < kModels; ++m)
        for (int lod = 0; lod < kLods; ++lod) {
            const uint32_t first = used;
            for (const Instance& i : objects.models[m][lod]) {
                if (used >= DrawList::kMaxInstances) break;
                const Vec3 c = kModelCentre[m], at{i.rows[0][0] * c.x + i.rows[0][1] * c.y + i.rows[0][2] * c.z + i.rows[0][3],
                                                   i.rows[1][0] * c.x + i.rows[1][1] * c.y + i.rows[1][2] * c.z + i.rows[1][3],
                                                   i.rows[2][0] * c.x + i.rows[2][1] * c.y + i.rows[2][2] * c.z + i.rows[2][3]};
                const Vec3 reach{kModelRadius[m], kModelRadius[m], kModelRadius[m]};
                if (!boxInView(u.viewProj[0], at - reach, at + reach) && !boxInView(u.viewProj[1], at - reach, at + reach)) continue;
                instances[used++] = i;
            }
            if (used > first && models_.range[m][lod].indexCount) copies[copyCount++] = {models_.range[m][lod], first, used - first};
        }
    // Bodywork is copied only when its shape has changed since this frame slot last saw it.
    struct Panel { uint32_t first, count, instance; int32_t vertices; };
    Panel panels[kCarInstances];
    size_t panelCount = 0;
    for (const CarDraw& car : objects.cars) {
        if (car.slot >= DrawList::kMaxCars || !car.vertices || car.vertices->size() > DrawList::kCarVertices) continue;
        const float far = car.model == 2 ? 6.5f : 2.5f;
        const Vec3 reach{far, far, far};
        if (!boxInView(u.viewProj[0], car.pose.position - reach, car.pose.position + reach) &&
            !boxInView(u.viewProj[1], car.pose.position - reach, car.pose.position + reach)) continue;
        if (f.carVersion[car.slot] != car.version) {
            f.carVersion[car.slot] = car.version;
            std::memcpy(static_cast<Vertex*>(f.carsMapped) + car.slot * DrawList::kCarVertices, car.vertices->data(), car.vertices->size() * sizeof(Vertex));
        }
        const CarModel& model = car.model == 2 ? heliModel() : car.model ? sedanModel() : jeepModel();
        const Vec3 x = rotate(car.pose.rotation, {1, 0, 0}), y = rotate(car.pose.rotation, {0, 1, 0}), z = rotate(car.pose.rotation, {0, 0, 1}), at = car.pose.position;
        const auto byte = [](float v) { return uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f); };
        for (size_t p = 0; p < kCarParts && panelCount < kCarInstances; ++p) {
            if (car.hidden[p] || !model.parts[p].count) continue;
            const Paint& paint = car.paints[p];
            const uint32_t slot = uint32_t(DrawList::kMaxInstances + panelCount);
            instances[slot] = {{{x.x, y.x, z.x, at.x}, {x.y, y.y, z.y, at.y}, {x.z, y.z, z.z, at.z}},
                               {byte(paint.r), byte(paint.g), byte(paint.b), 255},
                               {byte(car.sun), byte(car.ambient), uint8_t(paint.material), 255}};
            panels[panelCount++] = {carFirstIndex_[car.model] + model.parts[p].first, model.parts[p].count, slot, int32_t(car.slot * DrawList::kCarVertices)};
        }
    }
    const uint32_t shadowCount = uint32_t(std::min(objects.shadows.size(), DrawList::kMaxShadows));
    if (shadowCount) std::memcpy(static_cast<char*>(f.movingMapped) + kInstanceBytes, objects.shadows.data(), shadowCount * sizeof(ContactShadow));
    const uint32_t puffCount = uint32_t(std::min(objects.puffs.size(), DrawList::kMaxPuffs));
    if (puffCount) std::memcpy(static_cast<char*>(f.movingMapped) + kInstanceBytes + kShadowBytes, objects.puffs.data(), puffCount * sizeof(Puff));

    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(f.commands, &begin));

    VkClearValue clears[3]{};
    clears[0].color = {{0, 0, 0, 1}};
    clears[1].depthStencil = {0.0f, 0};  // reversed depth: 0 is "infinitely far"
    VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    pass.renderPass = renderPass_;
    pass.framebuffer = framebuffers_[targetIndex];
    pass.renderArea = {{0, 0}, area};
    pass.clearValueCount = 3;
    pass.pClearValues = clears;
    vkCmdBeginRenderPass(f.commands, &pass, VK_SUBPASS_CONTENTS_INLINE);

    const VkViewport viewport{0, 0, float(area.width), float(area.height), 0, 1};
    const VkRect2D scissor{{0, 0}, area};
    vkCmdSetViewport(f.commands, 0, 1, &viewport);
    vkCmdSetScissor(f.commands, 0, 1, &scissor);
    vkCmdBindDescriptorSets(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, &f.descriptors, 0, nullptr);

    const VkBuffer buffers[2] = {vertices_.handle, f.moving.handle};
    const VkDeviceSize offsets[2] = {0, 0};
    vkCmdBindVertexBuffers(f.commands, 0, 2, buffers, offsets);
    vkCmdBindIndexBuffer(f.commands, indices_.handle, 0, VK_INDEX_TYPE_UINT32);

    // Nearest things first, so hands and body hide the map behind them cheaply.
    vkCmdBindPipeline(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, objectPipeline_);
    for (size_t i = 0; i < size_t(Shape::Count); ++i) {
        if (instanceCount[i])
            vkCmdDrawIndexed(f.commands, shapes_[i].indexCount, instanceCount[i], shapes_[i].firstIndex,
                             shapes_[i].firstVertex, firstInstance[i]);
    }

    trianglesDrawn_ = 0;
    if (copyCount) {
        vkCmdBindPipeline(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, modelPipeline_);
        vkCmdBindVertexBuffers(f.commands, 0, 1, &modelVertices_.handle, offsets);
        vkCmdBindIndexBuffer(f.commands, modelIndices_.handle, 0, VK_INDEX_TYPE_UINT32);
        for (size_t i = 0; i < copyCount; ++i) {
            vkCmdDrawIndexed(f.commands, copies[i].range.indexCount, copies[i].count, copies[i].range.firstIndex, copies[i].range.firstVertex, copies[i].first);
            trianglesDrawn_ += copies[i].range.indexCount / 3 * copies[i].count;
        }
        vkCmdBindVertexBuffers(f.commands, 0, 1, &vertices_.handle, offsets);
        vkCmdBindIndexBuffer(f.commands, indices_.handle, 0, VK_INDEX_TYPE_UINT32);
    }

    if (panelCount) {
        vkCmdBindPipeline(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, carPipeline_);
        vkCmdBindVertexBuffers(f.commands, 0, 1, &f.cars.handle, offsets);
        for (size_t i = 0; i < panelCount; ++i) vkCmdDrawIndexed(f.commands, panels[i].count, 1, panels[i].first, panels[i].vertices, panels[i].instance);
        vkCmdBindVertexBuffers(f.commands, 0, 1, &vertices_.handle, offsets);
    }

    vkCmdBindPipeline(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, worldPipeline_);
    findVisible(chunks_, u.viewProj, (eyes[0].position + eyes[1].position) * 0.5f, &visible_);
    for (const DrawRange& r : visible_) {
        vkCmdDrawIndexed(f.commands, r.count, 1, r.first, 0, 0);
        trianglesDrawn_ += r.count / 3;
    }

    vkCmdBindPipeline(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline_);
    vkCmdDraw(f.commands, 3, 1, 0, 0);

    if (shadowCount) {
        vkCmdBindPipeline(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline_);
        vkCmdBindVertexBuffers(f.commands, 0, 1, &f.moving.handle, &kInstanceBytes);
        vkCmdDraw(f.commands, 4, shadowCount, 0, 0);
    }
    if (puffCount) {  // last, because you can see through them
        vkCmdBindPipeline(f.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, puffPipeline_);
        const VkDeviceSize at = kInstanceBytes + kShadowBytes;
        vkCmdBindVertexBuffers(f.commands, 0, 1, &f.moving.handle, &at);
        vkCmdDraw(f.commands, 4, puffCount, 0, 0);
    }

    vkCmdEndRenderPass(f.commands);
    VK_TRY(vkEndCommandBuffer(f.commands));

    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &f.commands;
    // Reset only now: if anything above failed, the fence is still signalled
    // and shutdown cannot hang on it.
    VK_TRY(vkResetFences(gpu_.device, 1, &f.fence));
    VK_TRY(vkQueueSubmit(gpu_.queue, 1, &submit, f.fence));
    return true;
}

void Renderer::shutdown() {
    const VkDevice d = gpu_.device;
    if (d == VK_NULL_HANDLE) return;
    vkDeviceWaitIdle(d);
    destroyBuffer(&vertices_);
    destroyBuffer(&indices_);
    destroyBuffer(&modelVertices_);
    destroyBuffer(&modelIndices_);
    for (Frame& f : frames_) {
        vkDestroyFence(d, f.fence, nullptr);
        destroyBuffer(&f.uniforms);
        destroyBuffer(&f.moving);
        destroyBuffer(&f.cars);
        f = {};
    }
    vkDestroyPipeline(d, worldPipeline_, nullptr);
    vkDestroyPipeline(d, skyPipeline_, nullptr);
    vkDestroyPipeline(d, objectPipeline_, nullptr);
    vkDestroyPipeline(d, carPipeline_, nullptr);
    vkDestroyPipeline(d, modelPipeline_, nullptr);
    vkDestroyPipeline(d, shadowPipeline_, nullptr);
    vkDestroyPipeline(d, puffPipeline_, nullptr);
    vkDestroyPipelineLayout(d, pipelineLayout_, nullptr);
    vkDestroyDescriptorPool(d, descriptorPool_, nullptr);
    vkDestroyDescriptorSetLayout(d, setLayout_, nullptr);
    vkDestroyCommandPool(d, commandPool_, nullptr);
    for (VkFramebuffer fb : framebuffers_) vkDestroyFramebuffer(d, fb, nullptr);
    for (VkImageView v : targetViews_) vkDestroyImageView(d, v, nullptr);
    destroyImage(&msaaColor_);
    destroyImage(&depth_);
    vkDestroyRenderPass(d, renderPass_, nullptr);
    *this = Renderer{};
}

}  // namespace vern
