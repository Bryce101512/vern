#include "gpu.h"

namespace vern {

bool Gpu::memoryFor(uint32_t typeBits, VkMemoryPropertyFlags wanted, uint32_t* index) const {
    for (uint32_t i = 0; i < memory_.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && (memory_.memoryTypes[i].propertyFlags & wanted) == wanted) {
            *index = i;
            return true;
        }
    }
    return false;
}

bool Gpu::buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, Buffer* out) const {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VK_TRY(vkCreateBuffer(on.device, &info, nullptr, &out->handle));

    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(on.device, out->handle, &need);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = need.size;
    if (!memoryFor(need.memoryTypeBits, props, &alloc.memoryTypeIndex)) {
        VLOGE("No suitable memory type for a buffer");
        return false;
    }
    VK_TRY(vkAllocateMemory(on.device, &alloc, nullptr, &out->memory));
    VK_TRY(vkBindBufferMemory(on.device, out->handle, out->memory, 0));
    return true;
}

bool Gpu::shared(VkDeviceSize size, VkBufferUsageFlags usage, Buffer* out, void** mapped) const {
    if (!buffer(size, usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, out)) return false;
    VK_TRY(vkMapMemory(on.device, out->memory, 0, VK_WHOLE_SIZE, 0, mapped));
    return true;
}

bool Gpu::image(const ImageShape& s, Image* out) const {
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.flags = s.cubes ? VkImageCreateFlags(VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT) : 0;
    info.imageType = s.view == VK_IMAGE_VIEW_TYPE_3D ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    info.format = s.format;
    info.extent = {s.size.width, s.size.height, s.depth};
    info.mipLevels = s.levels;
    info.arrayLayers = s.layers;
    info.samples = s.samples;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = s.usage | (s.onlyOnChip ? VkImageUsageFlags(VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT) : 0);
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_TRY(vkCreateImage(on.device, &info, nullptr, &out->handle));

    VkMemoryRequirements need;
    vkGetImageMemoryRequirements(on.device, out->handle, &need);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = need.size;
    if (!(s.onlyOnChip && memoryFor(need.memoryTypeBits, VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT, &alloc.memoryTypeIndex)) &&
        !memoryFor(need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &alloc.memoryTypeIndex)) {
        VLOGE("No suitable memory type for a picture");
        return false;
    }
    VK_TRY(vkAllocateMemory(on.device, &alloc, nullptr, &out->memory));
    VK_TRY(vkBindImageMemory(on.device, out->handle, out->memory, 0));
    return view(out->handle, s, 0, s.layers, s.view, &out->view);
}

bool Gpu::view(VkImage image, const ImageShape& s, uint32_t firstLayer, uint32_t layers, VkImageViewType type, VkImageView* out) const {
    VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    info.image = image;
    info.viewType = type;
    info.format = s.format;
    info.subresourceRange = {s.aspect, 0, s.levels, firstLayer, layers};
    VK_TRY(vkCreateImageView(on.device, &info, nullptr, out));
    return true;
}

void Gpu::free(Buffer* b) const {
    vkDestroyBuffer(on.device, b->handle, nullptr);
    vkFreeMemory(on.device, b->memory, nullptr);
    *b = {};
}

void Gpu::free(Image* i) const {
    vkDestroyImageView(on.device, i->view, nullptr);
    vkDestroyImage(on.device, i->handle, nullptr);
    vkFreeMemory(on.device, i->memory, nullptr);
    *i = {};
}

bool Gpu::once(VkCommandBuffer commands, const std::function<bool(VkCommandBuffer)>& record) const {
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(commands, &begin));
    if (!record(commands)) return false;
    VK_TRY(vkEndCommandBuffer(commands));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commands;
    VK_TRY(vkQueueSubmit(on.queue, 1, &submit, VK_NULL_HANDLE));
    VK_TRY(vkQueueWaitIdle(on.queue));
    return true;
}

bool Gpu::can(VkFormat format, VkFormatFeatureFlags what) const {
    VkFormatProperties p;
    vkGetPhysicalDeviceFormatProperties(on.physicalDevice, format, &p);
    return (p.optimalTilingFeatures & what) == what;
}

}  // namespace vern
