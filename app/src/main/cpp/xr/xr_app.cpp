#include "xr_app.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

#include "../net/server_address.h"
#include "../net/tls_stream.h"
#include "../platform/mic_permission.h"

namespace vern {
namespace {

constexpr XrViewConfigurationType kStereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr float kPreferredRefreshRate = 90.0f;  // falls back to the headset's default
constexpr float kStandingEyeHeight = 1.65f;     // used only if the floor is unknown

}  // namespace

template <typename Fn>
bool XrApp::loadFunction(const char* name, Fn* fn) const {
    XR_TRY(xrGetInstanceProcAddr(instance_, name, reinterpret_cast<PFN_xrVoidFunction*>(fn)));
    return true;
}

bool XrApp::hasExtension(const char* name) const {
    for (const XrExtensionProperties& e : available_)
        if (std::strcmp(e.extensionName, name) == 0) return true;
    return false;
}

// ---------------------------------------------------------------- start-up

bool XrApp::init(JavaVM* vm, jobject activity, const std::string& folder) {
    folder_ = folder;
    vm_ = vm;
    activity_ = activity;
    return createInstance(vm, activity) && createVulkanDevice() && createSession() && createSwapchain(vm) &&
           input_.init(instance_, session_);
}

bool XrApp::createInstance(JavaVM* vm, jobject activity) {
    // On Android the loader needs the Java VM before any other OpenXR call.
    PFN_xrInitializeLoaderKHR initializeLoader = nullptr;
    XR_TRY(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR",
                                 reinterpret_cast<PFN_xrVoidFunction*>(&initializeLoader)));
    auto loaderInfo = xrStruct<XrLoaderInitInfoAndroidKHR>(XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR);
    loaderInfo.applicationVM = vm;
    loaderInfo.applicationContext = activity;
    XR_TRY(initializeLoader(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loaderInfo)));

    uint32_t count = 0;
    XR_TRY(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr));
    available_.assign(count, xrStruct<XrExtensionProperties>(XR_TYPE_EXTENSION_PROPERTIES));
    XR_TRY(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, available_.data()));

    std::vector<const char*> extensions = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
                                           XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME};
    for (const char* required : extensions) {
        if (!hasExtension(required)) {
            VLOGE("This headset does not support %s", required);
            return false;
        }
    }
    hasRefreshRate_ = hasExtension(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    hasPerfSettings_ = hasExtension(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    if (hasRefreshRate_) extensions.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    if (hasPerfSettings_) extensions.push_back(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);

    auto android = xrStruct<XrInstanceCreateInfoAndroidKHR>(XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR);
    android.applicationVM = vm;
    android.applicationActivity = activity;
    auto info = xrStruct<XrInstanceCreateInfo>(XR_TYPE_INSTANCE_CREATE_INFO);
    info.next = &android;
    std::strncpy(info.applicationInfo.applicationName, "VERN", XR_MAX_APPLICATION_NAME_SIZE - 1);
    std::strncpy(info.applicationInfo.engineName, "VERN native", XR_MAX_ENGINE_NAME_SIZE - 1);
    info.applicationInfo.applicationVersion = 1;
    info.applicationInfo.engineVersion = 1;
    info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    info.enabledExtensionCount = uint32_t(extensions.size());
    info.enabledExtensionNames = extensions.data();
    XR_TRY(xrCreateInstance(&info, &instance_));

    auto runtime = xrStruct<XrInstanceProperties>(XR_TYPE_INSTANCE_PROPERTIES);
    XR_TRY(xrGetInstanceProperties(instance_, &runtime));
    VLOGI("OpenXR runtime: %s", runtime.runtimeName);

    auto system = xrStruct<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);
    system.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XR_TRY(xrGetSystem(instance_, &system, &system_));
    return true;
}

// OpenXR creates the Vulkan instance and device for us (vulkan_enable2), so it
// can add whatever extensions the headset's compositor needs.
bool XrApp::createVulkanDevice() {
    PFN_xrGetVulkanGraphicsRequirements2KHR getRequirements = nullptr;
    PFN_xrCreateVulkanInstanceKHR createVkInstance = nullptr;
    PFN_xrGetVulkanGraphicsDevice2KHR getDevice = nullptr;
    PFN_xrCreateVulkanDeviceKHR createVkDevice = nullptr;
    if (!loadFunction("xrGetVulkanGraphicsRequirements2KHR", &getRequirements) ||
        !loadFunction("xrCreateVulkanInstanceKHR", &createVkInstance) ||
        !loadFunction("xrGetVulkanGraphicsDevice2KHR", &getDevice) ||
        !loadFunction("xrCreateVulkanDeviceKHR", &createVkDevice))
        return false;

    // The specification requires this call before the device is created.
    auto requirements = xrStruct<XrGraphicsRequirementsVulkan2KHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR);
    XR_TRY(getRequirements(instance_, system_, &requirements));

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "VERN";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instanceInfo.pApplicationInfo = &app;
    auto xrInstanceInfo = xrStruct<XrVulkanInstanceCreateInfoKHR>(XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR);
    xrInstanceInfo.systemId = system_;
    xrInstanceInfo.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
    xrInstanceInfo.vulkanCreateInfo = &instanceInfo;
    VkResult vk = VK_SUCCESS;
    XR_TRY(createVkInstance(instance_, &xrInstanceInfo, &vkInstance_, &vk));
    if (vk != VK_SUCCESS) { VLOGE("vkCreateInstance failed: %d", int(vk)); return false; }

    auto deviceGet = xrStruct<XrVulkanGraphicsDeviceGetInfoKHR>(XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR);
    deviceGet.systemId = system_;
    deviceGet.vulkanInstance = vkInstance_;
    XR_TRY(getDevice(instance_, &deviceGet, &gpu_.physicalDevice));

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu_.physicalDevice, &props);
    VLOGI("GPU: %s, Vulkan %u.%u", props.deviceName, VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion));

    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu_.physicalDevice, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu_.physicalDevice, &familyCount, families.data());
    gpu_.queueFamily = familyCount;
    for (uint32_t i = 0; i < familyCount && gpu_.queueFamily == familyCount; ++i)
        if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) gpu_.queueFamily = i;
    if (gpu_.queueFamily == familyCount) { VLOGE("No graphics queue"); return false; }

    VkPhysicalDeviceMultiviewFeatures multiview{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES};
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    features.pNext = &multiview;
    vkGetPhysicalDeviceFeatures2(gpu_.physicalDevice, &features);
    if (!multiview.multiview) { VLOGE("The GPU does not support multiview"); return false; }
    VkPhysicalDeviceFeatures used{};  // enable only what we use
    gpu_.anisotropy = features.features.samplerAnisotropy == VK_TRUE;
    used.samplerAnisotropy = features.features.samplerAnisotropy;
    used.textureCompressionASTC_LDR = features.features.textureCompressionASTC_LDR;
    multiview = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES};
    multiview.multiview = VK_TRUE;

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex = gpu_.queueFamily;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    deviceInfo.pNext = &multiview;
    deviceInfo.pEnabledFeatures = &used;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    auto xrDeviceInfo = xrStruct<XrVulkanDeviceCreateInfoKHR>(XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR);
    xrDeviceInfo.systemId = system_;
    xrDeviceInfo.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr;
    xrDeviceInfo.vulkanPhysicalDevice = gpu_.physicalDevice;
    xrDeviceInfo.vulkanCreateInfo = &deviceInfo;
    XR_TRY(createVkDevice(instance_, &xrDeviceInfo, &gpu_.device, &vk));
    if (vk != VK_SUCCESS) { VLOGE("vkCreateDevice failed: %d", int(vk)); return false; }
    vkGetDeviceQueue(gpu_.device, gpu_.queueFamily, 0, &gpu_.queue);
    return true;
}

bool XrApp::createSession() {
    auto binding = xrStruct<XrGraphicsBindingVulkan2KHR>(XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR);
    binding.instance = vkInstance_;
    binding.physicalDevice = gpu_.physicalDevice;
    binding.device = gpu_.device;
    binding.queueFamilyIndex = gpu_.queueFamily;
    binding.queueIndex = 0;
    auto info = xrStruct<XrSessionCreateInfo>(XR_TYPE_SESSION_CREATE_INFO);
    info.next = &binding;
    info.systemId = system_;
    XR_TRY(xrCreateSession(instance_, &info, &session_));

    // STAGE puts the origin on the real floor. If it is missing, use LOCAL
    // (origin at the head's starting point) and lower the world to match.
    uint32_t count = 0;
    XR_TRY(xrEnumerateReferenceSpaces(session_, 0, &count, nullptr));
    std::vector<XrReferenceSpaceType> spaces(count);
    XR_TRY(xrEnumerateReferenceSpaces(session_, count, &count, spaces.data()));
    for (XrReferenceSpaceType s : spaces) floorIsOrigin_ |= s == XR_REFERENCE_SPACE_TYPE_STAGE;

    auto space = xrStruct<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);
    space.referenceSpaceType = floorIsOrigin_ ? XR_REFERENCE_SPACE_TYPE_STAGE : XR_REFERENCE_SPACE_TYPE_LOCAL;
    space.poseInReferenceSpace.orientation.w = 1.0f;
    if (!floorIsOrigin_) space.poseInReferenceSpace.position.y = -kStandingEyeHeight;
    XR_TRY(xrCreateReferenceSpace(session_, &space, &worldSpace_));
    VLOGI("Tracking space: %s", floorIsOrigin_ ? "STAGE (real floor)" : "LOCAL (assumed eye height)");
    return true;
}

bool XrApp::createSwapchain(JavaVM* vm) {
    uint32_t count = 0;
    XR_TRY(xrEnumerateViewConfigurationViews(instance_, system_, kStereo, 0, &count, nullptr));
    std::vector<XrViewConfigurationView> views(
        count, xrStruct<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW));
    XR_TRY(xrEnumerateViewConfigurationViews(instance_, system_, kStereo, count, &count, views.data()));
    if (count != 2) { VLOGE("Expected 2 views, got %u", count); return false; }
    eyeSize_ = {int32_t(views[0].recommendedImageRectWidth), int32_t(views[0].recommendedImageRectHeight)};

    // sRGB formats only: our shaders output linear light and rely on the
    // hardware to encode it.
    XR_TRY(xrEnumerateSwapchainFormats(session_, 0, &count, nullptr));
    std::vector<int64_t> formats(count);
    XR_TRY(xrEnumerateSwapchainFormats(session_, count, &count, formats.data()));
    for (int64_t f : formats) {
        if (f == VK_FORMAT_R8G8B8A8_SRGB || f == VK_FORMAT_B8G8R8A8_SRGB) { colorFormat_ = f; break; }
    }
    if (colorFormat_ == 0) { VLOGE("No sRGB swapchain format"); return false; }

    auto info = xrStruct<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    info.format = colorFormat_;
    info.sampleCount = 1;
    info.width = uint32_t(eyeSize_.width);
    info.height = uint32_t(eyeSize_.height);
    info.faceCount = 1;
    info.arraySize = 2;  // one layer per eye
    info.mipCount = 1;
    XR_TRY(xrCreateSwapchain(session_, &info, &swapchain_));

    XR_TRY(xrEnumerateSwapchainImages(swapchain_, 0, &count, nullptr));
    images_.assign(count, xrStruct<XrSwapchainImageVulkan2KHR>(XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR));
    XR_TRY(xrEnumerateSwapchainImages(swapchain_, count, &count,
                                      reinterpret_cast<XrSwapchainImageBaseHeader*>(images_.data())));
    std::vector<VkImage> targets;
    for (const auto& image : images_) targets.push_back(image.image);

    const SceneMesh scene = buildRavenCity();
    game_ = std::make_unique<Game>();
    mixer_ = std::make_unique<Mixer>();
    audio_ = std::make_unique<AudioDevice>(mixer_.get(), &microphone_);
    game_->addSound(mixer_.get(), &microphone_);
    net_ = std::make_unique<NetClient>([vm] { return makeTlsStream(vm); }, kServerHost, kServerPort, loadRoom(folder_));
    game_->onRoomChanged = [this](uint32_t code) { saveRoom(folder_, code); };
    game_->start(scene, net_.get(), std::random_device{}());
    return renderer_.init(gpu_, VkFormat(colorFormat_), {info.width, info.height}, targets, builtinShaders(), scene);
}

void XrApp::chooseRefreshRate() {
    if (hasRefreshRate_) {
        PFN_xrEnumerateDisplayRefreshRatesFB enumerate = nullptr;
        PFN_xrRequestDisplayRefreshRateFB request = nullptr;
        uint32_t count = 0;
        if (loadFunction("xrEnumerateDisplayRefreshRatesFB", &enumerate) &&
            loadFunction("xrRequestDisplayRefreshRateFB", &request) &&
            XR_SUCCEEDED(enumerate(session_, 0, &count, nullptr)) && count > 0) {
            std::vector<float> rates(count);
            if (XR_SUCCEEDED(enumerate(session_, count, &count, rates.data()))) {
                for (float r : rates) {
                    if (std::fabs(r - kPreferredRefreshRate) < 0.5f) {
                        const XrResult res = request(session_, r);
                        VLOGI("Requested %.0f Hz (result %d)", double(r), int(res));
                    }
                }
            }
        }
    }
    if (hasPerfSettings_) {
        PFN_xrPerfSettingsSetPerformanceLevelEXT setLevel = nullptr;
        if (loadFunction("xrPerfSettingsSetPerformanceLevelEXT", &setLevel)) {
            setLevel(session_, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
            setLevel(session_, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
        }
    }
}

// ------------------------------------------------------------------ events

void XrApp::pollEvents() {
    for (;;) {
        auto event = xrStruct<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
        const XrResult result = xrPollEvent(instance_, &event);
        if (result == XR_EVENT_UNAVAILABLE) return;
        if (XR_FAILED(result)) {
            VLOGE("xrPollEvent failed: %d", int(result));
            quit_ = true;
            return;
        }
        if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            onSessionState(reinterpret_cast<const XrEventDataSessionStateChanged*>(&event)->state);
        } else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
            VLOGW("The OpenXR runtime is shutting down");
            quit_ = true;
        }
    }
}

// Opens the microphone once the player has said yes to Android's question.
void XrApp::lookAfterAudio(float dt) {
    audio_->poll();
    micCheck_ -= dt;
    if (microphone_.working || micCheck_ > 0) return;
    micCheck_ = 1.0f;
    if (micAllowed(vm_, activity_)) {
        audio_->startMicrophone();
    } else if (focused_ && !askedForMic_) {
        askedForMic_ = true;
        askForMic(vm_, activity_);
    }
}

void XrApp::onSessionState(XrSessionState state) {
    VLOGI("Session state -> %d", int(state));
    focused_ = state == XR_SESSION_STATE_FOCUSED;
    switch (state) {
        case XR_SESSION_STATE_READY: {
            auto begin = xrStruct<XrSessionBeginInfo>(XR_TYPE_SESSION_BEGIN_INFO);
            begin.primaryViewConfigurationType = kStereo;
            const XrResult r = xrBeginSession(session_, &begin);
            if (XR_FAILED(r)) {
                VLOGE("xrBeginSession failed: %d", int(r));
                quit_ = true;
                break;
            }
            sessionRunning_ = true;
            statsStart_ = 0;
            chooseRefreshRate();
            net_->setActive(true);
            audio_->startSpeakers();
            micCheck_ = 0;
            break;
        }
        case XR_SESSION_STATE_STOPPING:
            sessionRunning_ = false;
            net_->setActive(false);  // headset taken off: let the server rest
            audio_->stop();          // and never listen while nobody is wearing it
            xrEndSession(session_);
            break;
        case XR_SESSION_STATE_EXITING:
        case XR_SESSION_STATE_LOSS_PENDING:
            sessionRunning_ = false;
            quit_ = true;
            break;
        default:
            break;
    }
}

// ------------------------------------------------------------------- frame

bool XrApp::renderFrame() {
    // Sleeps until the headset wants the next frame, and tells us exactly when
    // that frame will be seen. Poses are predicted for that moment.
    auto waitInfo = xrStruct<XrFrameWaitInfo>(XR_TYPE_FRAME_WAIT_INFO);
    auto state = xrStruct<XrFrameState>(XR_TYPE_FRAME_STATE);
    XR_TRY(xrWaitFrame(session_, &waitInfo, &state));
    auto beginInfo = xrStruct<XrFrameBeginInfo>(XR_TYPE_FRAME_BEGIN_INFO);
    XR_TRY(xrBeginFrame(session_, &beginInfo));

    XrCompositionLayerProjectionView layerViews[2];
    auto layer = xrStruct<XrCompositionLayerProjection>(XR_TYPE_COMPOSITION_LAYER_PROJECTION);
    bool drew = false;

    if (state.shouldRender) {
        auto locate = xrStruct<XrViewLocateInfo>(XR_TYPE_VIEW_LOCATE_INFO);
        locate.viewConfigurationType = kStereo;
        locate.displayTime = state.predictedDisplayTime;
        locate.space = worldSpace_;
        auto viewState = xrStruct<XrViewState>(XR_TYPE_VIEW_STATE);
        XrView views[2] = {xrStruct<XrView>(XR_TYPE_VIEW), xrStruct<XrView>(XR_TYPE_VIEW)};
        uint32_t viewCount = 0;
        XR_TRY(xrLocateViews(session_, &locate, &viewState, 2, &viewCount, views));
        constexpr XrViewStateFlags kValid = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;

        if (viewCount == 2 && (viewState.viewStateFlags & kValid) == kValid) {
            uint32_t index = 0;
            auto acquire = xrStruct<XrSwapchainImageAcquireInfo>(XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO);
            XR_TRY(xrAcquireSwapchainImage(swapchain_, &acquire, &index));
            auto wait = xrStruct<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);
            wait.timeout = XR_INFINITE_DURATION;
            XR_TRY(xrWaitSwapchainImage(swapchain_, &wait));

            const Pose tracked[2] = {fromXr(views[0].pose), fromXr(views[1].pose)};
            PlayerInput input;
            input.head = {(tracked[0].position + tracked[1].position) * 0.5f, tracked[0].rotation};
            if (!input_.read(session_, worldSpace_, state.predictedDisplayTime, &input)) return false;
            // After a pause the clock jumps; never simulate more than a twentieth of a second at once.
            const double passed = lastUpdate_ ? double(state.predictedDisplayTime - lastUpdate_) * 1e-9 : 1.0 / 90.0;
            lastUpdate_ = state.predictedDisplayTime;
            resolution_.frame(float(passed), float(double(state.predictedDisplayPeriod) * 1e-9));
            const auto scaled = [&](int32_t full) { return std::min(full, int32_t(float(full) * resolution_.scale() / 8.0f + 0.5f) * 8); };
            const XrExtent2Di area = resolution_.scale() < 1 ? XrExtent2Di{scaled(eyeSize_.width), scaled(eyeSize_.height)} : eyeSize_;
            game_->setDetail(resolution_.scale());
            const float dt = clampf(float(passed), 0.002f, 0.05f);
            lookAfterAudio(dt);
            game_->update(input, dt);
            for (int i = 0; i < 2; ++i)
                if (const float b = std::max(game_->player().hand(i).buzz, game_->keyBuzz(i)); b > 0) input_.buzz(session_, i, b);

            // The headset composites in real-world space, so it gets the tracked
            // poses. Our cameras are those same poses carried into the game world.
            EyeView eyes[2];
            for (int i = 0; i < 2; ++i) {
                const XrFovf& f = views[i].fov;
                const Pose eye = game_->player().rig() * tracked[i];
                eyes[i].position = eye.position;
                eyes[i].orientation = eye.rotation;
                eyes[i].fov = {std::tan(f.angleLeft), std::tan(f.angleRight), std::tan(f.angleUp), std::tan(f.angleDown)};

                layerViews[i] = xrStruct<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW);
                layerViews[i].pose = views[i].pose;
                layerViews[i].fov = f;
                layerViews[i].subImage.swapchain = swapchain_;
                layerViews[i].subImage.imageRect = {{0, 0}, area};
                layerViews[i].subImage.imageArrayIndex = uint32_t(i);
            }
            if (firstTime_ == 0) firstTime_ = state.predictedDisplayTime;
            const float seconds = float(double(state.predictedDisplayTime - firstTime_) * 1e-9);
            if (!renderer_.render(index, eyes, seconds, game_->drawList(), {uint32_t(area.width), uint32_t(area.height)})) return false;

            auto release = xrStruct<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);
            XR_TRY(xrReleaseSwapchainImage(swapchain_, &release));
            layer.space = worldSpace_;
            layer.viewCount = 2;
            layer.views = layerViews;
            drew = true;
        }
    }

    const XrCompositionLayerBaseHeader* layers[1] = {reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer)};
    auto end = xrStruct<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);
    end.displayTime = state.predictedDisplayTime;
    end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    end.layerCount = drew ? 1 : 0;
    end.layers = layers;
    XR_TRY(xrEndFrame(session_, &end));
    countFrame(state.predictedDisplayTime);
    return true;
}

// Prints the real frame rate every five seconds.
void XrApp::countFrame(XrTime displayTime) {
    if (statsStart_ == 0) {
        statsStart_ = displayTime;
        statsFrames_ = 0;
        return;
    }
    ++statsFrames_;
    const double seconds = double(displayTime - statsStart_) * 1e-9;
    if (seconds >= 5.0) {
        VLOGI("%.1f FPS, resolution %.0f%%, %u triangles", statsFrames_ / seconds, resolution_.scale() * 100, renderer_.trianglesDrawn());
        statsStart_ = displayTime;
        statsFrames_ = 0;
    }
}

// ---------------------------------------------------------------- shutdown

void XrApp::shutdown() {
    renderer_.shutdown();
    if (audio_) audio_->stop();
    game_.reset();
    net_.reset();
    audio_.reset();
    mixer_.reset();
    input_.shutdown();
    if (swapchain_ != XR_NULL_HANDLE) xrDestroySwapchain(swapchain_);
    if (worldSpace_ != XR_NULL_HANDLE) xrDestroySpace(worldSpace_);
    if (session_ != XR_NULL_HANDLE) xrDestroySession(session_);
    if (gpu_.device != VK_NULL_HANDLE) vkDestroyDevice(gpu_.device, nullptr);
    if (vkInstance_ != VK_NULL_HANDLE) vkDestroyInstance(vkInstance_, nullptr);
    if (instance_ != XR_NULL_HANDLE) xrDestroyInstance(instance_);
    swapchain_ = XR_NULL_HANDLE;
    worldSpace_ = XR_NULL_HANDLE;
    session_ = XR_NULL_HANDLE;
    gpu_ = {};
    vkInstance_ = VK_NULL_HANDLE;
    instance_ = XR_NULL_HANDLE;
    sessionRunning_ = false;
}

}  // namespace vern
