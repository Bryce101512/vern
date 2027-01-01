// Owns the OpenXR session: talks to the headset, tracks the head, and drives
// the renderer once per displayed frame.
#pragma once

#include <jni.h>
#include <vulkan/vulkan.h>

#ifndef XR_USE_PLATFORM_ANDROID
#define XR_USE_PLATFORM_ANDROID
#endif
#ifndef XR_USE_GRAPHICS_API_VULKAN
#define XR_USE_GRAPHICS_API_VULKAN
#endif
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <vector>

#include "../render/renderer.h"

namespace vern {

class XrApp {
public:
    bool init(JavaVM* vm, jobject activity);
    void pollEvents();
    bool renderFrame();     // call only while sessionRunning(); false = fatal error
    void shutdown();        // safe after a failed init()

    bool sessionRunning() const { return sessionRunning_; }
    bool shouldQuit() const { return quit_; }

private:
    bool createInstance(JavaVM* vm, jobject activity);
    bool createVulkanDevice();
    bool createSession();
    bool createSwapchain();
    void chooseRefreshRate();
    void onSessionState(XrSessionState state);
    void countFrame(XrTime displayTime);
    bool hasExtension(const char* name) const;
    template <typename Fn>
    bool loadFunction(const char* name, Fn* fn) const;

    std::vector<XrExtensionProperties> available_;
    XrInstance instance_ = XR_NULL_HANDLE;
    XrSystemId system_ = XR_NULL_SYSTEM_ID;
    XrSession session_ = XR_NULL_HANDLE;
    XrSpace worldSpace_ = XR_NULL_HANDLE;
    bool floorIsOrigin_ = false;
    XrSwapchain swapchain_ = XR_NULL_HANDLE;
    XrExtent2Di eyeSize_{};
    int64_t colorFormat_ = 0;
    std::vector<XrSwapchainImageVulkanKHR> images_;

    VkInstance vkInstance_ = VK_NULL_HANDLE;
    GraphicsDevice gpu_;
    Renderer renderer_;

    bool hasRefreshRate_ = false;
    bool hasPerfSettings_ = false;
    bool sessionRunning_ = false;
    bool quit_ = false;

    XrTime firstTime_ = 0;
    XrTime statsStart_ = 0;
    int statsFrames_ = 0;
};

}  // namespace vern
