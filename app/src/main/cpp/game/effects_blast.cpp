// The part of Effects for explosions, rockets and smoke grenades.
#include <algorithm>
#include <cmath>

#include "effects.h"

namespace vern {

// A flash, a ball of fire that turns to black smoke as it climbs, a ring of dust
// along the ground, and pieces flying. `size` 1 is a grenade, which is mostly dust.
void Effects::explosion(Vec3 at, float size, bool fiery, Surface surface, const PhysicsWorld& physics) {
    const float below = physics.raycast(at + Vec3{0, 0.3f, 0}, {0, -1, 0}, 30.0f, true) - 0.3f;
    const float ground = at.y - below + 0.015f;
    const bool low = below < 1.6f, wet = low && surface == Surface::Water, loose = surface == Surface::Dirt || surface == Surface::Grass;
    const auto flash = [&](float big, float life, uint8_t flame, float density) {
        Particle p{};
        p.position = at + Vec3{0, 0.25f * size, 0};
        p.size = big;
        p.life = life;
        p.drag = 0.1f;
        p.r = 1; p.g = flame ? 1.0f : 0.72f; p.b = flame ? 1.0f : 0.42f;
        p.density = density;
        p.seed = random(); p.turn = random();
        p.glow = true;
        p.flame = flame;
        add(p);
    };
    flash(5.5f * size, 0.09f, 0, 0.9f);
    flash(2.2f * size, 0.10f, 170, 1);
    flash(1.6f * size, 0.13f, 85, 1);
    for (int i = 0, n = fiery ? 14 : 6; i < n; ++i) {
        Particle p{};
        const Vec3 way = normalize(scatter(1) + Vec3{0, low ? 0.7f : 0.0f, 0});
        p.position = at + way * range(0.1f, 0.5f) * size;
        p.velocity = way * range(3, 9) * size;
        p.size = range(0.35f, 0.75f) * size;
        p.grow = range(1.2f, 2.4f) * size;
        p.life = range(0.25f, fiery ? 0.85f : 0.40f);
        p.rise = 2.5f;
        p.drag = 5.0f;
        p.r = 1; p.g = range(0.34f, 0.58f); p.b = range(0.08f, 0.22f);  // they add up, and would only be white
        p.density = range(0.40f, 0.70f);
        p.seed = random(); p.turn = random(); p.spin = range(-0.3f, 0.3f);
        p.glow = true;
        p.flame = 85;
        add(p);
    }
    for (int i = 0, n = fiery ? 22 : 12; i < n; ++i) {  // what is left of the fire
        Particle p{};
        const Vec3 way = normalize(scatter(1) + Vec3{0, 0.9f, 0});
        p.position = at + way * range(0.2f, 0.7f) * size;
        p.velocity = way * range(2.5f, 7.5f) * size;
        p.size = range(0.45f, 0.85f) * size;
        p.grow = range(0.55f, 1.0f) * size;
        p.life = fiery ? range(3.0f, 6.5f) : range(2.2f, 4.2f);
        p.rise = 0.65f;
        p.drag = 2.6f;
        const float shade = fiery ? range(0.030f, 0.075f) : range(0.12f, 0.21f);
        p.r = shade * 1.05f; p.g = shade; p.b = shade * 0.94f;
        p.density = range(0.80f, 1.0f);
        p.seed = random(); p.turn = random(); p.spin = range(-0.08f, 0.08f);
        p.soft = fiery ? range(0.25f, 0.60f) : 0.16f;  // the fire is seen first
        add(p);
    }
    if (low)
        for (int i = 0; i < 14; ++i) {
            const float a = 0.45f * float(i) + range(-0.15f, 0.15f);
            const Vec3 way{std::cos(a), 0, std::sin(a)};
            Particle p{};
            p.position = {at.x + way.x * 0.5f * size, ground + 0.25f, at.z + way.z * 0.5f * size};
            p.velocity = way * range(7, 12) * size + Vec3{0, wet ? range(5, 9) : range(0.3f, 1.4f), 0};
            p.size = range(0.30f, 0.50f) * size;
            p.grow = range(0.8f, 1.5f) * size;
            p.life = wet ? 1.1f : range(1.3f, 2.4f);
            p.rise = wet ? -9.0f : 0.1f;
            p.drag = wet ? 1.2f : 3.2f;
            if (wet) { p.r = p.g = 0.55f; p.b = 0.58f; }
            else if (loose) { p.r = 0.25f; p.g = 0.19f; p.b = 0.12f; }
            else { p.r = 0.37f; p.g = 0.35f; p.b = 0.31f; }
            p.density = 0.75f;
            p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
            p.soft = 0.05f;
            add(p);
        }
    sparks(at, {0, 1, 0}, fiery ? 34 : 22);
    const Paint stone = loose ? Paint{0.10f, 0.075f, 0.045f} : Paint{0.16f, 0.155f, 0.145f}, metal{0.05f, 0.05f, 0.052f, Material::Metal};
    for (int i = 0, n = fiery ? 20 : 14; i < n; ++i) {
        const float s = range(0.012f, 0.045f) * size;
        flying(at + scatter(0.2f), scatter(7.0f * size) + Vec3{0, range(3, 10) * size, 0}, {s, s * range(0.4f, 1), s * range(0.5f, 1.4f)}, ground, range(5, 9), i % 3 ? stone : metal);
    }
}

void Effects::flying(Vec3 at, Vec3 velocity, Vec3 half, float ground, float life, Paint paint) {
    if (bits_.size() >= 110) bits_.erase(bits_.begin());
    bits_.push_back({at, velocity, half, normalize(scatter(1) + Vec3{0, 0.01f, 0}), 0, range(-18, 18), ground, 0, life, paint});
}

// Out of the back of the tube, and a puff at the front.
void Effects::backblast(Vec3 back, Vec3 along) {
    muzzle(back, along * -1.0f, 2.6f, 2.4f);
    for (int i = 0; i < 9; ++i) {
        const float k = float(i) / 9;
        Particle p{};
        p.position = back - along * (0.2f + 1.4f * k);
        p.velocity = along * (-2 - 12 * k) + scatter(1.3f);
        p.size = 0.10f + 0.16f * k;
        p.grow = range(0.6f, 1.2f);
        p.life = range(0.9f, 1.9f);
        p.rise = 0.3f;
        p.drag = 3.4f;
        p.r = 0.44f; p.g = 0.43f; p.b = 0.42f;
        p.density = 0.60f;
        p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
        p.soft = 0.04f;
        add(p);
    }
}

void Effects::cannon(Vec3 at, Vec3 along, Surface below, const PhysicsWorld& physics) {
    const float high = physics.raycast(at, {0, -1, 0}, 6.0f, true);
    const bool loose = below == Surface::Dirt || below == Surface::Grass;
    for (int i = 0; i < 12; ++i) {  // rolls away from under it
        const float a = 0.5236f * float(i) + range(-0.2f, 0.2f);
        const Vec3 way{std::cos(a), 0, std::sin(a)};
        Particle p{};
        p.position = at - Vec3{0, high - 0.3f, 0} + way * 0.6f;
        p.velocity = way * range(4, 9) + along * 2.5f + Vec3{0, 0.4f, 0};
        p.size = range(0.35f, 0.55f);
        p.grow = range(0.8f, 1.4f);
        p.life = range(1.0f, 2.0f);
        p.rise = 0.1f;
        p.drag = 2.8f;
        if (loose) { p.r = 0.27f; p.g = 0.21f; p.b = 0.135f; } else { p.r = 0.38f; p.g = 0.36f; p.b = 0.33f; }
        p.density = 0.55f;
        p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
        p.soft = 0.05f;
        add(p);
    }
    for (int i = 0; i < 8; ++i) {
        Particle p{};
        const float k = float(i) / 8;
        p.position = at + along * (0.3f + 2.2f * k);
        p.velocity = along * (4 + 14 * k) + scatter(1.5f);
        p.size = 0.22f + 0.25f * k;
        p.grow = range(0.7f, 1.3f);
        p.life = range(1.2f, 2.4f);
        p.rise = 0.35f;
        p.drag = 3.5f;
        p.r = 0.42f; p.g = 0.41f; p.b = 0.40f;
        p.density = 0.65f;
        p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
        p.soft = 0.04f;
        add(p);
    }
}

void Effects::emptyShell(Vec3 at, Vec3 velocity, float floor) {
    flying(at, velocity, {0.048f, 0.048f, 0.20f}, floor + 0.05f, 6, {0.55f, 0.36f, 0.09f, Material::Metal});
}

// Left hanging in the air along the stretch a rocket has just flown.
void Effects::rocketTrail(Vec3 from, Vec3 to, float* since) {
    const Vec3 way = to - from;
    const float far = length(way);
    constexpr float kEvery = 1.5f;
    for (*since += far; *since >= kEvery; *since -= kEvery) {
        Particle p{};
        p.position = to - way * (std::min(*since - kEvery, far) / std::max(far, 0.001f)) + scatter(0.06f);
        p.velocity = scatter(0.35f);
        p.size = 0.13f;
        p.grow = range(0.35f, 0.60f);
        p.life = range(0.9f, 1.7f);
        p.rise = 0.15f;
        p.drag = 1.5f;
        p.r = p.g = 0.47f; p.b = 0.48f;
        p.density = 0.55f;
        p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
        p.soft = 0.03f;
        add(p);
    }
}

void Effects::cloud(Vec3 at, float strength, float age) {
    if (strength > 0.01f) clouds_.push_back({at, strength, age});
}

// A smoke grenade's cloud is not made of particles: every headset draws the same one,
// so that nobody sees through it. Large soft balls that turn slowly and breathe.
void Effects::addClouds(std::vector<Particle>* out, Vec3 eye) const {
    for (const Cloud& c : clouds_) {
        if (c.strength > 0.9f && length(eye - c.at - Vec3{0, 1.2f, 0}) < 2.3f) continue;  // deep inside, the shaders hide everything anyway
        constexpr int kBalls = 12;  // large ones: many small ones cost the headset more
        for (int i = 0; i < kBalls; ++i) {
            const float k = (float(i) + 0.5f) / kBalls, a = float(i) * 2.39996f + c.age * 0.05f * (i & 1 ? 1.0f : -1.0f);
            const float up = 0.15f + 0.85f * k, round = std::sqrt(std::max(0.0f, 1 - up * up * 0.75f));
            const float r = (i % 3 == 0 ? 1.1f : 2.7f) * c.strength;
            Particle p{};
            p.position = c.at + Vec3{std::cos(a) * r * round, 0.35f + up * 2.9f * c.strength + 0.12f * std::sin(c.age * 0.7f + float(i)), std::sin(a) * r * round};
            p.size = (1.45f + 0.60f * float((i * 7) % 5) / 4) * (0.35f + 0.65f * c.strength);
            p.life = 1;
            p.age = 0.001f;  // neither appearing nor fading
            p.soft = 1e-6f;
            p.r = 0.47f; p.g = 0.48f; p.b = 0.49f;
            p.density = 0.96f * std::min(1.0f, 0.35f + c.strength);
            p.seed = float((i * 37) % 64) / 64;
            p.turn = float(i) * 0.13f + c.age * 0.008f * (i & 2 ? 1.0f : -1.0f);
            out->push_back(p);
        }
    }
}

float Effects::smokeAt(Vec3 eye) const {
    float most = 0;
    for (const Cloud& c : clouds_) {
        const Vec3 d = eye - (c.at + Vec3{0, 1.2f, 0});
        most = std::max(most, c.strength * smooth01((kCloud + 0.3f - length(Vec3{d.x, d.y * 1.15f, d.z})) / 1.7f));
    }
    return most;
}

}  // namespace vern
