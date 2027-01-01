// Entry point. Android starts a NativeActivity (no Java code in VERN), whose
// glue library calls android_main() on a thread of its own.
#include <android_native_app_glue.h>
#include <unistd.h>

#include "../core/log.h"
#include "../xr/xr_app.h"

namespace {

void onAppCommand(android_app* app, int32_t command) {
    bool& resumed = *static_cast<bool*>(app->userData);
    if (command == APP_CMD_RESUME) resumed = true;
    if (command == APP_CMD_PAUSE) resumed = false;
}

// Handles pending Android events. With `block`, sleeps until one arrives.
void pumpAndroidEvents(android_app* app, bool block) {
    for (;;) {
        android_poll_source* source = nullptr;
        const int result = ALooper_pollOnce(block ? -1 : 0, nullptr, nullptr, reinterpret_cast<void**>(&source));
        if (source) source->process(app, source);
        if (app->destroyRequested || result == ALOOPER_POLL_TIMEOUT || result == ALOOPER_POLL_ERROR) return;
        block = false;  // drain whatever else is queued, then carry on
    }
}

}  // namespace

void android_main(android_app* app) {
    JNIEnv* env = nullptr;
    app->activity->vm->AttachCurrentThread(&env, nullptr);

    bool resumed = false;
    app->userData = &resumed;
    app->onAppCmd = onAppCommand;
    VLOGI("VERN starting");

    vern::XrApp xr;
    bool ok = xr.init(app->activity->vm, app->activity->clazz, app->activity->internalDataPath);
    if (!ok) VLOGE("Start-up failed. The first error above is the cause.");

    while (ok && !app->destroyRequested && !xr.shouldQuit()) {
        // Nothing to draw while the headset is off: let the CPU sleep.
        pumpAndroidEvents(app, !resumed && !xr.sessionRunning());
        xr.pollEvents();
        if (xr.sessionRunning()) ok = xr.renderFrame();
        else if (resumed) usleep(5000);  // waiting for the headset to say READY
    }

    xr.shutdown();
    if (!app->destroyRequested) {
        ANativeActivity_finish(app->activity);
        while (!app->destroyRequested) pumpAndroidEvents(app, true);
    }
    VLOGI("VERN closed");
    app->activity->vm->DetachCurrentThread();
}
