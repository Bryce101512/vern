// Owns the OpenXR session: talks to the headset, tracks the head, and drives
// the renderer once per displayed frame.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../audio/device.h"
#include "../game/game.h"
#include "../net/net_client.h"
#include "../render/renderer.h"
#include "../render/resolution.h"
#include "xr_common.h"
#include "xr_input.h"

namespace vern {

class XrApp {
public:
    // `folder` is private storage for remembering settings.
    bool init(JavaVM* vm, jobject activity, const std::string& folder);
    void pollEvents();
    bool renderFrame();     // call only while sessionRunning(); false = fatal error
    void shutdown();        // safe after a failed init()

    bool sessionRunning() const { return sessionRunning_; }
    bool shouldQuit() const { return quit_; }

private:
    bool createInstance(JavaVM* vm, jobject activity);
    bool createVulkanDevice();
    bool createSession();
    bool createSwapchain(JavaVM* vm);
    void chooseRefreshRate();
    void onSessionState(XrSessionState state);
    void lookAfterAudio(float dt);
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
    Resolution resolution_;
    XrInput input_;
    Microphone microphone_;
    std::unique_ptr<Mixer> mixer_;
    std::unique_ptr<AudioDevice> audio_;
    std::unique_ptr<NetClient> net_;
    std::unique_ptr<Game> game_;

    bool hasRefreshRate_ = false;
    bool hasPerfSettings_ = false;
    bool sessionRunning_ = false;
    bool quit_ = false;
    JavaVM* vm_ = nullptr;
    jobject activity_ = nullptr;
    std::string folder_;
    bool focused_ = false, askedForMic_ = false;
    float micCheck_ = 0;

    XrTime firstTime_ = 0;
    XrTime lastUpdate_ = 0;
    XrTime statsStart_ = 0;
    int statsFrames_ = 0;
};

}  // namespace vern
