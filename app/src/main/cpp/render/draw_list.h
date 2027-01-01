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
#include "models.h"

namespace vern {

// All shapes fill the cube from -1 to 1 before stretching.
enum class Shape : uint8_t { Cube, RoundedBox, Sphere, Cylinder, Count };

// 56 bytes, read directly by shaders/object.vert.
struct Instance {
    float rows[3][4];
    uint8_t color[4];
    uint8_t surface[4];  // sun visibility, ambient, material, taper (width at +Y end / width at -Y end)
};
static_assert(sizeof(Instance) == 56);

// Soft dark patch that ties an object to the ground. 32 bytes.
struct ContactShadow {
    float center[3];
    float radiusX;
    float axis[2];   // direction of the X radius on the ground (x, z)
    float radiusZ;
    float strength;
};
static_assert(sizeof(ContactShadow) == 32);

// A card of smoke, dust or light that always faces the viewer. 24 bytes.
struct Puff {
    float center[3];
    float size;
    uint8_t color[4];   // linear colour, density
    uint8_t shape[4];   // rotation, kind (0 smoke, 85 flame, 170 star of fire, 255 light), seed, stretch
};
static_assert(sizeof(Puff) == 24);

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

// A car's bodywork: one of the meshes in physics/car_model.h, as bent as it is now.
struct CarDraw {
    uint8_t model = 0;       // 0 jeep, 1 sedan, 2 helicopter
    uint8_t slot = 0;        // each car on the map keeps its own, so an unchanged shape need not be sent again
    uint32_t version = 0;
    const std::vector<Vertex>* vertices = nullptr;
    Pose pose;
    float sun = 1, ambient = 1;
    Paint paints[kCarParts];
    bool hidden[kCarParts] = {};
};

struct DrawList {
    static constexpr size_t kMaxCars = 12;
    static constexpr size_t kCarVertices = 4096;
    static constexpr size_t kMaxInstances = 6144;
    static constexpr size_t kMaxShadows = 128;
    static constexpr size_t kMaxPuffs = 480;

    std::vector<Instance> shapes[size_t(Shape::Count)];
    std::vector<Instance> models[kModels][kLods];
    std::vector<ContactShadow> shadows;
    std::vector<Puff> puffs;  // furthest first
    std::vector<CarDraw> cars;
    float sun = 1.0f;      // light applied to whatever is added next
    float ambient = 0.9f;
    float hurt = 0, dark = 0;  // 0 to 1: red edges, and everything fading out
    float smoke = 0;       // 0 to 1: your head is inside a cloud of it
    Vec3 eye;              // where it will be seen from, for leaving out what is too small to see
    Pose space;            // everything added is placed relative to this

    void clear() {
        for (auto& s : shapes) s.clear();
        for (auto& m : models) for (auto& lod : m) lod.clear();
        shadows.clear();
        puffs.clear();
        cars.clear();
        space = {};
        smoke = 0;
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
                   {byte(sun), byte(ambient), uint8_t(p.material), byte(taper)}};
        shapes[size_t(shape)].push_back(i);
    }
    void add(Shape shape, Pose pose, Vec3 half, Paint p, float taper = 1.0f) {
        add(shape, pose.position, rotate(pose.rotation, {half.x, 0, 0}), rotate(pose.rotation, {0, half.y, 0}),
            rotate(pose.rotation, {0, 0, half.z}), p, taper);
    }
    // Which version of a model to draw: what matters is how large it looks.
    int lodOf(Model m, Vec3 world) const {
        const float far = length(world - eye), r = kModelRadius[int(m)];
        return far < 1.5f + r * 7.0f ? 0 : far < 5.0f + r * 26.0f ? 1 : 2;
    }
    void model(Model m, Pose at, const Coat& coat = {}, int lod = -1, Vec3 scale = {1, 1, 1}) {
        at = space * at;
        if (lod < 0) lod = lodOf(m, at.position);
        const Vec3 x = rotate(at.rotation, {scale.x, 0, 0}), y = rotate(at.rotation, {0, scale.y, 0}), z = rotate(at.rotation, {0, 0, scale.z});
        const auto byte = [](float v) { return uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f); };
        models[int(m)][lod].push_back({{{x.x, y.x, z.x, at.position.x}, {x.y, y.y, z.y, at.position.y}, {x.z, y.z, z.z, at.position.z}},
                                       {byte(coat.paint.x), byte(coat.paint.y), byte(coat.paint.z), coat.camouflage},
                                       {byte(sun), byte(ambient), byte(coat.burnt), 0}});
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
    void shadow(Vec3 ground, float rx, float rz, Vec3 axis, float strength) {
        if (strength > 0.01f) shadows.push_back({{ground.x, ground.y, ground.z}, rx, {axis.x, axis.z}, rz, strength});
    }
};

}  // namespace vern
