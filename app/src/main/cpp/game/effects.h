// Smoke, dust, sparks and bits of debris. Only for show, so each headset makes
// its own from what it knows has happened.
#pragma once

#include <vector>

#include "../physics/physics_world.h"
#include "../render/draw_list.h"
#include "../world/surface.h"

namespace vern {

class Effects {
public:
    void update(float dt);
    void draw(DrawList& out, Vec3 eye) const;

    void crash(Vec3 at, float strength, const PhysicsWorld& physics);  // sparks, dust and flying parts
    void wheel(Vec3 ground, Vec3 velocity, Surface surface, float slip, float dt);
    void downwash(Vec3 ground, float height, float load, Surface surface, float dt);
    void blades(Vec3 hub, Quat turn, Paint paint, const PhysicsWorld& physics);  // coming off
    void exhaust(Vec3 at, Vec3 velocity, float load, float dt);
    void muzzle(Vec3 at, Vec3 along, float fire, float smoke);  // 1 is a rifle
    void barrel(Vec3 at, Vec3 velocity, float heat, float dt);  // smoke curling out after shooting
    void impact(Vec3 at, Vec3 normal, int what, float size);  // 0 wall, 1 metal, 2 ground, 3 water, 4 clothing
    void minigunHit(Vec3 at, Vec3 normal, int what);  // one of very many: a spout of dust and a flash
    void casing(Vec3 at, Vec3 velocity, bool shell, const PhysicsWorld& physics);
    void engineSmoke(Vec3 at, Vec3 velocity, float health, float dt);
    void sparks(Vec3 at, Vec3 direction, int count);
    void shatter(Vec3 at, int pieces, const PhysicsWorld& physics);  // glass
    void loosePart(Vec3 at, Quat turn, Vec3 half, Paint paint, const PhysicsWorld& physics);
    // effects_blast.cpp
    void explosion(Vec3 at, float size, bool fiery, Surface surface, const PhysicsWorld& physics);
    void backblast(Vec3 back, Vec3 along);
    void cannon(Vec3 at, Vec3 along, Surface below, const PhysicsWorld& physics);  // dust thrown up under the muzzle, smoke ahead
    void emptyShell(Vec3 at, Vec3 velocity, float floor);
    void rocketTrail(Vec3 from, Vec3 to, float* since);
    void cloud(Vec3 at, float strength, float age);  // call every frame for each
    void clearClouds() { clouds_.clear(); }
    float smokeAt(Vec3 eye) const;                   // 0 clear, 1 right inside
    size_t count() const { return puffs_.size() + bits_.size(); }

private:
    struct Particle {
        Vec3 position, velocity;
        float size, grow, age, life, rise, drag;
        float r, g, b, density;
        float turn, spin, seed, stretch;
        bool glow;
        uint8_t flame;       // 0 no, 85 a tongue of fire, 170 a star of it
        float soft = 0.12f;  // seconds to appear
    };
    struct Bit {  // a piece of metal, glass or rubber
        Vec3 position, velocity, half, axis;
        float angle, spin, ground, age, life;
        Paint paint;
    };
    struct Cloud { Vec3 at; float strength, age; };
    static constexpr float kCloud = 4.2f;
    void add(const Particle& p);
    void addClouds(std::vector<Particle>* out, Vec3 eye) const;
    void flying(Vec3 at, Vec3 velocity, Vec3 half, float ground, float life, Paint paint);
    float random() { dice_ = dice_ * 1664525u + 1013904223u; return float(dice_ >> 8) / 16777216.0f; }
    float range(float lo, float hi) { return lo + (hi - lo) * random(); }
    Vec3 scatter(float amount) { return {range(-amount, amount), range(-amount, amount), range(-amount, amount)}; }
    bool often(float perSecond, float dt) { return random() < perSecond * dt; }

    std::vector<Particle> puffs_;
    std::vector<Bit> bits_;
    std::vector<Cloud> clouds_;
    uint32_t dice_ = 4242;
};

}  // namespace vern
