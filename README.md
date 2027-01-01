# VERN

Native VR combat game for Meta Quest 3. C++20, OpenXR and Vulkan. No game engine.

**Current stage: Phase 1, native VR foundation.** You stand in the first street
block of Raven City and look around with full head tracking. There are no hands,
movement, vehicles, weapons, sound or multiplayer yet.

![Computer preview of the starting view](docs/preview.png)

*Rendered on a computer from the game's own world data and shaders. It is not a headset capture.*

## What has and has not been tested

| Check | Result |
|---|---|
| Matrix, world and shadow tests (`tests/`) | Pass |
| Shader code, compiled as WebGL and rendered | Works |
| VR session and Vulkan renderer, run on a simulated headset with a software GPU | 1,000 frames, no leaks; also pause/resume, lost tracking, no floor data, unsupported headset |
| Compiled with the real Android NDK into a signed APK (GitHub) | Pass |
| Run on a real Quest 3, and its frame rate | **Not done yet** |

The simulated run used hand-written copies of the OpenXR and Vulkan headers and
simplified shaders. The GitHub build uses the real ones.

## Build it

### Option A: let GitHub build it (no software to install)

1. Create a new GitHub repository and upload everything in this folder,
   **including the hidden `.github` folder**.
2. Open the **Actions** tab, choose **Build APK** and wait for the green tick.
3. Download the APK from `https://github.com/Bryce101512/vern/releases/download/dev/VERN.apk`.
   The address stays the same for every build. In a public repository it opens
   without signing in, including in the Quest browser.

### Option B: build on your computer

1. Install [Android Studio](https://developer.android.com/studio).
2. In **Settings > Languages & Frameworks > Android SDK**, tick *Show Package Details* and install:
   - SDK Platforms: **Android 14 (API 34)**
   - SDK Tools: **Build-Tools 35.0.0**, **NDK 27.2.12479018**, **CMake 3.22.1**, **Platform-Tools**
3. Open this folder in Android Studio and let it sync. Gradle and the OpenXR loader download by themselves.
4. Choose **Build > Select Build Variant > release**, then in the Terminal tab run:
   - Windows: `gradlew.bat :app:assembleRelease`
   - Mac or Linux: `./gradlew :app:assembleRelease`
5. The APK is `app/build/outputs/apk/release/app-release.apk`.

Use *release* even for testing. Debug builds run much slower and hide real performance.

## Install it on the Quest 3

One-time setup, from Meta's device setup guide:

1. Join or create a developer organization on the Meta Horizon developer dashboard
   and verify your account. Meta requires you to be 18 or older.
2. In the Meta Horizon phone app, open your headset's **Headset Settings > Developer Mode** and turn it on.
3. Windows only: install Meta's *Oculus ADB Drivers*.
4. Connect the headset with a USB-C **data** cable, put it on, and accept **Always allow from this computer**.

Then, with `adb` available (it is in the SDK's `platform-tools` folder):

```
adb devices                 (should list one device)
adb install -r VERN.apk
```

Or run `scripts/run_on_quest.bat VERN.apk` (Windows) or `scripts/run_on_quest.sh VERN.apk`,
which installs, starts the game and shows its log. In the headset, VERN is in the
app library under **Unknown Sources**.

### Without a computer

Developer Mode is still required. Download the APK in the Quest browser, then open
it with a file manager app that can install APKs. Meta has removed at least one
such app from its store, so the `adb` route above is the dependable one.

## Phase 1 pass checklist

- [ ] VERN opens in full VR, not as a flat window
- [ ] The road is at your real floor height
- [ ] Leaning and crouching move your view; buildings stay still
- [ ] Both eyes look right, with believable depth
- [ ] Taking the headset off and putting it back on resumes the game
- [ ] The log shows a steady `90.0 FPS` (72 is the minimum)

## If something goes wrong

Run `adb logcat -s VERN OpenXR-Loader AndroidRuntime DEBUG`, start the game, and
look for the **first** line beginning with `E`.

| Symptom | Likely cause |
|---|---|
| `adb devices` is empty | Charge-only cable, or Developer Mode is off |
| `unauthorized` | Accept the USB debugging prompt inside the headset |
| `INSTALL_FAILED_UPDATE_INCOMPATIBLE` | Signed with another key: `adb uninstall com.vern.game`, then install again |
| Build cannot find `glslc` or the NDK | The exact NDK version above is not installed |
| App closes at once | Send the first `E VERN` line |

`app/signing/dev.keystore` is a throw-away development key that lets updates
install over each other. Never use it for a store release.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for how the code fits together and what comes next.
