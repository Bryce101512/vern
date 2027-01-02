#include "shadow_maps.h"

namespace vern {

VkFormat shadowFormat() { return VK_FORMAT_D16_UNORM; }

bool createShadowPass(const Gpu& gpu, VkRenderPass* out) {
    VkAttachmentDescription depth{};
    depth.format = shadowFormat();
    depth.samples = VK_SAMPLE_COUNT_1_BIT;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depth.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depth.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    const VkAttachmentReference to{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &to;
    VkSubpassDependency d[2]{};
    d[0].srcSubpass = VK_SUBPASS_EXTERNAL;  // the last frame may still be looking at it
    d[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;  // smoke is lit by looking into it too
    d[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    d[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    d[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    d[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    d[1].srcStageMask = d[0].dstStageMask;
    d[1].dstStageMask = d[0].srcStageMask;
    d[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    d[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = 1;
    info.pAttachments = &depth;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 2;
    info.pDependencies = d;
    VK_TRY(vkCreateRenderPass(gpu.on.device, &info, nullptr, out));
    return true;
}

bool createShadowSampler(const Gpu& gpu, VkSampler* out) {
    const bool smooth = gpu.can(shadowFormat(), VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
    VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    s.magFilter = s.minFilter = smooth ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    s.compareEnable = VK_TRUE;
    s.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VK_TRY(vkCreateSampler(gpu.on.device, &s, nullptr, out));
    return true;
}

bool ShadowMap::create(const Gpu& gpu, VkRenderPass pass, uint32_t pixels, float halfMetres, float towardSun, float awayFromSun) {
    size = pixels;
    half = halfMetres;
    ahead = towardSun;
    behind = awayFromSun;
    ImageShape shape;
    shape.format = shadowFormat();
    shape.size = {pixels, pixels};
    shape.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    shape.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    shape.view = VK_IMAGE_VIEW_TYPE_2D;
    if (!gpu.image(shape, &image)) return false;
    VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    info.renderPass = pass;
    info.attachmentCount = 1;
    info.pAttachments = &image.view;
    info.width = info.height = pixels;
    info.layers = 1;
    VK_TRY(vkCreateFramebuffer(gpu.on.device, &info, nullptr, &frame));
    return true;
}

void ShadowMap::destroy(const Gpu& gpu) {
    vkDestroyFramebuffer(gpu.on.device, frame, nullptr);
    gpu.free(&image);
    *this = {};
}

void ShadowMap::aim(Vec3 place, Vec3 sun) {
    const Vec3 right = normalize(cross(std::fabs(sun.y) < 0.95f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, sun)), up = cross(sun, right);
    const float pixel = 2 * half / float(size);
    const auto whole = [&](float v) { return std::floor(v / pixel) * pixel; };
    const float x = whole(dot(place, right)), y = whole(dot(place, up)), z = std::floor(dot(place, sun));
    middle = right * x + up * y + sun * z;
    const float far = 1 / (ahead + behind), k = 1 / half;
    const Vec3 across = right * k, down = up * -k, away = sun * -far;
    Mat4 m;
    const Vec3 row[3] = {across, down, away};
    const float shift[3] = {-x * k, y * k, (z + ahead) * far};
    for (int r = 0; r < 3; ++r) { m.m[r] = row[r].x; m.m[4 + r] = row[r].y; m.m[8 + r] = row[r].z; m.m[12 + r] = shift[r]; }
    m.m[3] = m.m[7] = m.m[11] = 0;
    m.m[15] = 1;
    view = m;
}

void ShadowMap::rows(float out[3][4]) const {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c) out[r][c] = view.m[c * 4 + r] * (r < 2 ? 0.5f : 1.0f) + (c == 3 && r < 2 ? 0.5f : 0.0f);
}

}  // namespace vern
