// Vulkan renderer. Draws both eyes in a single pass (multiview) with 4x MSAA.
//
// It is handed a device and a set of 2-layer images and never talks to OpenXR,
// so it can also be run off-headset.
#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

#include "../core/math.h"
#include "draw_list.h"
#include "../world/scene.h"
#include "visible.h"

namespace vern {

struct GraphicsDevice {
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkQueue queue = VK_NULL_HANDLE;
};

struct ShaderCode {
    const uint32_t* words = nullptr;
    size_t sizeBytes = 0;
};

struct ShaderSet {
    ShaderCode worldVert, worldFrag, skyVert, skyFrag, objectVert, objectFrag, shadowVert, shadowFrag, puffVert, puffFrag, modelVert, modelFrag;
};

// The shaders compiled into the app by CMake.
ShaderSet builtinShaders();

class Renderer {
public:
    // `targets` are the headset's colour images: 2 array layers, one per eye.
    bool init(const GraphicsDevice& gpu, VkFormat colorFormat, VkExtent2D size,
              const std::vector<VkImage>& targets, const ShaderSet& shaders, const SceneMesh& scene);

    // Records and submits one stereo frame into targets[targetIndex].
    // Draws into the top left `area` of it; zero means all of it.
    bool render(uint32_t targetIndex, const EyeView eyes[2], float timeSeconds, const DrawList& objects, VkExtent2D area = {});

    uint32_t trianglesDrawn() const { return trianglesDrawn_; }  // in the last frame, per eye

    // Safe to call at any time, including after a failed init().
    void shutdown();

private:
    static constexpr uint32_t kFramesInFlight = 2;
    static constexpr VkSampleCountFlagBits kSamples = VK_SAMPLE_COUNT_4_BIT;
    static constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;
    static constexpr float kNearPlane = 0.05f;

    struct Buffer {
        VkBuffer handle = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
    };
    struct Image {
        VkImage handle = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };
    struct Frame {
        VkCommandBuffer commands = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        Buffer uniforms;
        void* mapped = nullptr;
        VkDescriptorSet descriptors = VK_NULL_HANDLE;
        Buffer moving;  // this frame's instances, then its contact shadows
        void* movingMapped = nullptr;
        Buffer cars;     // bodywork, a fixed stretch for each car
        void* carsMapped = nullptr;
        uint32_t carVersion[DrawList::kMaxCars] = {};
    };
    struct ShapeRange {
        uint32_t firstIndex = 0, indexCount = 0;
        int32_t firstVertex = 0;
    };
    enum class Layout { None, World, Object, Car, Shadow, Puff, Model };

    bool findMemory(uint32_t typeBits, VkMemoryPropertyFlags wanted, uint32_t* index) const;
    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, Buffer* out);
    void destroyBuffer(Buffer* b);
    bool createAttachment(VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect, Image* out);
    void destroyImage(Image* i);
    bool createRenderPass(VkFormat colorFormat);
    bool createFramebuffers(VkFormat colorFormat, const std::vector<VkImage>& targets);
    bool createFrames();
    bool createPipelines(const ShaderSet& shaders);
    bool createPipeline(const ShaderCode& vert, const ShaderCode& frag, Layout layout, VkPipeline* out);
    bool uploadScene(const SceneMesh& scene);
    bool uploadModels();
    bool upload(const void* vertices, VkDeviceSize vertexBytes, const void* indices, VkDeviceSize indexBytes, Buffer* vertexBuffer, Buffer* indexBuffer);

    GraphicsDevice gpu_;
    VkPhysicalDeviceMemoryProperties memory_{};
    VkExtent2D size_{};
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    Image msaaColor_, depth_;
    std::vector<VkImageView> targetViews_;
    std::vector<VkFramebuffer> framebuffers_;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline worldPipeline_ = VK_NULL_HANDLE;
    VkPipeline skyPipeline_ = VK_NULL_HANDLE;
    VkPipeline objectPipeline_ = VK_NULL_HANDLE;
    VkPipeline carPipeline_ = VK_NULL_HANDLE;  // the same, but both sides of the metal show
    uint32_t carFirstIndex_[3] = {};
    VkPipeline modelPipeline_ = VK_NULL_HANDLE;
    ModelFile models_;
    Buffer modelVertices_, modelIndices_;
    VkPipeline shadowPipeline_ = VK_NULL_HANDLE;
    VkPipeline puffPipeline_ = VK_NULL_HANDLE;
    std::vector<Chunk> chunks_;
    std::vector<DrawRange> visible_;
    uint32_t trianglesDrawn_ = 0;
    ShapeRange shapes_[size_t(Shape::Count)];
    Buffer vertices_, indices_;
    uint32_t indexCount_ = 0;
    Frame frames_[kFramesInFlight];
    uint32_t frameIndex_ = 0;
};

}  // namespace vern
