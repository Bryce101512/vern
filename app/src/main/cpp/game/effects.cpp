#include "effects.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {
constexpr Vec3 kWind{0.9f, 0, 0.45f};
constexpr size_t kMostPuffs = 320, kMostBits = 110;

Vec3 dustColor(Surface s) {
    switch (s) {
        case Surface::Dirt: return {0.46f, 0.36f, 0.25f};
        case Surface::Grass: return {0.38f, 0.33f, 0.23f};
        case Surface::Water: return {0.80f, 0.83f, 0.86f};  // spray
        default: return {0.52f, 0.50f, 0.47f};
    }
}
}

float Effects::groundUnder(Vec3 at) const { return physics_ ? at.y + 0.3f - physics_->raycast(at + Vec3{0, 0.3f, 0}, {0, -1, 0}, 30.0f, true) : at.y - 1.5f; }

Smoke::Cloud& Effects::dust(Vec3 at, Surface surface, float within) {
    const Vec3 color = dustColor(surface);
    return smoke_.keepOn(SmokeKind::Dust, at, at.y, within, &color);
}

void Effects::add(const Particle& p) {
    if (puffs_.size() >= kMostPuffs) puffs_.erase(puffs_.begin());  // the oldest makes room
    puffs_.push_back(p);
}

void Effects::update(float dt, const PhysicsWorld* physics) {
    physics_ = physics;
    smoke_.update(dt, physics);
    for (Particle& p : puffs_) {
        p.age += dt;
        const float slow = easing(p.drag, dt);
        const Vec3 air = p.glow ? Vec3{} : kWind;
        p.velocity = p.velocity + (air - p.velocity) * slow + Vec3{0, p.rise * dt, 0};
        p.position = p.position + p.velocity * dt;
        if (p.position.y < p.size * 0.2f && p.velocity.y < 0 && !p.glow) p.velocity.y = 0;
        p.size += p.grow * dt;
        p.turn += p.spin * dt;
    }
    puffs_.erase(std::remove_if(puffs_.begin(), puffs_.end(), [](const Particle& p) { return p.age >= p.life; }), puffs_.end());
    for (Bit& b : bits_) {
        b.age += dt;
        b.velocity.y -= 9.81f * dt;
        b.position = b.position + b.velocity * dt;
        b.angle += b.spin * dt;
        if (b.position.y < b.ground && b.velocity.y < 0) {
            b.position.y = b.ground;
            b.velocity = {b.velocity.x * 0.55f, -b.velocity.y * 0.35f, b.velocity.z * 0.55f};
            b.spin *= 0.5f;
            if (b.velocity.y < 0.4f) b.velocity = {}, b.spin = 0;
        }
    }
    bits_.erase(std::remove_if(bits_.begin(), bits_.end(), [](const Bit& b) { return b.age >= b.life; }), bits_.end());
}

void Effects::sparks(Vec3 at, Vec3 direction, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p{};
        p.position = at;
        p.velocity = direction * range(1, 5) + scatter(3.5f) + Vec3{0, 1.5f, 0};
        p.size = range(0.012f, 0.03f);
        p.life = range(0.25f, 0.8f);
        p.rise = -9;
        p.drag = 0.6f;
        p.r = 1.0f; p.g = range(0.45f, 0.75f); p.b = 0.15f;
        p.density = 1;
        p.glow = true;
        add(p);
    }
}

void Effects::crash(Vec3 at, float strength, const PhysicsWorld& physics) {
    sparks(at, {0, 1, 0}, int(6 + 34 * strength));
    for (int i = 0, n = int(3 + 12 * strength); i < n; ++i) {
        Particle p{};
        p.position = at + scatter(0.3f);
        p.velocity = scatter(2.2f) + Vec3{0, 0.6f, 0};
        p.size = range(0.15f, 0.35f);
        p.grow = range(0.5f, 1.1f);
        p.life = range(0.9f, 2.2f);
        p.rise = 0.1f;
        p.drag = 2.0f;
        p.r = p.g = 0.34f; p.b = 0.31f;
        p.density = 0.30f + 0.25f * strength;
        p.seed = random(); p.turn = random(); p.spin = range(-0.05f, 0.05f);
        add(p);
    }
    const float ground = at.y + 0.5f - physics.raycast(at + Vec3{0, 0.5f, 0}, {0, -1, 0}, 6.0f, true) + 0.015f;
    const Paint paints[] = {{0.155f, 0.165f, 0.095f}, {0.20f, 0.21f, 0.22f}, {0.55f, 0.60f, 0.62f}, {0.022f, 0.022f, 0.024f}};
    for (int i = 0, n = int(2 + 16 * strength); i < n; ++i) {
        if (bits_.size() >= kMostBits) bits_.erase(bits_.begin());
        const Paint& paint = paints[size_t(random() * 3.99f)];
        const float s = range(0.01f, 0.05f);
        bits_.push_back({at, scatter(3.0f) + Vec3{0, range(1, 4) * (0.5f + strength), 0}, {s, s * 0.25f, s * range(0.4f, 1.6f)},
                         normalize(scatter(1) + Vec3{0, 0.01f, 0}), 0, range(-14, 14), ground, 0, range(9, 15), paint});
    }
}

void Effects::shatter(Vec3 at, int pieces, const PhysicsWorld& physics) {
    const float ground = at.y + 0.3f - physics.raycast(at + Vec3{0, 0.3f, 0}, {0, -1, 0}, 6.0f, true) + 0.006f;
    for (int i = 0; i < pieces; ++i) {
        if (bits_.size() >= kMostBits) bits_.erase(bits_.begin());
        const float s = range(0.006f, 0.020f);
        bits_.push_back({at + scatter(0.35f), scatter(2.0f) + Vec3{0, range(0, 1.5f), 0}, {s, s * 0.2f, s * range(0.6f, 1.3f)}, normalize(scatter(1) + Vec3{0, 0.01f, 0}), 0,
                         range(-16, 16), ground, 0, range(8, 14), {0.42f, 0.50f, 0.50f, Material::Metal}});
    }
}

void Effects::loosePart(Vec3 at, Quat turn, Vec3 half, Paint paint, const PhysicsWorld& physics) {
    const float ground = at.y + 0.3f - physics.raycast(at + Vec3{0, 0.3f, 0}, {0, -1, 0}, 6.0f, true) + half.y;
    const float yaw = yawOf(turn);
    bits_.push_back({at, scatter(1.2f) + Vec3{0, 1.6f, 0}, half, {0, 1, 0}, yaw, range(-3, 3), ground, 0, 25, paint});
}

void Effects::wheel(Vec3 ground, Vec3 velocity, Surface surface, float slip, float dt) {
    const float speed = length(velocity);
    const bool loose = surface == Surface::Grass || surface == Surface::Dirt, wet = surface == Surface::Water;
    if (!wet) {
        const float rate = loose ? clampf((speed - 2.5f) * 0.55f, 0, surface == Surface::Dirt ? 5.0f : 2.6f) + slip * 4 : slip > 0.35f ? slip * 8 : 0;
        if (rate <= 0) return;
        const Vec3 rubber{0.70f, 0.70f, 0.72f};
        Smoke::Cloud& c = loose ? dust(ground, surface, 4.0f) : smoke_.keepOn(SmokeKind::Dust, ground, ground.y, 4.0f, &rubber);
        const float much = loose ? (surface == Surface::Dirt ? 1.0f : 0.55f) * (0.4f + 0.6f * clampf(speed / 14, 0, 1)) : 0.35f + 0.5f * slip;
        for (c.owed += rate * dt; c.owed >= 1; c.owed -= 1) {  // all four wheels share one cloud, and take turns
            Smoke::Parcel& p = smoke_.add(c, ground + Vec3{range(-0.25f, 0.25f), 0.20f, range(-0.25f, 0.25f)} - velocity * range(0, 0.06f), velocity * range(0.15f, 0.40f) + scatter(0.7f) + Vec3{0, range(0.6f, 1.6f), 0}, range(0.38f, 0.58f), 2.3f * much, 0);
            p.life = range(1.8f, 3.4f);
            p.soft = 0.12f;
        }
        return;
    }
    if (!often(clampf(speed * 5, 0, 22), dt)) return;
    Particle p{};
    p.position = ground + Vec3{range(-0.1f, 0.1f), 0.12f, range(-0.1f, 0.1f)};
    p.velocity = velocity * 0.5f + scatter(0.5f) + Vec3{0, range(1.5f, 3.0f), 0};
    p.size = 0.12f;
    p.grow = 0.5f;
    p.life = 0.7f;
    p.rise = -7.0f;
    p.drag = 0.5f;
    p.r = 0.80f; p.g = 0.83f; p.b = 0.86f;
    p.density = 0.5f;
    p.seed = random(); p.turn = random(); p.spin = range(-0.08f, 0.08f);
    add(p);
}

// Air from the rotor hits the ground and rolls outward, taking dust or spray along.
void Effects::downwash(Vec3 ground, float height, float load, Surface surface, float dt) {
    const float near = clampf(1 - height / 11.0f, 0, 1) * clampf(load, 0, 1.3f);
    const float dusty = surface == Surface::Dirt ? 1.0f : surface == Surface::Water ? 1.1f : surface == Surface::Grass ? 0.55f : 0.30f;
    if (near < 0.05f) return;
    Smoke::Cloud& c = dust(ground, surface, 9.0f);
    for (c.owed += 24 * near * (0.45f + 0.55f * dusty) * dt; c.owed >= 1; c.owed -= 1) {
        const float a = range(0, 6.2831853f), out = range(2.0f, 5.2f);
        const Vec3 way{std::cos(a), 0, std::sin(a)};
        Smoke::Parcel& p = smoke_.add(c, ground + way * out + Vec3{0, 0.35f, 0}, way * range(3, 6) * (0.5f + near * 0.5f) + Vec3{0, range(0.1f, 0.7f), 0}, range(0.80f, 1.30f), 0.85f * near * (0.20f + dusty), 0);
        p.life = range(1.8f, 3.2f);
        p.soft = 0.30f;
    }
}

void Effects::blades(Vec3 hub, Quat turn, Paint paint, const PhysicsWorld& physics) {
    for (int i = 0; i < 6; ++i) {
        const float a = 1.05f * float(i) + range(-0.3f, 0.3f);
        const Vec3 way = rotate(turn, {std::cos(a), range(-0.05f, 0.25f), std::sin(a)}), at = hub + way * 2.0f;
        const float ground = at.y + 0.3f - physics.raycast(at + Vec3{0, 0.3f, 0}, {0, -1, 0}, 40.0f, true) + 0.03f;
        if (bits_.size() >= kMostBits) bits_.erase(bits_.begin());
        bits_.push_back({at, way * range(9, 20) + Vec3{0, range(0, 5), 0}, {range(0.3f, 1.1f), 0.012f, 0.11f}, normalize(Vec3{range(-0.3f, 0.3f), 1, range(-0.3f, 0.3f)}), a, range(-16, 16), ground, 0, 25, paint});
    }
}

void Effects::exhaust(Vec3 at, Vec3 velocity, float load, float dt) {
    if (!often(3.0f + 7.0f * load, dt)) return;
    Particle p{};
    p.position = at;
    p.velocity = velocity * 0.7f + scatter(0.15f);
    p.size = 0.05f;
    p.grow = 0.35f;
    p.life = range(0.5f, 1.0f);
    p.rise = 0.5f;
    p.drag = 2.5f;
    p.r = p.g = p.b = 0.25f;
    p.density = 0.07f + 0.10f * load;
    p.seed = random(); p.turn = random();
    add(p);
}

// Powder that is still burning leaves the barrel as a torn jet of fire, for a few
// hundredths of a second and never the same twice. The smoke is thrown forward,
// stops almost at once, and then drifts off with the wind.
void Effects::muzzle(Vec3 at, Vec3 along, float fire, float smoke) {
    const float big = fire * range(0.75f, 1.25f);
    const auto flame = [&](float ahead, float size, uint8_t kind, float bright, Vec3 off) {
        Particle p{};
        p.position = at + along * ahead + off;
        p.velocity = along * (ahead * 2.5f);
        p.size = size;
        p.grow = size * 4.0f;
        p.life = range(0.030f, 0.048f);
        p.drag = 0.1f;
        p.r = p.g = p.b = 1;
        p.density = bright;
        p.seed = random(); p.turn = random();
        p.glow = true;
        p.flame = kind;
        add(p);
    };
    flame(0.02f, 0.125f * big, 170, 0.85f, {});
    for (int i = 0; i < 6; ++i) {  // the jet: fattest a little way out, then a ragged tip
        const float k = float(i) / 5;
        flame((0.015f + 0.185f * k) * big, (0.040f + 0.085f * k * (1 - k) - 0.008f * k) * big * range(0.85f, 1.2f), 85, 0.62f - 0.25f * k, scatter(0.010f * big));
    }
    Particle glow{};  // the light it throws into the air around
    glow.position = at + along * 0.08f * big;
    glow.size = 0.42f * big;
    glow.life = 0.045f;
    glow.drag = 0.1f;
    glow.r = 1.0f; glow.g = 0.50f; glow.b = 0.16f;
    glow.density = 0.10f;
    glow.glow = true;
    add(glow);
    if (random() < 0.35f * fire) {  // grains that were still burning
        for (int i = 0; i < 3; ++i) {
            Particle p{};
            p.position = at + along * 0.05f;
            p.velocity = along * range(6, 16) + scatter(2.2f);
            p.size = 0.0035f;
            p.life = range(0.05f, 0.16f);
            p.drag = 5.0f;
            p.rise = -4.0f;
            p.r = 1.0f; p.g = 0.55f; p.b = 0.18f;
            p.density = 1;
            p.glow = true;
            add(p);
        }
    }
    if (smoke < 0.5f && random() > smoke) return;  // a minigun makes one puff for several shots
    const float wide = 0.7f + 0.3f * std::max(fire, smoke);
    Smoke::Cloud& cloud = smoke_.keepOn(SmokeKind::Gun, at, groundUnder(at), 0.5f + 0.25f * fire);
    for (int i = 0, n = std::clamp(int(1.7f * smoke + 0.5f), 1, 9); i < n; ++i) {
        const float k = (float(i) + random()) / float(n);
        smoke_.add(cloud, at + along * ((0.04f + 0.12f * k) * wide), along * ((1.0f + 8.0f * k) * range(0.8f, 1.2f) * wide) + scatter(0.5f * wide), range(0.040f, 0.062f) * wide, range(22.0f, 34.0f) / wide, 0.35f).soft = 0.025f;
    }
}

// Thin threads from a hot muzzle. They climb straight up, then the wind takes them.
void Effects::barrel(Vec3 at, Vec3 velocity, float heat, float dt) {
    if (heat < 0.06f || !often(5 + 16 * std::min(heat, 1.0f), dt)) return;
    Particle p{};
    p.position = at + scatter(0.003f);
    p.velocity = velocity * 0.3f + Vec3{0, range(0.10f, 0.20f), 0} + scatter(0.025f);
    p.size = 0.007f;
    p.grow = range(0.030f, 0.055f);
    p.life = range(0.7f, 1.3f) * (0.6f + 0.4f * std::min(heat, 1.0f));
    p.rise = 0.35f;
    p.drag = 0.6f;
    p.r = 0.72f; p.g = 0.75f; p.b = 0.80f;
    p.density = 0.16f + 0.24f * std::min(heat, 1.0f);
    p.seed = random(); p.turn = random(); p.spin = range(-0.2f, 0.2f);
    p.soft = 0.05f;
    add(p);
}

void Effects::impact(Vec3 at, Vec3 normal, int what, float size) {
    if (what == 1) sparks(at, normal, 5);
    for (int i = 0, n = what == 1 ? 1 : what == 4 ? 2 : 4; i < n; ++i) {
        Particle p{};
        p.position = at + normal * 0.03f;
        p.velocity = normal * range(0.8f, 3.2f) + scatter(0.7f) + Vec3{0, what == 3 ? 2.5f : 0.3f, 0};
        p.size = range(0.03f, 0.07f) * size;
        p.grow = range(0.25f, 0.6f) * size;
        p.life = what == 3 ? 0.6f : range(0.5f, 1.3f);
        p.rise = what == 3 ? -7.0f : what == 2 ? -0.8f : 0.1f;
        p.drag = 3.0f;
        if (what == 2) { p.r = 0.44f; p.g = 0.35f; p.b = 0.24f; }
        else if (what == 3) { p.r = p.g = 0.80f; p.b = 0.84f; }
        else if (what == 4) { p.r = 0.34f; p.g = 0.32f; p.b = 0.27f; }
        else { p.r = 0.60f; p.g = 0.57f; p.b = 0.53f; }
        p.out = normal;
        p.from = dot(normal, at);
        p.density = what == 1 ? 0.15f : 0.45f;
        p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
        add(p);
    }
}

void Effects::minigunHit(Vec3 at, Vec3 normal, int what) {
    Particle flash{};
    flash.position = at + normal * 0.04f;
    flash.size = range(0.10f, 0.20f);
    flash.life = 0.05f;
    flash.drag = 0.1f;
    flash.r = flash.g = flash.b = 1;
    flash.density = what == 3 ? 0 : 0.8f;
    flash.seed = random(); flash.turn = random();
    flash.glow = true;
    flash.flame = 170;
    if (what != 3) add(flash);
    Particle p{};
    p.position = at + normal * 0.08f;
    p.velocity = normal * range(2.5f, 6.0f) + scatter(1.0f) + Vec3{0, 0.8f, 0};
    p.size = range(0.08f, 0.16f);
    p.grow = range(0.9f, 1.7f);
    p.life = range(0.6f, 1.1f);
    p.rise = what == 3 ? -7.0f : -0.5f;
    p.drag = 3.5f;
    if (what == 2) { p.r = 0.44f; p.g = 0.35f; p.b = 0.24f; }
    else if (what == 3) { p.r = p.g = 0.80f; p.b = 0.84f; }
    else if (what == 1) { p.r = p.g = p.b = 0.40f; }
    else { p.r = 0.60f; p.g = 0.57f; p.b = 0.53f; }
    p.out = normal;
    p.from = dot(normal, at);
    p.density = what == 1 ? 0.25f : 0.60f;
    p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
    p.soft = 0.03f;
    add(p);
}

void Effects::casing(Vec3 at, Vec3 velocity, bool shell, const PhysicsWorld& physics) {
    if (bits_.size() >= kMostBits) bits_.erase(bits_.begin());
    const float ground = at.y - physics.raycast(at, {0, -1, 0}, 8.0f, true) + 0.006f;
    const Paint brass{0.55f, 0.36f, 0.09f, Material::Metal}, red{0.33f, 0.03f, 0.025f};
    bits_.push_back({at, velocity + scatter(0.35f), shell ? Vec3{0.010f, 0.010f, 0.030f} : Vec3{0.0045f, 0.0045f, 0.013f}, normalize(scatter(1) + Vec3{0, 0.01f, 0}), 0,
                     range(-25, 25), ground, 0, 6, shell ? red : brass});
}

// Steam at first, then grey smoke, then black smoke with flames under it.
void Effects::engineSmoke(Vec3 at, Vec3 velocity, float health, float dt) {
    if (health > 0.78f) return;
    const float bad = 1 - health / 0.78f, speed = length(velocity), ground = groundUnder(at);
    const bool burning = health < 0.12f;
    // Evenly, also along the way that was covered since the last time; a trail has no gaps.
    const auto give = [&](SmokeKind kind, Vec3 from, float every, const auto& one) {
        Smoke::Cloud& c = smoke_.keepOn(kind, from, ground, 2.0f + speed * 0.3f);
        for (c.owed = std::min(c.owed + dt / every, 6.0f); c.owed >= 1; c.owed -= 1) one(c, from - velocity * ((c.owed - 1) * every));
    };
    if (burning)
        give(SmokeKind::Flame, at, std::clamp(0.25f / std::max(speed, 0.1f), 0.019f, 0.038f), [&](Smoke::Cloud& c, Vec3 from) {
            Smoke::Parcel& p = smoke_.add(c, from + Vec3{range(-0.34f, 0.34f), range(-0.18f, 0.02f), range(-0.28f, 0.28f)}, velocity * 0.80f + Vec3{0, range(1.1f, 2.3f), 0} + scatter(0.35f), range(0.20f, 0.34f), 9.0f, range(1.5f, 2.3f));
            p.life = range(0.65f, 1.15f);
            p.soft = 0.06f;
        });
    // Close enough together to stay one trail, and no more of them than one cloud holds.
    const float every = std::min(0.26f - 0.13f * bad, 0.9f / std::max(speed, 0.1f) + 0.015f), most = 46 * every, wake = 0.40f * speed * every;
    give(burning ? SmokeKind::Fire : SmokeKind::Vehicle, at + Vec3{0, burning ? 0.75f : 0.0f, 0}, every, [&](Smoke::Cloud& c, Vec3 from) {
        Smoke::Parcel& p = burning ? smoke_.add(c, from + scatter(0.22f), velocity * 0.75f + Vec3{0, range(1.5f, 2.3f), 0} + scatter(0.3f), range(0.28f, 0.40f) + wake, 7.0f / (1 + 2 * wake), range(0.45f, 0.65f))
                                   : smoke_.add(c, from + scatter(0.14f), velocity * 0.45f + Vec3{0, range(0.7f, 1.3f), 0} + scatter(0.25f), 0.20f + 0.10f * bad + wake, (1.6f + 5.5f * bad * bad) / (1 + 2 * wake), 0.5f * bad, clampf(bad * 1.25f, 0, 1));
        p.warm = burning ? 1.0f : 0.5f + 0.3f * bad;
        p.life = std::min(p.life * (burning ? 0.62f : 0.55f + 0.35f * bad), most);
        p.soft = burning ? 0.25f : 0.10f;
    });
}

void Effects::draw(DrawList& out, Vec3 eye, float dt, int cells) {
    const auto byte = [](float v) { return uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f); };
    clouds_.clear();
    parcels_.clear();
    smoke_.show(&clouds_, &parcels_);
    planSmoke(clouds_, parcels_, eye, cells, dt, &out.volumes, &out.parcels, &balls_);

    // Fire lights what is round it, most of all the ground below.
    for (int k = 0; k < 2 && out.lights.size() < DrawList::kMaxLights; ++k) {
        const SmokeVolume* best = nullptr;
        float most = 0.00002f;
        for (const SmokeVolume& v : out.volumes) {
            const Vec3 at{v.fire[0], v.fire[1], v.fire[2]}, d = at - eye;
            const float bright = v.fire[3] * v.fade / (25 + dot(d, d));
            bool had = false;  // the parts of one cloud share their fire
            for (const SpotLight& l : out.lights) had = had || length(l.from - at) < 0.6f;
            if (!had && bright > most) { most = bright; best = &v; }
        }
        if (!best) break;
        const float power = std::min(24.0f, 5.5f * best->fire[3] * best->fade) * range(0.88f, 1.0f) * (0.25f + 0.75f * out.day.lamps);  // hardly seen in sunlight
        out.lights.push_back({{best->fire[0], best->fire[1], best->fire[2]}, {0, -1, 0}, Vec3{1.0f, 0.44f, 0.15f} * power, 26.0f, 3.1415926f});
    }

    std::vector<std::pair<float, Puff>> order;
    order.reserve(puffs_.size() + balls_.size());
    for (const SmokeBall& b : balls_) {
        const SmokeParcel& p = b.parcel;
        const Vec3 d = p.at - eye;
        const float solid = 1 - std::exp(-p.thick * p.radius / 1.5f);  // as puff.frag reads it
        if (solid < 0.004f) continue;
        const uint8_t seed = byte(p.noise.x - std::floor(p.noise.x));
        order.push_back({dot(d, d), {{p.at.x, p.at.y, p.at.z}, p.radius, {byte(b.color.x), byte(b.color.y), byte(b.color.z), byte(solid)}, {byte(yawOf(p.turn) / 6.2831853f + 0.5f), 0, seed, 0}}});
        if (p.heat > 0.35f) order.push_back({dot(d, d) - 0.01f, {{p.at.x, p.at.y, p.at.z}, p.radius * 0.8f, {255, byte(0.55f), byte(0.22f), byte((p.heat - 0.35f) * 1.4f)}, {0, 85, seed, 0}}});
    }
    for (const Particle& p : puffs_) {
        const float t = p.age / p.life, in = clampf(p.age / p.soft, 0, 1);
        const float density = p.density * (p.glow ? 1 - t * t : in * (1 - t) * (1 - t * 0.4f));
        const auto part = [](float v) { return int8_t(clampf(v, -1, 1) * 127); };
        const Vec3 d = p.position - eye;
        const bool flat = dot(p.out, p.out) > 0.5f;
        order.push_back({dot(d, d), {{p.position.x, p.position.y, p.position.z}, std::max(p.size, 0.005f), {byte(p.r), byte(p.g), byte(p.b), byte(density)},
                                     {byte(p.turn - std::floor(p.turn)), p.flame ? p.flame : uint8_t(p.glow ? 255 : 0), byte(p.seed), byte(p.stretch)},
                                     {part(p.out.x), part(p.out.y), part(p.out.z), 0}, flat ? std::max(0.0f, dot(p.out, p.position) - p.from) : -1.0f}});
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& p : order) out.puffs.push_back(p.second);
    for (const Bit& b : bits_) {
        const float s = std::sin(b.angle * 0.5f), shrink = clampf((b.life - b.age) * 2, 0, 1);
        out.add(Shape::Cube, {b.position, {b.axis.x * s, b.axis.y * s, b.axis.z * s, std::cos(b.angle * 0.5f)}}, b.half * shrink, b.paint);
    }
}

}  // namespace vern
