# VERN

Native VR combat game for Meta Quest 3. C++20, OpenXR and Vulkan. No game engine.

**Current stage: combat with vehicles.** You and up to seven others share Raven City in a private room, with
guns you hold, aim and load by hand, grenades and rockets, cars that crumple, a jeep, a tank and a helicopter. Everyone sees each
other's head, hands, body and movement, every loose object is shared, and you can talk to each other. A
dedicated server hosts it all and decides who is hit.

![Computer preview of the starting view](docs/preview.png)

*Rendered on a computer by the game's own renderer. It is not a headset capture.*

![Raven City from above](docs/city.png)

## Raven City

| Direction from the start | What is there |
|---|---|
| North (ahead of you) | Downtown: towers on a grid of streets |
| West (left) | Suburb with houses, then a forest with dirt tracks and a cabin |
| East (right) | Warehouses, a factory, a container yard and a garage, then the military base with a hangar, barracks, watchtowers and a helicopter pad |
| South (behind you) | The river, a bridge, and a farm |

**TIME** in the menu goes from morning to day, evening and night, for everybody in the room. At night it is properly dark away from the street
lamps: bring a flashlight. Headlights, flashlights and lasers light up what they shine on. Mornings are misty, with shafts of sunlight between the houses.

![A misty morning on Main Street](docs/morning.png)

About 30 buildings have rooms, stairs and furniture, including the red one on the left and the
one on the right of the starting street; towers with flat painted windows are closed. You can
drive into the warehouses, and ford the river slowly.

## Controls (Touch controllers)

| Control | Action |
|---|---|
| Left stick | Walk in the direction you look |
| Left stick click | Sprint on or off |
| Right stick left / right | Turn 30 degrees |
| A | Jump |
| B, tap | Crouch / stand. Crouching for real works too. With a gun in your right hand, B reloads, so click the right stick instead |
| B, hold | Lie down / get up |
| Grip | Grab an object, a ladder or a ledge. Let go while moving your hand to throw |
| Grip with both hands | Carry one object together |
| X | Mute or unmute your microphone |
| Menu button (left hand, ☰) | Opens a small panel. Press **RESPAWN ME** or **RESPAWN HELICOPTER** with a fingertip, even in the air. Matches and sides are here too |
| Trigger | Closes the index finger (used for more in later phases) |

### Driving the jeep

![The view from the driver's seat](docs/driving.png)

Squeeze grip on one of the glowing handles on the jeep's sides. Each handle belongs to the
seat beside it; the front left one is the driver's.

| Control | Action |
|---|---|
| Grip with a hand on the steering wheel | Hold it. Move your hands round to steer, hand over hand for tight turns |
| Right trigger | Accelerate |
| Left trigger | Brake |
| B | Switch between drive and reverse, once you have stopped |
| Right stick click, held | Handbrake |
| A | Get out, once you have stopped |
| Left stick left / right | Steers when no hand holds the wheel |

The screen in front of you shows your speed, and the tablet beside it a map of Raven City with an arrow where you are.

It behaves like a car: the steering wheel turns 450 degrees each way, the front wheels up
to 35 degrees, and the wheel straightens itself as you roll. Tyres slide if you ask too much of them and
grip less on grass. If it ends up on its roof, stay in the driver's seat for two seconds.

**Crashes** crumple the metal where it was hit, by as much as the speed deserves. Nine parked cars
around the city crumple too: try them. A crushed front weakens the engine, which smokes, then
burns; a bent front pulls to one side; a hard hit on a wheel flattens the tyre. Glass breaks and
bumpers come off. The jeep always keeps enough power to limp home. To mend a car, work a wrench
against its body. There is one on the table at the start and one in the garage (east, on the
industrial lane). After a crash the board shows the most time the metal took in one frame.

![The jeep and a parked car after a crash](docs/damage.png)

### Flying the helicopter

![Lifting off from the pad](docs/helicopter.png)

It stands on a landing pad down the street behind you, about 75 m from where you start; a second pad is at
the military base. Squeeze grip on a glowing handle on the door post to get in. The front right seat is the pilot's;
three more people can come along. The rotor takes about seven seconds to get up to speed. The wide display shows height, speed, rotor and
power, and a map with your place on it.

| Control | Action |
|---|---|
| Left hand: grip the yellow lever beside your seat | Lift it to go up, lower it to come down |
| Right hand: grip the stick and tilt your wrist, or lean it with your arm | It rolls or pitches that way for as long as you lean it, right round if you let it |
| Twist the stick, or left thumbstick left / right | Turn |
| Right trigger | The two miniguns on the nose: 100 rounds a second, so loud that you cannot hear your friends. Ten seconds without a break overheats them |
| B | Training mode on or off |
| A | Get out, on the ground |

It takes skill. Nothing levels it for you: a lean stays until you lean back, adding power twists the body, and
sinking straight down with the power on makes the blades lose their bite until you fly out sideways. In **training mode** it
levels itself, and hovers when you let go. Thumbsticks work too: left up and down for power, right for the stick.

Blades that touch a wall break, and the tail rotor too; without the tail rotor it spins. The body crumples like the cars. If the
engine dies, keep the lever low so the falling air keeps the rotor turning, then lift it just above the ground.
A wrench repairs everything, and a wreck left alone for 45 seconds is replaced by a new one on the pad.
If the pilot loses connection in the air, it lands itself.

To climb over a wall or barrier, grab its top edge and pull down. Things to try: the
table in front of you, the crates, the barrier, and the ladder to the red building's roof.

![The menu panel in the helicopter](docs/menu.png)

Respawning brings you back to the start with the guns you carry. A new helicopter appears on its pad, and if you were flying you stay in
your seat. Nobody else can take it away while you are flying.

Bare-hand tracking is not supported yet; controllers are required.

### The tank

![The tank from outside, the driver's view, the gunner's view and the view from the cupola](docs/tank.png)

It stands behind the start. In a match it waits on the side street at BRAVO, for whoever gets there first.
Grab a yellow rail on its side to get in: the front left one is the driver's, the one behind it the gunner's, the one on the right the loader's. **B** takes you to the next free place, so one person can run it alone.

- **Driver:** one lever for each track. Push both to go, pull both to back up, push one to turn, one each way to spin on the spot. Speed and turning build up smoothly, and levers that are nearly level mean straight on. You look out through the armoured glass in the front plate. The displays show speed, armour left, heading and your place on the map. The left thumbstick works too.
- **Gunner:** grip the handle and move your hand to turn the turret and raise the gun. The trigger fires. The window beside the gun turns with it, and the green mark shows where the shell will land. The displays show which way the hull lies under the gun, how high it points, and whether a shell is in.
- **Loading:** take a shell from the racks inside the turret and push it into the back of the gun. Either person in the turret can do it. The loader looks out all round through the cupola on the roof.
- Empty cars are flattened. People in the way are knocked out.
- **Armour:** it takes about ten rockets in the front, three in the side, two in the back. It is closed all round: bullets do nothing to the crew, and only the roof is thin.
- The menu has **RESPAWN TANK**, and a wrench mends it.

## Guns

![Aiming a rifle and a shotgun](docs/guns.png)

Rifles, shotguns and pistols lie on the table to your left at the start, and on one in the base's motor pool (east).
Steel plates along the street ring and fall when you hit them.

| Do this | What happens |
|---|---|
| Squeeze grip on a gun | It sits in your hand. Aim with the sights |
| Trigger | Fires. The rifle keeps firing |
| Other hand: grip the front of the gun | Steadies it, with about a third of the climb |
| **B** with the gun in your right hand, **Y** with it in your left | Lets the magazine drop |
| Free hand: squeeze grip at your belt, then bring it to the gun | A new magazine, or a shell for the shotgun |
| Grip the bolt or slide and pull back, or press **B** / **Y** again | Loads the first round |
| Shotgun: pull the front grip back and push it forward | Needed after every shot. **B** / **Y** does it for you |
| Let go close to your body | A pistol goes on your hip, a long gun on your back. Reach there to take it again |
| Let go at arm's length | It drops |
| Look at the back of your left hand | Health, and rounds left |

![Fire and smoke from a rifle and a shotgun](docs/gunfire.png)

### What you can fit

A second table holds sights, a scope, a suppressor, a foregrip, a flashlight and a laser. Take one and hold it to your gun, or choose
**GUN PARTS** in the menu. They click on, and everybody sees them. With one hand steadying the gun, the trigger of that hand switches the
light and the laser. Take a sight or the suppressor off with your free hand.

The shots, magazines and bolts are recordings of real guns, from Ben Jaszczak's [Free Firearm Sound Library](https://opengameart.org/content/the-free-firearm-sound-library),
which its makers gave to the public domain (CC0). `tools/gun_recordings.py` shows how they were cut and mixed.

The head counts three times, legs about half. Health comes back after five seconds without being hit. Knocked out,
you get up again at the start four seconds later. Everybody can hurt everybody. Bullets also wear down the jeep and the
helicopter; a wrench puts that right.

## Grenades, smoke and rockets

![A rocket hitting a car, the smoke after it, a smoke grenade, and a burning engine](docs/explosives.png)

- **On your chest** hang two grenades (left) and one smoke grenade (right). Grab one with the grip button. Used ones come back after 15 seconds, or at once when you respawn.
- **Pull the trigger** of that hand to flick the pin out, or pull the ring with your other hand. It stays safe for as long as you hold it. Let go and the fuse runs: 3.6 seconds.
- They are ordinary loose objects: they bounce and roll, and anybody can pick a live one up and throw it back. A red **!** marks one that is about to go off near you.
- **Smoke** burns for 22 seconds. Nobody sees through it, test bots included. All smoke and dust in the game has real depth: walk round it or into it, and the wind, the sun, flashlights and the helicopter's rotor all act on it.
- **Rocket launchers** lie at the end of the gun table, on the sandbags at BRAVO (two) and on the table at the army base. Take a rocket from your belt with the other hand and push it in at the front. One rocket cripples the helicopter or the jeep, two finish it.
- Explosions hurt by distance, up to 9 metres, and walls shield you. They bend cars in, throw loose things about, and leave your ears ringing. Your own grenade can knock you out; your own side is safe from it during a match.

## Matches

![A match starting, a flag taken, and choosing where to get up](docs/match.png)

Press the menu button and **START MATCH**. Westland starts where you always do, Eastmark at the far end of Main Street.

- Three flags, **ALPHA**, **BRAVO** and **CHARLIE**, stand at the crossings between the bases. Stand in the painted ring to take one: about
  eight seconds alone, faster together. Nothing moves while both sides have the same number of people in it.
- Each flag you hold earns half a point a second and each knockout one point. First to 200 wins, or whoever leads after eight minutes. The next match
  starts by itself.
- You get up with a rifle and a pistol, at your base or at a flag your side holds. Press which one while you are knocked out.
- You cannot hurt your own side, and only your own side wears name tags.
- The score, the time and the flags are on the back of your left hand, above your health. Letters in the sky show where the flags are.
- **JOIN EASTMARK / WESTLAND** in the menu changes sides. Without a match everything is as before.

**Test bots** are for trying this alone: **ADD TEST BOTS** in the menu fills both sides up to four. They are only there while you are alone in
your room, and leave when somebody joins. They are not meant for the finished game: set `kTestBots` to `false` in `game/match_spec.h` and they are gone.

## Multiplayer

You start in a private room of your own. Its six-digit code is on the board beside the
table. To play together, one person reads out their code and the others type it on the
keypad under the board with a fingertip (straighten your index finger) and press **JOIN**.
Your headset remembers the room. **NEW ROOM** gives you a fresh code.

The server allows each network 15 different codes in ten minutes, so rooms cannot be found by guessing.
Anyone who knows the code can join, so share it only with friends.

The lamp on your left glove and the board show the connection:

| Lamp | Meaning |
|---|---|
| Green | Online |
| Amber | Connecting. The free server sleeps after 15 idle minutes and takes about a minute to wake |
| Red | Playing alone. It keeps trying, and your game carries on |

The second lamp shows your microphone: white while you are being heard, blue when it is
on but quiet, red when muted or not allowed.

Odd-numbered players are Westland (olive), even-numbered are Eastmark (blue).

**To test it alone:** open the repository's *Actions* tab, choose *Send test player* and
press *Run workflow* with your room code. A waving player joins you for ten minutes. Say
something, pause, and it repeats what you said, which tests voice chat. Sit in the driver's
seat with the jeep standing still, and it walks over and gets in beside you.

### Voice

The first time, Android asks whether VERN may use the microphone. Voices come from where
the other player stands and fade with distance; beyond about 30 metres they switch to
radio. Only people in your room hear you. The server passes speech on and never stores it.
The microphone is closed whenever you take the headset off.

The server is the program in `server/`, built by the `Dockerfile` and hosted on Render.
It redeploys on every push, which drops players for a moment; they reconnect by themselves.

## What has and has not been tested

| Check | Result |
|---|---|
| Matrix, world and shadow tests (`tests/test_core.cpp`) | Pass |
| Scripted play: walking, kerbs, walls, turning, jumping, stances, throwing, two-handed carry, ladder to the roof, vaulting (`tests/test_game.cpp`) | Pass |
| Two players with network delay: seeing each other, throwing, catching, grabbing the same object, handing over, dropouts, garbage data (`tests/test_online.cpp`) | Pass |
| Jeep: getting in and out, steering with both hands and hand over hand, speed, braking, sliding, kerbs, walls, hills, righting itself (`tests/test_game.cpp`) | Pass |
| Jeep with two players: riding along, both reaching for one seat, a driver dropping out (`tests/test_online.cpp`) | Pass |
| Crash damage, smoke, mending with a wrench, and both players seeing the same damage | Pass |
| The city: nothing in view is ever skipped, and at most about 225,000 triangles are drawn from nine test places | Pass |
| Walking in through a door and up three flights of stairs to a roof | Pass |
| Private rooms on a real server: two rooms at once, full rooms, guessing codes | Pass |
| Sound: direction, distance, walls, echoes, loudness, voice quality under an uneven network (`tests/test_sound.cpp`) | Pass, measured by computer, not by ear |
| Matches: taking flags, score and clock, getting up armed, changing sides, and bots fighting for two minutes and making way for a friend (`tests/test_online.cpp`) | Pass |
| Smoke: rising, drifting, staying in front of walls, thinning out, the same grenade cloud for everybody, and grids that always fit and cover it (`tests/test_game.cpp`) | Pass |
| Every Vulkan call, memory barriers included, under Khronos' validation layers on a software GPU | No errors |
| Grenades, smoke and rockets: throwing, fuses, damage by distance, cover, bent cars, both players seeing the same blast, and refusing made-up ones (`tests/test_game.cpp`, `tests/test_online.cpp`) | Pass |
| The tank: levers, turning on the spot, flattening a car, aiming, loading, firing, armour, and a driver and a gunner seeing the same thing (`tests/test_game.cpp`, `tests/test_online.cpp`) | Pass |
| Encrypted connection with the headset's own network code, including refusing fake servers | Pass |
| The whole app on a simulated headset and software GPU, with memory checking | 1,500 frames, no leaks; also pause/resume, lost tracking, no floor data, unsupported headset |
| Built into a signed APK by GitHub | See the Actions tab |
| Hand position and comfort, how driving feels, and frame rate, on a real Quest 3 | Only a person wearing one can judge these |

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

## Jeep checklist

- [ ] The handles are easy to find and grab
- [ ] Your hands stay on the steering wheel and turning it feels natural
- [ ] The speed feels right, and braking is not uncomfortable
- [ ] A friend in the other seat sees the same drive, without shaking
- [ ] The frame rate (top of the board) stays at 90, or at least 72, and PICTURE near 100
- [ ] Driving downtown, in smoke and in the forest stays smooth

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

## Where the pictures and models come from

Everything below was given to the public domain (CC0) by the people who made it. Nobody asked to be named; thank you anyway.

- Surfaces, skies, trees, the road barriers, hydrants, drums, tyres, bags, boxes, crates, air conditioners, utility boxes, fuel cans and the generator:
  [Poly Haven](https://polyhaven.com) and [ambientCG](https://ambientcg.com).
- The rifle's shape: *M4A1* by nisu, on [OpenGameArt](https://opengameart.org).
- The soldiers' bodies: [MakeHuman](http://www.makehumancommunity.org). Their clothes and equipment were made for VERN.
- Gun sounds: see [Guns](#guns).

The lettering is *Inter* by the Inter Project Authors, under the SIL Open Font License ([docs/licenses/Inter.txt](docs/licenses/Inter.txt)).

The other guns, the tank, the jeep, the helicopter, the cars and the buildings are made by the code in `tools/` and `app/src/main/cpp/world/`.
No real maker's name or mark appears on anything.
