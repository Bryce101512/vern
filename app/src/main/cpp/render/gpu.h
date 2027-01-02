// Small helpers around Vulkan: memory, buffers, pictures, and one-off work.
#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>

#include "../core/log.h"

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

struct GraphicsDevice {
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkQueue queue = VK_NULL_HANDLE;
    bool anisotropy = false;  // pictures can stay sharp when seen at a slant
};

struct ShaderCode {
    const uint32_t* words = nullptr;
    size_t sizeBytes = 0;
};

struct Buffer {
    VkBuffer handle = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
};

struct Image {
    VkImage handle = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

struct ImageShape {
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent2D size{};
    uint32_t layers = 1, levels = 1;
    uint32_t depth = 1;     // more for a block that is as deep as it is wide
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkImageUsageFlags usage = 0;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageViewType view = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    bool cubes = false;     // every six layers can be seen as a cube
    bool onlyOnChip = false;  // never leaves the GPU's tile memory
};

class Gpu {
public:
    GraphicsDevice on;

    void start(const GraphicsDevice& gpu) {
        on = gpu;
        vkGetPhysicalDeviceMemoryProperties(on.physicalDevice, &memory_);
    }
    bool buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, Buffer* out) const;
    // Written by the processor every frame.
    bool shared(VkDeviceSize size, VkBufferUsageFlags usage, Buffer* out, void** mapped) const;
    bool image(const ImageShape& shape, Image* out) const;
    bool view(VkImage image, const ImageShape& shape, uint32_t firstLayer, uint32_t layers, VkImageViewType type, VkImageView* out) const;
    void free(Buffer* b) const;
    void free(Image* i) const;
    // Records something, runs it, and waits until it is done.
    bool once(VkCommandBuffer commands, const std::function<bool(VkCommandBuffer)>& record) const;
    bool can(VkFormat format, VkFormatFeatureFlags what) const;

private:
    bool memoryFor(uint32_t typeBits, VkMemoryPropertyFlags wanted, uint32_t* index) const;
    VkPhysicalDeviceMemoryProperties memory_{};
};

}  // namespace vern
