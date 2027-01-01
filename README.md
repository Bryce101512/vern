# VERN

Native VR combat game for Meta Quest 3. C++20, OpenXR and Vulkan. No game engine.

**Current stage: two-player prototype.** You and up to seven others share the first
street block of Raven City. Everyone sees each other's head, hands, body and movement,
and every loose object is shared: pick it up, throw it, catch it, hand it over or knock it down. A dedicated server hosts the world.
You can talk to each other, and the street has sound. There are no weapons or drivable
vehicles yet.

![Computer preview of the starting view](docs/preview.png)

*Rendered on a computer by the game's own renderer. It is not a headset capture.*

## Controls (Touch controllers)

| Control | Action |
|---|---|
| Left stick | Walk in the direction you look |
| Left stick click | Sprint on or off |
| Right stick left / right | Turn 30 degrees |
| A | Jump |
| B, tap | Crouch / stand. Crouching for real works too |
| B, hold | Lie down / get up |
| Grip | Grab an object, a ladder or a ledge. Let go while moving your hand to throw |
| Grip with both hands | Carry one object together |
| X | Mute or unmute your microphone |
| Trigger | Closes the index finger (used for more in later phases) |

To climb over a wall or barrier, grab its top edge and pull down. Things to try: the
table in front of you, the crates, the barrier, and the ladder to the red building's roof.

Bare-hand tracking is not supported yet; controllers are required.

## Multiplayer

Everyone who installs the same APK joins the same street automatically. The lamp on your
left glove and the board next to the table show the connection:

| Lamp | Meaning |
|---|---|
| Green | Online |
| Amber | Connecting. The free server sleeps after 15 idle minutes and takes about a minute to wake |
| Red | Playing alone. It keeps trying, and your game carries on |

The second lamp shows your microphone: white while you are being heard, blue when it is
on but quiet, red when muted or not allowed.

Odd-numbered players are Westland (olive), even-numbered are Eastmark (blue).

**To test it alone:** open the repository's *Actions* tab, choose *Send test player* and
press *Run workflow*. A waving player joins you for ten minutes. Say something, pause, and
it repeats what you said, which tests voice chat.

### Voice

The first time, Android asks whether VERN may use the microphone. Voices come from where
the other player stands and fade with distance; beyond about 30 metres they switch to
radio. **Anyone with the APK can join and hear you**, because there are no private rooms
yet, so mute when you do not want that. The server passes speech on and never stores it.
The microphone is closed whenever you take the headset off.

The server is the program in `server/`, built by the `Dockerfile` and hosted on Render.
It redeploys on every push, which drops players for a moment; they reconnect by themselves.

## What has and has not been tested

| Check | Result |
|---|---|
| Matrix, world and shadow tests (`tests/test_core.cpp`) | Pass |
| Scripted play: walking, kerbs, walls, turning, jumping, stances, throwing, two-handed carry, ladder to the roof, vaulting (`tests/test_game.cpp`) | Pass |
| Two players with network delay: seeing each other, throwing, catching, grabbing the same object, handing over, dropouts, garbage data (`tests/test_online.cpp`) | Pass |
| Sound: direction, distance, walls, echoes, loudness, voice quality under an uneven network (`tests/test_sound.cpp`) | Pass, measured by computer, not by ear |
| Encrypted connection with the headset's own network code, including refusing fake servers | Pass |
| The whole app on a simulated headset and software GPU, with memory checking | 1,500 frames, no leaks; also pause/resume, lost tracking, no floor data, unsupported headset |
| Built into a signed APK by GitHub | See the Actions tab |
| Hand position and comfort, and frame rate, on a real Quest 3 | Only a person wearing one can judge these |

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

## Phase 2 pass checklist

- [ ] The gloves line up with your real hands, and palms face the right way
- [ ] Fingers close when you squeeze grip and trigger
- [ ] Looking down shows your chest, legs and boots
- [ ] Walking, turning, jumping and crouching work and feel comfortable
- [ ] You cannot walk or lean through walls
- [ ] You can pick up, throw and stack objects
- [ ] You can climb the ladder onto the red building's roof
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
