// Everything that moves is drawn as stretched copies of a few simple shapes.
// Game code fills a DrawList each frame; the renderer turns it into a handful
// of GPU calls. No Vulkan here, so game code stays testable off-headset.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "../core/math.h"
#include "../physics/car_model.h"
#include "../world/scene.h"
#include "gear.h"
#include "models.h"
#include "person_rig.h"
#include "smoke.h"

namespace vern {

// All shapes fill the cube from -1 to 1 before stretching.
enum class Shape : uint8_t { Cube, RoundedBox, Sphere, Cylinder, Count };

// 56 bytes, read directly by shaders/object.vert.
struct Instance {
    float rows[3][4];
    uint8_t color[4];
    uint8_t surface[4];  // lamp light, sky seen, material, taper (width at +Y end / width at -Y end)
};
static_assert(sizeof(Instance) == 56);

// Soft dark patch that ties an object to the ground. 32 bytes.
struct ContactShadow {
    float center[3];
    float radiusX;
    float axis[2];   // direction of the X radius on the ground (x, z)
    float radiusZ;   // less than nothing: under something with corners, like a car, and dark right up to its sides
    float strength;
};
static_assert(sizeof(ContactShadow) == 32);

// A small ball of smoke or dust, or a card of light or fire that always faces the viewer. 32 bytes.
struct Puff {
    float center[3];
    float size;
    uint8_t color[4];   // linear colour, density
    uint8_t shape[4];   // rotation, kind (0 smoke, 85 flame, 170 star of fire, 255 light), seed, stretch
    int8_t plane[4] = {};  // the way out of the surface it comes from, into which it fades
    float above = -1;      // metres from there to its middle; less than nothing if there is no such surface
};
static_assert(sizeof(Puff) == 32);
static_assert(kCarParts == size_t(kVehicleParts));

struct Paint {
    float r = 0.5f, g = 0.5f, b = 0.5f;  // linear
    Material material = Material::Plain;
};

// How one copy of a detailed model is painted.
struct Coat {
    Vec3 paint{1, 1, 1};      // for the parts that take the colour of whoever owns it
    uint8_t camouflage = 0;   // 0 plain, 1 small blotches for cloth, 2 large ones for vehicles
    float burnt = 0;
};

// The hour: which sky (render/sky_light.h), how much of a night it is, and how far the street lamps are up.
struct Daylight {
    int hour = 1;  // morning, day, evening, night
    float night = 0, lamps = 0;
    float fog = 0;  // mist near the ground, 0 to 1
};

// A flashlight or a headlight. It really lights what it shines on.
struct SpotLight {
    Vec3 from, along;
    Vec3 color{9, 9.3f, 10};
    float reach = 45;      // metres
    float halfAngle = 0.30f;
};

// A vehicle whose metal crumples (render/gear.h), as bent as it is now.
struct CarDraw {
    Vehicle model = Vehicle::Hatch;
    uint8_t slot = 0;        // each car on the map keeps its own, so an unchanged shape need not be sent again
    const SoftBody* metal = nullptr;
    Pose pose;
    float lamp = 0, ambient = 1;
    Vec3 paint{1, 1, 1};
    float burnt = 0;
    float shine[kCarParts] = {};   // lamps that are lit
    bool hidden[kCarParts] = {};
};

// Where one of a person's bones has taken the cloth and skin around it: three rows.
struct BoneMatrix { float rows[3][4]; };

struct PersonDraw {
    BoneMatrix bones[kBones];
    Vec3 centre;              // for leaving out people who are not in view
    Coat coat;                // camouflage: the side he is on
    float lamp = 0, ambient = 1;
    bool shown[kPersonParts] = {true, true, true};
    uint8_t lod[kPersonParts] = {};
};

struct DrawList {
    static constexpr size_t kMaxPeople = 16;
    static constexpr size_t kMaxCars = 12;
    static constexpr size_t kCageNodes = 512;  // of one car at most; NODES in shaders/metal.glsl
    static constexpr size_t kMaxInstances = 6144;
    static constexpr size_t kMaxShadows = 128;
    static constexpr size_t kMaxPuffs = 480;

    std::vector<Instance> shapes[size_t(Shape::Count)];
    std::vector<Instance> models[kModels][kLods];
    std::vector<Instance> gear[kGears][kLods];
    std::vector<Instance> letters;  // see text.h
    std::vector<PersonDraw> people;
    std::vector<ContactShadow> shadows;
    std::vector<Puff> puffs;  // furthest first
    std::vector<SmokeVolume> volumes;  // larger clouds, each with a grid of its own, and what they are made of
    std::vector<SmokeParcel> parcels;
    std::vector<CarDraw> cars;
    static constexpr size_t kMaxLights = 6;
    std::vector<SpotLight> lights;
    Daylight day;
    // What a telescopic sight shows, drawn into its eyepiece. Off when nobody looks through one.
    struct Scope { bool on = false; Pose from; float halfAngle = 0.052f; } scope;
    // For whatever is added next. The sun finds its own way, with shadows; these are
    // the light of lamps, and how much of the sky is seen from there.
    float lamp = 0, ambient = 0.9f;
    float hurt = 0, dark = 0;  // 0 to 1: red edges, and everything fading out
    Vec3 eye;              // where it will be seen from, for leaving out what is too small to see
    Pose space;            // everything added is placed relative to this

    void clear() {
        for (auto& s : shapes) s.clear();
        for (auto& m : models) for (auto& lod : m) lod.clear();
        for (auto& g : gear) for (auto& lod : g) lod.clear();
        letters.clear();
        people.clear();
        shadows.clear();
        puffs.clear();
        volumes.clear();
        parcels.clear();
        cars.clear();
        lights.clear();
        scope.on = false;
        space = {};
    }

    // x, y and z are the half-size axes of the stretched shape, in world space.
    void add(Shape shape, Vec3 center, Vec3 x, Vec3 y, Vec3 z, Paint p, float taper = 1.0f) {
        center = space.position + rotate(space.rotation, center);
        x = rotate(space.rotation, x);
        y = rotate(space.rotation, y);
        z = rotate(space.rotation, z);
        const auto byte = [](float v) { return uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f); };
        Instance i{{{x.x, y.x, z.x, center.x}, {x.y, y.y, z.y, center.y}, {x.z, y.z, z.z, center.z}},
                   {byte(p.r), byte(p.g), byte(p.b), 255},
                   {byte(lamp), byte(ambient), uint8_t(p.material), byte(taper)}};
        shapes[size_t(shape)].push_back(i);
    }
    void add(Shape shape, Pose pose, Vec3 half, Paint p, float taper = 1.0f) {
        add(shape, pose.position, rotate(pose.rotation, {half.x, 0, 0}), rotate(pose.rotation, {0, half.y, 0}),
            rotate(pose.rotation, {0, 0, half.z}), p, taper);
    }
    // One letter: its square has x and y as half its sides and looks along z.
    void letter(uint8_t which, Vec3 center, Vec3 x, Vec3 y, Vec3 z, Paint p) {
        center = space.position + rotate(space.rotation, center);
        x = rotate(space.rotation, x); y = rotate(space.rotation, y); z = rotate(space.rotation, z);
        const auto byte = [](float v) { return uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f); };
        letters.push_back({{{x.x, y.x, z.x, center.x}, {x.y, y.y, z.y, center.y}, {x.z, y.z, z.z, center.z}},
                           {byte(p.r), byte(p.g), byte(p.b), which}, {byte(lamp), byte(ambient), uint8_t(p.material), 0}});
    }
    // How far away something looks: nearer through a telescopic sight.
    float nearness(Vec3 world) const {
        const Vec3 way = world - eye;
        const float far = length(way);
        return scope.on && dot(way, rotate(scope.from.rotation, {0, 0, -1})) > far * 0.985f ? far * 0.25f : far;
    }
    // Which version of a model to draw: what matters is how large it looks. Cars are smooth, so they get by with less.
    static constexpr float kCarFine = 0.5f;
    static int lodFor(float far, float radius) { return far < 1.5f + radius * 7.0f ? 0 : far < 5.0f + radius * 26.0f ? 1 : 2; }
    int lodOf(Model m, Vec3 world) const { return lodFor(nearness(world), kModelRadius[int(m)]); }
    static Instance copyAt(Pose at, const Coat& coat, Vec3 scale, float lamp, float ambient) {
        const Vec3 x = rotate(at.rotation, {scale.x, 0, 0}), y = rotate(at.rotation, {0, scale.y, 0}), z = rotate(at.rotation, {0, 0, scale.z});
        const auto byte = [](float v) { return uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f); };
        return {{{x.x, y.x, z.x, at.position.x}, {x.y, y.y, z.y, at.position.y}, {x.z, y.z, z.z, at.position.z}},
                {byte(coat.paint.x), byte(coat.paint.y), byte(coat.paint.z), coat.camouflage},
                {byte(lamp), byte(ambient), byte(coat.burnt), 0}};
    }
    void model(Model m, Pose at, const Coat& coat = {}, int lod = -1, Vec3 scale = {1, 1, 1}) {
        at = space * at;
        models[int(m)][lod < 0 ? lodOf(m, at.position) : lod].push_back(copyAt(at, coat, scale, lamp, ambient));
    }
    void model(Gear g, Pose at, const Coat& coat = {}, int lod = -1, Vec3 scale = {1, 1, 1}) {
        at = space * at;
        gear[int(g)][lod < 0 ? lodFor(nearness(at.position), kGearRadius[int(g)]) : lod].push_back(copyAt(at, coat, scale, lamp, ambient));
    }
    void ball(Vec3 c, float r, Paint p) { add(Shape::Sphere, c, {r, 0, 0}, {0, r, 0}, {0, 0, r}, p); }

    // Tapered limb from a (radius ra) to b (radius rb), with round ends.
    void limb(Vec3 a, Vec3 b, float ra, float rb, Paint p, bool roundA = true, bool roundB = true) {
        if (roundA) ball(a, ra, p);
        if (roundB) ball(b, rb, p);
        if (rb > ra) { std::swap(a, b); std::swap(ra, rb); }
        const Vec3 half = (b - a) * 0.5f;
        if (length(half) < 1e-4f) return;
        const Vec3 up = normalize(half);
        const Vec3 x = normalize(cross(std::fabs(up.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, up));
        add(Shape::Cylinder, (a + b) * 0.5f, x * ra, half, cross(x, up) * ra, p, rb / ra);
    }
    void shadow(Vec3 ground, float rx, float rz, Vec3 axis, float strength, bool boxy = false) {
        if (strength > 0.01f) shadows.push_back({{ground.x, ground.y, ground.z}, rx, {axis.x, axis.z}, boxy ? -rz : rz, strength});
    }
};

}  // namespace vern
