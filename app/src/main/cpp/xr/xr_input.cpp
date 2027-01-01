#include "xr_input.h"

#include <cstring>
#include <vector>

namespace vern {

bool XrInput::makeAction(XrActionType type, const char* name, const char* label, bool perHand, XrAction* out) {
    auto info = xrStruct<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);
    info.actionType = type;
    std::strncpy(info.actionName, name, XR_MAX_ACTION_NAME_SIZE - 1);
    std::strncpy(info.localizedActionName, label, XR_MAX_LOCALIZED_ACTION_NAME_SIZE - 1);
    if (perHand) {
        info.countSubactionPaths = 2;
        info.subactionPaths = hands_;
    }
    XR_TRY(xrCreateAction(set_, &info, out));
    return true;
}

bool XrInput::init(XrInstance instance, XrSession session) {
    instance_ = instance;
    XR_TRY(xrStringToPath(instance, "/user/hand/left", &hands_[kLeft]));
    XR_TRY(xrStringToPath(instance, "/user/hand/right", &hands_[kRight]));

    auto setInfo = xrStruct<XrActionSetCreateInfo>(XR_TYPE_ACTION_SET_CREATE_INFO);
    std::strncpy(setInfo.actionSetName, "on_foot", XR_MAX_ACTION_SET_NAME_SIZE - 1);
    std::strncpy(setInfo.localizedActionSetName, "On foot", XR_MAX_LOCALIZED_ACTION_SET_NAME_SIZE - 1);
    XR_TRY(xrCreateActionSet(instance, &setInfo, &set_));

    if (!makeAction(XR_ACTION_TYPE_VECTOR2F_INPUT, "move", "Move", false, &move_) ||
        !makeAction(XR_ACTION_TYPE_VECTOR2F_INPUT, "turn", "Turn", false, &turn_) ||
        !makeAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "jump", "Jump", false, &jump_) ||
        !makeAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "stance", "Crouch or lie down", false, &stance_) ||
        !makeAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "sprint", "Sprint", false, &sprint_) ||
        !makeAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "mute", "Mute microphone", false, &mute_) ||
        !makeAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "reload", "Release the magazine", false, &reload_) ||
        !makeAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "handbrake", "Handbrake", false, &handbrake_) ||
        !makeAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "menu", "Open the menu", false, &menu_) ||
        !makeAction(XR_ACTION_TYPE_FLOAT_INPUT, "grip", "Grab", true, &grip_) ||
        !makeAction(XR_ACTION_TYPE_FLOAT_INPUT, "trigger", "Trigger", true, &trigger_) ||
        !makeAction(XR_ACTION_TYPE_POSE_INPUT, "hand", "Hand position", true, &pose_) ||
        !makeAction(XR_ACTION_TYPE_VIBRATION_OUTPUT, "vibrate", "Vibration", true, &vibrate_))
        return false;

    const struct { XrAction action; const char* path; } wanted[] = {
        {move_, "/user/hand/left/input/thumbstick"},
        {sprint_, "/user/hand/left/input/thumbstick/click"},
        {turn_, "/user/hand/right/input/thumbstick"},
        {jump_, "/user/hand/right/input/a/click"},
        {stance_, "/user/hand/right/input/b/click"},
        {mute_, "/user/hand/left/input/x/click"},
        {reload_, "/user/hand/left/input/y/click"},
        {handbrake_, "/user/hand/right/input/thumbstick/click"},
        {menu_, "/user/hand/left/input/menu/click"},
        {grip_, "/user/hand/left/input/squeeze/value"},
        {grip_, "/user/hand/right/input/squeeze/value"},
        {trigger_, "/user/hand/left/input/trigger/value"},
        {trigger_, "/user/hand/right/input/trigger/value"},
        {pose_, "/user/hand/left/input/grip/pose"},
        {pose_, "/user/hand/right/input/grip/pose"},
        {vibrate_, "/user/hand/left/output/haptic"},
        {vibrate_, "/user/hand/right/output/haptic"},
    };
    std::vector<XrActionSuggestedBinding> bindings;
    for (const auto& w : wanted) {
        XrActionSuggestedBinding b{w.action, XR_NULL_PATH};
        XR_TRY(xrStringToPath(instance, w.path, &b.binding));
        bindings.push_back(b);
    }
    auto suggest = xrStruct<XrInteractionProfileSuggestedBinding>(XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING);
    XR_TRY(xrStringToPath(instance, "/interaction_profiles/oculus/touch_controller", &suggest.interactionProfile));
    suggest.countSuggestedBindings = uint32_t(bindings.size());
    suggest.suggestedBindings = bindings.data();
    XR_TRY(xrSuggestInteractionProfileBindings(instance, &suggest));

    for (int i = 0; i < 2; ++i) {
        auto space = xrStruct<XrActionSpaceCreateInfo>(XR_TYPE_ACTION_SPACE_CREATE_INFO);
        space.action = pose_;
        space.subactionPath = hands_[i];
        space.poseInActionSpace.orientation.w = 1.0f;
        XR_TRY(xrCreateActionSpace(session, &space, &handSpace_[i]));
    }
    auto attach = xrStruct<XrSessionActionSetsAttachInfo>(XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO);
    attach.countActionSets = 1;
    attach.actionSets = &set_;
    XR_TRY(xrAttachSessionActionSets(session, &attach));
    return true;
}

float XrInput::readFloat(XrSession session, XrAction action, int hand) const {
    auto get = xrStruct<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
    get.action = action;
    get.subactionPath = hands_[hand];
    auto state = xrStruct<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);
    return XR_SUCCEEDED(xrGetActionStateFloat(session, &get, &state)) && state.isActive ? state.currentState : 0.0f;
}

bool XrInput::readButton(XrSession session, XrAction action) const {
    auto get = xrStruct<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
    get.action = action;
    auto state = xrStruct<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);
    return XR_SUCCEEDED(xrGetActionStateBoolean(session, &get, &state)) && state.isActive && state.currentState;
}

bool XrInput::read(XrSession session, XrSpace space, XrTime time, PlayerInput* out) {
    const XrActiveActionSet active{set_, XR_NULL_PATH};
    auto sync = xrStruct<XrActionsSyncInfo>(XR_TYPE_ACTIONS_SYNC_INFO);
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    // XR_SESSION_NOT_FOCUSED (a menu is open) counts as success: everything then reads as released.
    XR_TRY(xrSyncActions(session, &sync));

    const auto stick = [&](XrAction action) {
        auto get = xrStruct<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
        get.action = action;
        auto state = xrStruct<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);
        const bool ok = XR_SUCCEEDED(xrGetActionStateVector2f(session, &get, &state)) && state.isActive;
        return ok ? state.currentState : XrVector2f{0, 0};
    };
    const XrVector2f move = stick(move_);
    out->moveX = move.x;
    out->moveY = move.y;
    const XrVector2f right = stick(turn_);
    out->turn = right.x;
    out->tilt = right.y;
    out->jump = readButton(session, jump_);
    out->stance = readButton(session, stance_);
    out->sprint = readButton(session, sprint_);
    out->mute = readButton(session, mute_);
    out->handbrake = readButton(session, handbrake_);
    out->reload = readButton(session, reload_);
    out->menu = readButton(session, menu_);

    for (int i = 0; i < 2; ++i) {
        HandInput& hand = out->hands[i];
        hand.grip = readFloat(session, grip_, i);
        hand.trigger = readFloat(session, trigger_, i);
        auto get = xrStruct<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
        get.action = pose_;
        get.subactionPath = hands_[i];
        auto state = xrStruct<XrActionStatePose>(XR_TYPE_ACTION_STATE_POSE);
        auto at = xrStruct<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);
        constexpr XrSpaceLocationFlags kValid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        hand.tracked = XR_SUCCEEDED(xrGetActionStatePose(session, &get, &state)) && state.isActive &&
                       XR_SUCCEEDED(xrLocateSpace(handSpace_[i], space, time, &at)) && (at.locationFlags & kValid) == kValid;
        if (hand.tracked) hand.pose = fromXr(at.pose);
    }
    return true;
}

void XrInput::buzz(XrSession session, int hand, float strength) {
    auto info = xrStruct<XrHapticActionInfo>(XR_TYPE_HAPTIC_ACTION_INFO);
    info.action = vibrate_;
    info.subactionPath = hands_[hand];
    auto pulse = xrStruct<XrHapticVibration>(XR_TYPE_HAPTIC_VIBRATION);
    pulse.amplitude = strength;
    pulse.duration = 45 * 1000000;  // nanoseconds
    pulse.frequency = XR_FREQUENCY_UNSPECIFIED;
    xrApplyHapticFeedback(session, &info, reinterpret_cast<const XrHapticBaseHeader*>(&pulse));
}

void XrInput::shutdown() {
    for (XrSpace s : handSpace_) if (s != XR_NULL_HANDLE) xrDestroySpace(s);
    if (set_ != XR_NULL_HANDLE) xrDestroyActionSet(set_);  // also destroys its actions
    *this = XrInput{};
}

}  // namespace vern
