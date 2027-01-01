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
    void add(const Particle& p);
    float random() { dice_ = dice_ * 1664525u + 1013904223u; return float(dice_ >> 8) / 16777216.0f; }
    float range(float lo, float hi) { return lo + (hi - lo) * random(); }
    Vec3 scatter(float amount) { return {range(-amount, amount), range(-amount, amount), range(-amount, amount)}; }
    bool often(float perSecond, float dt) { return random() < perSecond * dt; }

    std::vector<Particle> puffs_;
    std::vector<Bit> bits_;
    uint32_t dice_ = 4242;
};

}  // namespace vern
