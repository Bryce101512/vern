// Touch controllers: sticks, buttons, grips, hand positions and vibration.
#pragma once

#include "xr_common.h"
#include "../player/player.h"

namespace vern {

class XrInput {
public:
    bool init(XrInstance instance, XrSession session);
    // Fills everything except `out->head`. Hands that cannot be seen come back untracked.
    bool read(XrSession session, XrSpace space, XrTime time, PlayerInput* out);
    void buzz(XrSession session, int hand, float strength);
    void shutdown();

private:
    bool makeAction(XrActionType type, const char* name, const char* label, bool perHand, XrAction* out);
    float readFloat(XrSession session, XrAction action, int hand) const;
    bool readButton(XrSession session, XrAction action) const;

    XrInstance instance_ = XR_NULL_HANDLE;
    XrActionSet set_ = XR_NULL_HANDLE;
    XrPath hands_[2] = {};
    XrAction move_ = XR_NULL_HANDLE, turn_ = XR_NULL_HANDLE;
    XrAction jump_ = XR_NULL_HANDLE, stance_ = XR_NULL_HANDLE, sprint_ = XR_NULL_HANDLE, mute_ = XR_NULL_HANDLE, handbrake_ = XR_NULL_HANDLE, menu_ = XR_NULL_HANDLE, reload_ = XR_NULL_HANDLE;
    XrAction grip_ = XR_NULL_HANDLE, trigger_ = XR_NULL_HANDLE;
    XrAction pose_ = XR_NULL_HANDLE, vibrate_ = XR_NULL_HANDLE;
    XrSpace handSpace_[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
};

}  // namespace vern
