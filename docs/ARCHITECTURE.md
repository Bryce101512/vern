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
    game/                         ties the above together, owns loose objects
    render/                       Vulkan renderer, and the list of things to draw
    xr/                           OpenXR session, head pose, controllers
    platform/                     Android entry point
    shaders/                      GLSL, compiled to SPIR-V during the build
  tests/                          tests that run on any computer
  scripts/                        install-and-run helpers
  docs/
  .github/workflows/              cloud APK build
```

`core`, `world`, `physics`, `player` and `game` never include Vulkan or OpenXR. That
is what makes `tests/test_game.cpp` possible: it plays the game with scripted hands.

Folders to add when their phase starts: `audio/`, `net/`, `assets/` and a top-level
`server/`. `cmake/jolt.cmake` downloads Jolt Physics 5.7.0 (MIT licence) at build time.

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

Foveated rendering, dynamic resolution, level of detail and culling are **not**
in yet. One block of about 72,000 triangles does not need them. They belong with
the real map in Phase 3, when there is something to measure.

## Libraries planned for later phases

| Need | Choice | Phase |
|---|---|---|
| Physics, vehicles, ragdolls | Jolt Physics (**in use**) | 2 to 4 |
| Models, textures | glTF via cgltf; KTX2 with ASTC compression | 3 |
| Level of detail | meshoptimizer | 3 |
| Network transport | ENet first, behind our own interface, so an encrypted transport can replace it | networking |
| Spatial sound | Steam Audio, with Oboe for output | 6 to 8 |
| Voice chat | Opus | networking |

All are open source. Licences and versions get checked again when each is added.

## Two things in the brief to decide

**Networking should move earlier.** The brief puts multiplayer vehicles in Phase 4
and combat in Phase 6, but networking in Phase 7. Server-authoritative movement,
vehicles and hits are hard to add afterwards. Recommendation: build a two-player
prototype (head and hands only) straight after Phase 2, and network each system
as it is made.

**Full Battlefield scale will not fit in a standalone headset.** Quest 3 has a
mobile chip that must draw two high-resolution views 72 to 90 times a second. Plan for small
matches first and raise the player count only when measurements allow it. The
large-battle feeling can come from distant simplified AI fights, smoke and sound.
Smoke should be layered particles and not true volumetrics, and bodycam lens
distortion should stay out of the headset view because it causes motion sickness.

## Roadmap

1. Foundation (done)
2. **Player: hands, body, movement, grabbing (this stage)**
3. *Recommended insert: two-player networking prototype*
4. Raven City map, streaming, level of detail, foveation
5. Jeep, then other ground vehicles
6. Helicopter, then planes
7. Combat
8. Full multiplayer: teams, voice, matches, dedicated server
9. Explosions, smoke, destruction, advanced audio
10. Optimisation pass (and measuring on the headset in every phase before it)
