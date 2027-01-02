// The part of Effects for explosions, rockets and smoke grenades.
#include <algorithm>
#include <cmath>

#include "effects.h"

namespace vern {

// A flash, a ball of fire that turns to black smoke as it climbs and rolls over on
// itself, dust thrown out along the ground, and pieces flying. `size` 1 is a grenade,
// which is mostly dust.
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
        if (low) { p.out = {0, 1, 0}; p.from = ground; }
        add(p);
    };
    flash(5.5f * size, 0.09f, 0, 0.9f);
    flash(2.2f * size, 0.10f, 170, 1);
    flash(1.6f * size, 0.13f, 85, 1);
    for (int i = 0, n = fiery ? 9 : 5; i < n; ++i) {  // tongues that shoot out ahead of the ball
        Particle p{};
        const Vec3 way = normalize(scatter(1) + Vec3{0, low ? 0.7f : 0.0f, 0});
        p.position = at + way * range(0.1f, 0.5f) * size;
        p.velocity = way * range(6, 14) * size;
        p.size = range(0.35f, 0.70f) * size;
        p.grow = range(1.2f, 2.4f) * size;
        p.life = range(0.10f, fiery ? 0.28f : 0.18f);
        p.rise = 2.5f;
        p.drag = 7.0f;
        p.r = 1; p.g = range(0.34f, 0.58f); p.b = range(0.08f, 0.22f);  // they add up, and would only be white
        p.density = range(0.40f, 0.70f);
        p.seed = random(); p.turn = random(); p.spin = range(-0.3f, 0.3f);
        p.glow = true;
        p.flame = 85;
        add(p);
    }
    Smoke::Cloud& c = smoke_.begin(SmokeKind::Blast, at, ground);
    c.size = size;
    if (!fiery) c.color[0] = {0.20f, 0.185f, 0.165f};
    c.color[1] = loose ? Vec3{0.36f, 0.28f, 0.19f} : Vec3{0.50f, 0.47f, 0.43f};
    c.ring = {at + Vec3{0, 0.9f * size, 0}, 0.9f * size, (fiery ? 1.5f : 1.0f) * size, fiery ? 1.7f : 0.8f};
    for (int i = 0, n = fiery ? 30 : 17; i < n; ++i) {
        // It grows evenly: what starts further out flies faster, so it stays one cloud.
        const Vec3 way = normalize(scatter(1) + Vec3{0, low ? 0.55f : 0.05f, 0}) * std::sqrt((float(i) + random()) / float(n));
        Smoke::Parcel& p = smoke_.add(c, at + way * (0.75f * size) + Vec3{0, low ? 0.35f * size : 0, 0}, way * (range(8, 11) * size), range(0.55f, 0.80f) * size, range(10.0f, 15.0f) / size, fiery ? range(2.2f, 3.6f) : range(0.9f, 1.5f), fiery ? 0 : range(0, 0.5f));
        p.life *= fiery ? 1.0f : 0.62f;
        p.soft = 0.03f;
    }
    if (low)
        for (int i = 0, n = wet ? 14 : 16; i < n; ++i) {  // along the ground
            const float a = 6.2831853f * float(i) / float(n) + range(-0.15f, 0.15f);
            const Vec3 way{std::cos(a), 0, std::sin(a)};
            if (!wet) {
                Smoke::Parcel& p = smoke_.add(c, {at.x + way.x * 0.5f * size, ground + 0.28f * size, at.z + way.z * 0.5f * size}, way * (range(9, 17) * size) + Vec3{0, range(0.4f, 2.0f), 0}, range(0.30f, 0.46f) * size, range(7.0f, 11.0f) / size, 0, 1);
                p.life *= 0.62f;
                p.soft = 0.05f;
                continue;
            }
            Particle p{};
            p.position = {at.x + way.x * 0.5f * size, ground + 0.25f, at.z + way.z * 0.5f * size};
            p.velocity = way * (range(7, 12) * size) + Vec3{0, range(5, 9), 0};
            p.size = range(0.30f, 0.50f) * size;
            p.grow = range(0.8f, 1.5f) * size;
            p.life = 1.1f;
            p.rise = -9.0f;
            p.drag = 1.2f;
            p.r = p.g = 0.80f; p.b = 0.84f;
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
    Smoke::Cloud& c = smoke_.begin(SmokeKind::Gun, back - along, groundUnder(back));
    for (int i = 0; i < 12; ++i) {
        const float k = float(i) / 12;
        Smoke::Parcel& p = smoke_.add(c, back - along * (0.2f + 1.4f * k), along * (-3 - 20 * k) + scatter(1.6f), 0.11f + 0.15f * k, 16 - 8 * k, 0.5f);
        p.life *= 1.5f;
        p.soft = 0.04f;
    }
}

void Effects::cannon(Vec3 at, Vec3 along, Surface below, const PhysicsWorld& physics) {
    const float high = physics.raycast(at, {0, -1, 0}, 6.0f, true);
    const Vec3 ground = at - Vec3{0, high, 0};
    Smoke::Cloud& rolls = dust(ground, below, 0.1f);  // away from under it
    for (int i = 0; i < 24; ++i) {
        const float a = 0.5236f * float(i) + range(-0.2f, 0.2f), fast = i < 12 ? range(7, 11) : range(2, 6);
        const Vec3 way{std::cos(a), 0, std::sin(a)};
        Smoke::Parcel& p = smoke_.add(rolls, ground + Vec3{0, 0.35f, 0} + way * 0.6f, way * fast + along * 2.5f + Vec3{0, 0.5f, 0}, range(0.50f, 0.75f), range(1.7f, 2.6f), 0);
        p.life = range(2.0f, 3.6f);
        p.soft = 0.05f;
    }
    Smoke::Cloud& ahead = smoke_.begin(SmokeKind::Gun, at + along, ground.y);
    for (int i = 0; i < 14; ++i) {
        const float k = float(i) / 14;
        Smoke::Parcel& p = smoke_.add(ahead, at + along * (0.3f + 2.2f * k), along * (6 + 26 * k) + scatter(2.2f), 0.22f + 0.22f * k, 9 - 4 * k, 0.6f);
        p.life *= 1.8f;
        p.soft = 0.04f;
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
        p.r = p.g = 0.70f; p.b = 0.72f;
        p.density = 0.55f;
        p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
        p.soft = 0.03f;
        add(p);
    }
}

void Effects::cloud(Vec3 at, float strength, float age) { smoke_.thick(at, strength, age); }

}  // namespace vern
