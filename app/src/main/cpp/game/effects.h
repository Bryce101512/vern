// Smoke, dust, sparks and bits of debris. Only for show, so each headset makes
// its own from what it knows has happened. Everything larger than a hand is real
// smoke (smoke.h); what is small or over in a moment is a ball or a card (Puff).
#pragma once

#include <vector>

#include "../physics/physics_world.h"
#include "../render/draw_list.h"
#include "../world/surface.h"
#include "smoke.h"

namespace vern {

class Effects {
public:
    static constexpr int kSmokeCells = 420000;  // how finely smoke is worked out when there is time for it

    void update(float dt, const PhysicsWorld* physics = nullptr);
    void draw(DrawList& out, Vec3 eye, float dt = 1.0f / 72, int cells = kSmokeCells);

    void crash(Vec3 at, float strength, const PhysicsWorld& physics);  // sparks, dust and flying parts
    void wheel(Vec3 ground, Vec3 velocity, Surface surface, float slip, float dt);
    void downwash(Vec3 ground, float height, float load, Surface surface, float dt);
    void rotor(Vec3 hub, float reach, float speed) { smoke_.blow(hub, reach, speed); }  // the air it drives down takes smoke along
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
    void clearClouds() { smoke_.clearThick(); }
    size_t count() const { return puffs_.size() + bits_.size() + smoke_.parcels(); }

private:
    struct Particle {
        Vec3 position, velocity;
        float size, grow, age, life, rise, drag;
        float r, g, b, density;
        float turn, spin, seed, stretch;
        bool glow;
        uint8_t flame;       // 0 no, 85 a tongue of fire, 170 a star of it
        float soft = 0.12f;  // seconds to appear
        Vec3 out;            // the way out of the surface it comes from, if there is one,
        float from = 0;      // and how far that lies along it
    };
    struct Bit {  // a piece of metal, glass or rubber
        Vec3 position, velocity, half, axis;
        float angle, spin, ground, age, life;
        Paint paint;
    };
    void add(const Particle& p);
    float groundUnder(Vec3 at) const;
    Smoke::Cloud& dust(Vec3 at, Surface surface, float within);  // the cloud that is already being thrown up here, or a new one
    void flying(Vec3 at, Vec3 velocity, Vec3 half, float ground, float life, Paint paint);
    float random() { dice_ = dice_ * 1664525u + 1013904223u; return float(dice_ >> 8) / 16777216.0f; }
    float range(float lo, float hi) { return lo + (hi - lo) * random(); }
    Vec3 scatter(float amount) { return {range(-amount, amount), range(-amount, amount), range(-amount, amount)}; }
    bool often(float perSecond, float dt) { return random() < perSecond * dt; }

    std::vector<Particle> puffs_;
    std::vector<Bit> bits_;
    Smoke smoke_;
    // For draw().
    std::vector<SmokeCloud> clouds_;
    std::vector<SmokeParcel> parcels_;
    std::vector<SmokeBall> balls_;
    const PhysicsWorld* physics_ = nullptr;
    uint32_t dice_ = 4242;
};

}  // namespace vern
