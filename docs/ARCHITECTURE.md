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
    audio/                        sound synthesis, gun recordings, 3D mixer, voice, AAudio device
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
  tools/                          make the models, pictures and sounds that are in render/ and audio/ (not needed to build the app)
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
solved as two-part limbs, and feet stay planted until a step is needed. The soldier is one human figure whose
skin follows 49 bones (`render/person_rig.h`, `shaders/person.vert`), in three levels of detail.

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

## How it is lit and drawn

Light is worked out the way it behaves, not painted on (`shaders/light.glsl`): every surface has a colour, a roughness and a share of metal.

- **The hour** (`render/sky_light.h`, made by `tools/textures/sky.py` from a photographed sky) gives the sun, the light from the rest of the sky, what shiny things
  mirror, the haze and the camera's exposure.
- **Shadows** come from three maps (`render/shadow_maps.cpp`): a sharp one around you that is only redrawn when you have walked nine metres, one of the whole
  city for each hour, and one for everything that moves, redrawn every frame.
- **Pictures** are packed for the headset's GPU (ASTC). `surfaces_*.vtex` has 36 materials for the city; `gear_*.vtex` covers guns, soldiers, trees and street furniture,
  each with a colour, a slope, and crevices, roughness and metal in one. They are mapped straight from the library file, so nothing is unpacked at start-up.
- **Trees and furniture** (`world/furniture.cpp`) are copies of a few models in a buffer of their own, in three levels of detail. Leaves cover part of a pixel at their edges, sway, and let
  sunlight through from behind.
- **Vehicles** (`render/vehicles.bin`, made by `tools/gear`): smooth shapes worked out from formulas, covered with pictures of their own, in three levels of detail. Car paint is
  separate from the picture, so one car comes in many colours. The helicopter's windows are drawn last, as thin glass.
- **Lettering** (`render/text.cpp`, `tools/font`): one small square for each letter. The picture of the letters says how far each point is from a letter's edge, so they stay sharp
  at any size. Displays, the menu and the keypad share their look through `game/displays.h`.
- **Lamps**: street lamps and ceiling lights are baked into the map; flashlights and headlights are worked out for each pixel, six at most.

## How damage works

Each car's bodywork is a **cage** of 300 to 450 points joined by 1,300 to 2,300 beams
(`physics/car_model.cpp`), the idea BeamNG uses. A beam holds its length up to a certain force and
beyond that gives way for good.

- **Only while crashing.** Otherwise the cage sleeps and costs nothing: the car is an ordinary rigid
  body. A hit faster than 1.4 m/s wakes it (`physics/soft_body.cpp`), and only the third of the car
  around the hit is worked out, ten small steps a frame. It sleeps again once the metal is still.
- **The metal does the stopping.** The rigid contact is switched off and the force in the beams slows
  the cabin. Two crumpling cars share one force between them.
- **Afterwards** the boxes the physics uses are refitted to the crushed shape.
- **Drawing:** the headset's GPU moves every corner of the sheet metal along with the four nearest points (`shaders/metal.glsl`), and gives strained metal
  flat folds and chipped paint. Only the places of the points are sent, and only when they have changed.
- **Consequences** (engine, steering pull, tyres, broken glass, lost bumpers) are read from the shape.
- **Online:** the headset running a car works out its crash and sends the shape, about 1 KB, up to eight
  times a second while it changes. A parked car is taken over just before it is hit, so one headset
  works out both sides. The server keeps the shapes for people who join later.

On the development PC one crashing car takes about 0.3 ms a frame and two about 0.7, with peaks up to
about 1.5. A Quest 3 has not been measured yet; the board shows its figure.

Smoke, dust, sparks and debris (`game/effects.cpp`) are made by each
headset from what it knows has happened.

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

## How shooting works

- **Guns** (`game/gun_spec.cpp`) are a table of numbers and a few shapes. `game/game_guns.cpp` does the handling: a held gun is
  placed exactly in the hand every frame, so it never lags, and passes through things while held.
- **Bullets** fly at real speeds and drop. Each frame tests the stretch flown against the map, cars, loose things, the
  steel plates and other players' heads, trunks and legs.
- **Fire and smoke** (`Effects::muzzle`, `Effects::barrel`): a star and a jet of flame live for two to four frames. The smoke thrown
  forward is real smoke (next but one section); only the threads from a barrel that is still hot are small balls.
- **Online:** a shot is one 21-byte message with a seed, from which everyone works out the same pellets, tracers and
  holes. The shooter's headset says what it hit, where it saw it. The server checks that the shooter has that gun, that
  it cannot fire that fast, and that there is no wall between, and only then takes health away.
- **Health** is kept by the server. Hurt and knocked-out views are a tint in the shaders (`withMood` in `frame.glsl`).

## How explosions work

`game/blast.h` holds the numbers and the effect on objects, and is shared with the server. A grenade is an
ordinary prop, so throwing, bouncing, handing over and smoothing all come from the prop code. Its state byte
says how far along it is (on the chest, pin in, pin out, lit, smoking). Each player owns three of them; unused
ones wait out of sight. The thrower's headset moves it and the **server** runs the fuse and decides the blast.

A rocket is a shot like any other: every headset flies its own copy. The one who fired it reports where it
ended, and `net/server_blasts.cpp` checks that such a rocket was fired and could have got there.

A blast is one small message. The server works out who is hurt (distance, and whether they are in view) and
pushes whatever nobody is running; each headset pushes and dents what it runs itself. Cars are bent in one go
by `PhysicsWorld::dent` instead of by the crash simulation, which keeps an explosion cheap. The cloud of a smoke
grenade is worked out from its age alone, so it is the same on every headset and nobody sees through a cloud that blinds someone else.

## How smoke works

Smoke has no pictures of smoke in it. It is air with a thickness, a colour and a temperature at every point.

1. **Moving** (`game/smoke.cpp`, on the processor). A cloud is 20 to 56 parcels of air. The wind and its eddies carry them, they rise while they are
   warm, take in the air around them, roll over, thin out, flatten on the ground and slide along walls. Seven kinds differ only in a row of numbers:
   guns, explosions, engines, flames, burning oil, dust, and smoke grenades. An explosion also sends up a ring of air that rolls them over; a rotor blows them away.
2. **Sharing out the detail** (`render/smoke_plan.cpp`). The clouds that fill most of the view get grids of small cells, finer where they are close, about 420,000 cells
   in all and fewer when the headset is busy. What is small or far away is drawn as single balls instead, and fades from one to the other.
3. **On the graphics chip** (`render/smoke_renderer.cpp`), before the picture is drawn: `smoke_fill.comp` fills the grids with the parcels, whose lumps come from a block of noise;
   `smoke_light.comp` works out how much sun, sky, fire and lamp light reaches each part through the rest; `smoke_shade.comp` makes its shadow;
   `smoke_march.comp` looks through everything along a line for every four pixels, for each eye from its own place.
4. **Seeing it** (`smoke_seen.glsl`). That leaves a small picture of how much light and how much hiding there is, and at what distance. Every shader looks into it with the
   distance of what it is drawing, so anything can be in front of smoke, behind it or halfway in, with no edges, and no smoke has to be blended over the picture many times.

Mist (`fog.comp`) is a layer on the ground that drifts about in banks. It is looked through in the same way, more coarsely, with a look into the shadow maps at each step: that makes the
shafts of sunlight between houses. How misty it is depends on the hour (`kFog` in `game/game_parts.cpp`).

## How matches work

- **The rules** (`net/match.cpp`) know only who stands where. The server runs them and sends the result with every snapshot: owner and
  progress of each flag, score, time. Places and numbers are in `game/match_spec.h`.
- **Getting up:** the server counts up `yourLife` whenever you have to go to your spawn. Your headset moves you there and the server checks it is a
  place your side holds. It hands you two free guns (`gifts`), which your headset puts on your body.
- **On screen:** `game/game_match.cpp`, all drawn from that same snapshot.
- **Test bots** (`net/server_bots.cpp`) fill empty players' places on the server and are sent like players, so headsets need not know about them. They
  find their way on a grid made from the map (`net/nav_grid.cpp`), see only what is in front of them, need about a second to react, and miss a lot.
  Seven of them cost the server about 0.02 ms a step. `kTestBots = false` removes them.

## How the tank works

The hull is one more car model for physics, with armour instead of metal that bends. It weighs 6.5 tonnes there, because
solvers dislike very heavy things beside very light ones.

There is no gearbox: each track has a speed it is asked to run at, and `TankController` in `physics/physics_world.cpp`
pushes the hull towards it as hard as the track grips. `Tank::driveWith` turns the two levers into a speed and a turn, and lets
both build up and die away. Hands tremble and are never level, so the levers are smoothed and a small difference between them counts as none.

Its crew sits inside. The windows are real openings in the model, so the world outside is simply there, in full depth.

Two people share it. The driver's headset runs the hull, as with the jeep. The gunner's headset says where
the turret points, and the server puts both halves into one `TankNet`. Everyone in the turret is positioned in
the turret's own space (`seatFrame` in `game/seats.h`), so they turn with it exactly.

Empty cars do not collide with a moving tank. `PhysicsWorld::flatten` presses their metal down under the
tracks instead, and gives the tank a jolt. That is cheaper than a crash and never leaves it stuck on a roof.

## How the detailed models work

`tools/gear` turns very detailed shapes into ones a headset can draw, and keeps the lost detail in pictures. The results are in the repository
(`render/gear.bin`, `render/soldier.bin`, `render/vehicles.bin`, `render/gear_*.vtex`), so nobody needs Python to build the game.

- Every model comes in three versions: near, middling and far. `DrawList::model` picks by how large it will look; the renderer leaves out copies that neither eye sees.
- Three pictures cover each: its colour, the slope of its surface, and how deep in a crevice, how rough and how metallic each point is. `shaders/finish.glsl` adds what the
  game decides, such as paint and camouflage, and the light.
- The light of the small lamps inside the tank and the helicopter is baked into their pictures.
- `tools/models` only makes the glass of the gun sights and the laser beam, which need no pictures.

## How the helicopter works

- **Flight** (`physics/helicopter.cpp`) is plain arithmetic on speeds: lift along the mast, drag in three directions,
  a cushion near the ground, extra lift once moving, a rotor that needs the engine or rushing air to keep turning.
  The stick sets how fast it rolls and pitches; in training mode, how far it leans. Measurements are in `physics/heli_spec.h`.
- **Controls** (`game/helicopter.cpp`): a hand on the stick or lever has full say; in training
  mode, whatever nobody holds is steered toward standing still at the same height. `game/game_heli.cpp` ties it together and feels with rays for
  walls in the way of the blades.
- **Body:** the same cage and sheet metal as the cars, with a braced boom and skids that bend in a hard landing.
- **Online:** seats 5 to 8 (`game/seats.h`) belong to it, and it is shared exactly like the jeep. The server flies it down if
  the pilot is cut off.

## How sound works

- **The mixer** runs on Android's audio thread and talks to the game only through lock-free
  queues. Each source reaches the two ears with its own delay, loudness and brightness.
- **Surroundings** are measured by one ray per frame: nearby walls raise the echo and set
  how late it arrives. Rays to each sound decide how much walls muffle it. Gunshots are recorded dry and get
  their echo here: a slap from the nearest walls, four later ones from further along, then a wash. In a field, nothing.
- **Guns are recordings** of real ones, each shot mixed from three microphones by `tools/gun_recordings.py` into
  `audio/recordings.bin` (1.9 MB), which `recordings.S` builds into the program. The miniguns start a recorded rifle
  shot fifty times a second, and while they fire close by, everything else is turned down, voices too.
- **Every other sound is synthesised** at start-up. Recordings can replace any of them in `SoundBank`.
- **Shared sounds:** the headset that causes a knock, throw or climb plays it at once and
  sends it to the others. Footsteps come from each avatar's own feet.
- **Voice** is Opus at 24 kbit/s in 20 ms packets, sent only while you speak. Receivers
  collect 70 ms before playing and skip ahead after a stall.

## Choices already made for Quest 3

| Choice | Why |
|---|---|
| Multiview: one draw call covers both eyes | Roughly halves the CPU cost of drawing |
| 4x MSAA in on-chip memory, never written to RAM | Clean edges, cheap on a tile-based GPU |
| Single render pass, no full-screen effects | Each extra pass costs memory bandwidth, the scarcest resource. Smoke is worked out beforehand, and small |
| Reversed, infinite depth | No flickering surfaces across kilometre-sized maps |
| The sun's shadows of the city are kept until you have moved on; only what moves is drawn again each frame | Sharp shadows at a small cost |
| Requests 90 Hz, accepts the default | 72 is the floor, 90 the goal |
| Viewport set every frame | Dynamic resolution can be added without rebuilding anything |

Foveated rendering is **not** in yet. It comes next if the headset cannot hold 90 frames
per second; the board shows the rate and the picture resolution in percent.

## Libraries planned for later phases

| Need | Choice | Phase |
|---|---|---|
| Physics, vehicles, ragdolls | Jolt Physics (**in use**) | 2 to 4 |
| Network transport | WebSocket over the system's TLS (**in use**); a UDP transport for combat | networking, 6 |
| Spatial sound | Our own mixer over AAudio (**in use**); Steam Audio if maps need more | 6 to 8 |
| Voice chat | Opus (**in use**) | networking |

All are open source. Licences and versions get checked again when each is added.

## One thing in the brief to decide

**Full Battlefield scale will not fit in a standalone headset.** Quest 3 has a
mobile chip that must draw two high-resolution views 72 to 90 times a second. Plan for small
matches first and raise the player count only when measurements allow it. The
large-battle feeling can come from distant simplified AI fights, smoke and sound.
Bodycam lens distortion should stay out of the headset view because it causes motion sickness.

## Roadmap

1. Foundation (done)
2. Player: hands, body, movement, grabbing (done)
3. Multiplayer, voice chat and sound (done), private rooms (done)
4. Jeep, crash damage and the bigger Raven City (done). **Next: measure on the headset**
5. More ground vehicles
6. Helicopter, then planes
7. Combat (guns done)
8. Full multiplayer: teams and matches (done)
9. Explosions, tank, smoke (done), clouds and weather, destruction
10. Optimisation pass (and measuring on the headset in every phase before it)
