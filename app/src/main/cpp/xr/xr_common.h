// Small helpers shared by the OpenXR files.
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

#include "../core/log.h"
#include "../core/math.h"

// Logs the failing call and returns false from the enclosing function.
#define XR_TRY(call)                                                        \
    do {                                                                    \
        const XrResult xrTryResult = (call);                                \
        if (XR_FAILED(xrTryResult)) {                                       \
            VLOGE("OpenXR error %d at %s:%d: %s", int(xrTryResult), __FILE__, __LINE__, #call); \
            return false;                                                   \
        }                                                                   \
    } while (0)

namespace vern {

// Every OpenXR struct must carry its type tag.
template <typename T>
T xrStruct(XrStructureType type) {
    T s{};
    s.type = type;
    return s;
}

inline Pose fromXr(const XrPosef& p) {
    return {{p.position.x, p.position.y, p.position.z}, {p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w}};
}

}  // namespace vern
