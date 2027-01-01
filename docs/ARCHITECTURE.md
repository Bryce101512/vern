# VERN architecture

## The idea in one paragraph

VERN is one native library (`libvern.so`) started by Android's built-in
`NativeActivity`, so there is no Java code. OpenXR owns timing, tracking and the
display. Vulkan draws. Game rules live in code that knows nothing about either,
so the same rules can run on the headset, in tests, and later on a dedicated server.

## Folders

```
VERN/
  app/build.gradle.kts            Android build settings and dependencies
  app/signing/                    development signing key
  app/src/main/AndroidManifest.xml
  app/src/main/cpp/
    CMakeLists.txt                C++ and shader build
    core/                         maths, logging              (no dependencies)
    world/                        map geometry, baked light, solid boxes
    physics/                      rigid bodies and the walking capsule (Jolt)
    player/                       movement, hands, climbing, visible body
    audio/                        sound synthesis, 3D mixer, voice, AAudio device
    game/                         ties the above together, loose objects, online sync
    net/                          messages, WebSocket, TLS, and the server's shared world
    render/                       Vulkan renderer, and the list of things to draw
    xr/                           OpenXR session, head pose, controllers
    platform/                     Android entry point
    shaders/                      GLSL, compiled to SPIR-V during the build
  server/                         dedicated server (Linux)
  Dockerfile                      how Render builds it
  tests/                          tests that run on any computer
  scripts/                        install-and-run helpers
  docs/
  .github/workflows/              cloud APK build
```

`core`, `world`, `physics`, `player` and `game` never include Vulkan or OpenXR. That
is what makes `tests/test_game.cpp` possible: it plays the game with scripted hands.

Folder to add when its phase starts: `assets/`. `cmake/` downloads Jolt Physics 5.7.0 (MIT licence) and the
Opus voice codec 1.5.2 (BSD licence) at build time.

## One frame

1. `xrWaitFrame` sleeps until the headset wants a frame and gives the exact time it will be seen.
2. `xrLocateViews` predicts where each eye will be at that time. This prediction keeps latency low.
3. Controllers are read for the same moment. The game moves the player, steps physics
   and fills a list of shapes to draw.
4. The renderer draws both eyes in one pass and submits to the GPU.
5. `xrEndFrame` hands the image over. The headset makes a final correction for the newest head pose.

## How movement works

The headset reports positions relative to your real floor. The **rig** is the pose that
places that floor in Raven City. Sticks, snap turns and climbing all move the rig. A
collision capsule follows your real head; if something blocks it, your head may lean up
to 45 cm past it (so you can peek over cover) but never into a wall.

The body is estimated from three tracked points: head and two hands. Arms and legs are
solved as two-part limbs, and feet stay planted until a step is needed. It is drawn from
about 200 stretched copies of four simple shapes, in four GPU calls.

## How multiplayer works

Headsets connect to the server by encrypted WebSocket, so it works from any home network
and nobody's Wi-Fi hosts the game. Each headset sends its state 30 times a second and
receives a snapshot of everything 30 times a second.

- **You** are simulated by your own headset, so moving never waits for the network. The
  server ignores impossible moves.
- **Objects** are run by one side at a time. What you hold, throw or knock over is run by
  your headset and reported. Everything else is run by the server or another player and
  shown a tenth of a second in the past, which hides uneven delivery.
- **The server decides who controls what.** A hand beats a throw, and the first hand wins.
  A headset takes an object at once and gives it back if the server says someone was first.
- **Dropouts:** the server finishes your throw and keeps your player number for 30 seconds.

Known limits, to revisit before combat: WebSocket runs over TCP, so one lost packet delays
the next ones; hits will need a faster UDP transport, a host that supports it, and rewinding
for lag. There are no accounts.

**Rooms:** the server runs up to 24 separate worlds, one per six-digit code. A room exists
while someone is in it and for 40 seconds after. Codes never appear in the server's log.

## How the city works

`world/` builds everything in code at start-up: `terrain.cpp` (ground, river, hills, roads),
`buildings.cpp` (towers, buildings with rooms, halls, trees, cars), `city.cpp` (which
district has what) and `builder.cpp` (baked light, shared between cores, and map squares).

- **Map squares** are 48 m wide. Each has parts that are always drawn, parts drawn only within
  75 m, and cheaper stand-ins for further away. A building belongs to one square as a whole.
- **Each frame** `render/visible.cpp` keeps the squares either eye can see, nearest first.
- **Physics** holds all walls as one shared shape, so the server keeps a single copy for all rooms.
- Triangles in the whole map: about 870,000. Drawn at once: 40,000 to 225,000.

- **Resolution** (`render/resolution.h`) drops in small steps, to 68% at the lowest, when frames
  come late, and returns when there is time to spare.

Not in yet: hiding what is behind a building, and foveated rendering.

## How damage works

Every hard knock leaves a **dent**: a place, a direction and a depth, at most eight of them
(`game/damage.cpp`). Panels near a dent are drawn in pieces that follow the metal; engine power,
steering pull and flat tyres are worked out from the same dents. A dent is six bytes, so all players
see the same wreck. Smoke, dust, sparks and debris (`game/effects.cpp`) are made by each
headset from what it knows has happened, and drawn as cards in one GPU call.

## How the jeep works

- **Physics** (`physics/physics_world.cpp`, measurements in `physics/jeep_spec.h`): Jolt's wheeled vehicle with
  a spring, damper and tyre per wheel, four-wheel drive, a four-speed automatic gearbox and
  anti-roll bars. The body is hollow, so crates can ride in the back.
- **Steering** (`game/jeep.cpp`): each hand that grips the rim is followed around the wheel's
  centre, and the wheel turns by the average. Thirteen degrees at the wheel make one at the road. The
  inner front wheel turns more than the outer one, as on a real car. With no hand on it,
  the wheel pulls itself straight, harder at speed.
- **Sitting** fixes tracking space to the car, with your eyes at the seat's eye height.
  While you hold the wheel your drawn hands stay on the rim even if your real ones drift.
- **Online:** the driver's headset runs the car and reports it. Everyone aboard is sent relative to
  the car, so passengers sit still in their seats however fast it goes. Messages carry the
  sender's time, and the server moves the car on by however late each one is; otherwise
  uneven delivery would shake a passenger's view. Seats are first come, first served.

## How sound works

- **The mixer** runs on Android's audio thread and talks to the game only through lock-free
  queues. Each source reaches the two ears with its own delay, loudness and brightness.
- **Surroundings** are measured by one ray per frame: nearby walls raise the echo and set
  how late it arrives. Rays to each sound decide how much walls muffle it.
- **Every sound is synthesised** at start-up, so there are no audio files yet. Recordings
  can replace any of them in `SoundBank` later.
- **Shared sounds:** the headset that causes a knock, throw or climb plays it at once and
  sends it to the others. Footsteps come from each avatar's own feet.
- **Voice** is Opus at 24 kbit/s in 20 ms packets, sent only while you speak. Receivers
  collect 70 ms before playing and skip ahead after a stall.

## Choices already made for Quest 3

| Choice | Why |
|---|---|
| Multiview: one draw call covers both eyes | Roughly halves the CPU cost of drawing |
| 4x MSAA in on-chip memory, never written to RAM | Clean edges, cheap on a tile-based GPU |
| Single render pass, no full-screen effects | Each extra pass costs memory bandwidth, the scarcest resource |
| Reversed, infinite depth | No flickering surfaces across kilometre-sized maps |
| Sun shadows and ambient light baked per vertex | Good lighting at almost no run-time cost |
| Requests 90 Hz, accepts the default | 72 is the floor, 90 the goal |
| Viewport set every frame | Dynamic resolution can be added without rebuilding anything |

Foveated rendering is **not** in yet. It comes next if the headset cannot hold 90 frames
per second; the board shows the rate and the picture resolution in percent.

## Libraries planned for later phases

| Need | Choice | Phase |
|---|---|---|
| Physics, vehicles, ragdolls | Jolt Physics (**in use**) | 2 to 4 |
| Models, textures | glTF via cgltf; KTX2 with ASTC compression | 3 |
| Level of detail | meshoptimizer | 3 |
| Network transport | WebSocket over the system's TLS (**in use**); a UDP transport for combat | networking, 6 |
| Spatial sound | Our own mixer over AAudio (**in use**); Steam Audio if maps need more | 6 to 8 |
| Voice chat | Opus (**in use**) | networking |

All are open source. Licences and versions get checked again when each is added.

## One thing in the brief to decide

**Full Battlefield scale will not fit in a standalone headset.** Quest 3 has a
mobile chip that must draw two high-resolution views 72 to 90 times a second. Plan for small
matches first and raise the player count only when measurements allow it. The
large-battle feeling can come from distant simplified AI fights, smoke and sound.
Smoke should be layered particles and not true volumetrics, and bodycam lens
distortion should stay out of the headset view because it causes motion sickness.

## Roadmap

1. Foundation (done)
2. Player: hands, body, movement, grabbing (done)
3. Multiplayer, voice chat and sound (done), private rooms (done)
4. Jeep, crash damage and the bigger Raven City (done). **Next: measure on the headset**
5. More ground vehicles
6. Helicopter, then planes
7. Combat
8. Full multiplayer: teams and matches
9. Explosions, smoke, destruction, advanced audio
10. Optimisation pass (and measuring on the headset in every phase before it)
