#include "effects.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {
constexpr Vec3 kWind{0.9f, 0, 0.45f};
constexpr size_t kMostPuffs = 320, kMostBits = 110;
}

void Effects::add(const Particle& p) {
    if (puffs_.size() >= kMostPuffs) puffs_.erase(puffs_.begin());  // the oldest makes room
    puffs_.push_back(p);
}

void Effects::update(float dt) {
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
    const float rate = loose ? clampf((speed - 2.5f) * 1.3f, 0, surface == Surface::Dirt ? 15 : 7) + slip * 10 : wet ? clampf(speed * 5, 0, 22) : slip > 0.35f ? slip * 22 : 0;
    if (rate <= 0 || !often(rate, dt)) return;
    Particle p{};
    p.position = ground + Vec3{range(-0.1f, 0.1f), 0.12f, range(-0.1f, 0.1f)};
    p.velocity = velocity * (wet ? 0.5f : 0.25f) + scatter(0.5f) + Vec3{0, wet ? range(1.5f, 3.0f) : 0.5f, 0};
    p.size = wet ? 0.12f : 0.18f;
    p.grow = wet ? 0.5f : 0.9f;
    p.life = wet ? 0.7f : loose ? range(1.0f, 2.0f) : range(0.7f, 1.5f);
    p.rise = wet ? -7.0f : 0.25f;
    p.drag = wet ? 0.5f : 1.8f;
    if (surface == Surface::Dirt) { p.r = 0.30f; p.g = 0.225f; p.b = 0.14f; }
    else if (surface == Surface::Grass) { p.r = 0.23f; p.g = 0.20f; p.b = 0.12f; }
    else { p.r = p.g = p.b = 0.50f; }
    p.density = wet ? 0.5f : loose ? (surface == Surface::Dirt ? 0.50f : 0.32f) : 0.16f + 0.22f * slip;
    p.seed = random(); p.turn = random(); p.spin = range(-0.08f, 0.08f);
    add(p);
}

// Air from the rotor hits the ground and rolls outward, taking dust or spray along.
void Effects::downwash(Vec3 ground, float height, float load, Surface surface, float dt) {
    const float near = clampf(1 - height / 11.0f, 0, 1) * clampf(load, 0, 1.3f);
    const float dusty = surface == Surface::Dirt ? 1.0f : surface == Surface::Water ? 1.1f : surface == Surface::Grass ? 0.55f : 0.30f;
    if (near < 0.05f || !often(46 * near * (0.45f + dusty), dt)) return;
    const float a = range(0, 6.2831853f), out = range(2.0f, 4.6f);
    const Vec3 way{std::cos(a), 0, std::sin(a)};
    Particle p{};
    p.position = ground + way * out + Vec3{0, 0.15f, 0};
    p.velocity = way * range(6, 10) * (0.5f + near * 0.5f) + Vec3{0, range(0.1f, 0.7f), 0};
    p.size = range(0.25f, 0.5f);
    p.grow = range(1.1f, 2.0f);
    p.life = range(0.8f, 1.5f);
    p.rise = 0.5f;
    p.drag = 1.5f;
    if (surface == Surface::Water) { p.r = p.g = 0.55f; p.b = 0.58f; }
    else if (surface == Surface::Dirt) { p.r = 0.30f; p.g = 0.225f; p.b = 0.14f; }
    else if (surface == Surface::Grass) { p.r = 0.22f; p.g = 0.205f; p.b = 0.13f; }
    else { p.r = 0.36f; p.g = 0.34f; p.b = 0.31f; }
    p.density = 0.30f * near * (0.4f + dusty);
    p.seed = random(); p.turn = random(); p.spin = range(-0.1f, 0.1f);
    add(p);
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
    for (int i = 0, n = std::max(1, int(3 * smoke + 0.5f)); i < n; ++i) {
        const float k = (float(i) + random()) / float(n);
        Particle p{};
        p.position = at + along * (0.03f + 0.10f * k);
        p.velocity = along * (1.0f + 7.0f * k) * range(0.8f, 1.2f) + scatter(0.55f);
        p.size = range(0.030f, 0.055f) * (0.8f + 0.4f * fire);
        p.grow = range(0.15f, 0.28f) * std::max(0.7f + 0.3f * smoke, fire * 1.1f);
        p.life = range(0.7f, 1.5f) * (0.8f + 0.2f * smoke);
        p.rise = range(0.10f, 0.35f);
        p.drag = range(5.0f, 7.5f);
        p.r = 0.46f; p.g = 0.47f; p.b = 0.49f;
        p.density = range(0.50f, 0.72f);
        p.seed = random(); p.turn = random(); p.spin = range(-0.12f, 0.12f);
        p.soft = 0.025f;
        add(p);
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
    p.r = 0.50f; p.g = 0.52f; p.b = 0.55f;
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
        if (what == 2) { p.r = 0.24f; p.g = 0.19f; p.b = 0.12f; }
        else if (what == 3) { p.r = p.g = 0.55f; p.b = 0.58f; }
        else if (what == 4) { p.r = 0.20f; p.g = 0.19f; p.b = 0.16f; }
        else { p.r = 0.40f; p.g = 0.38f; p.b = 0.35f; }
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
    if (what == 2) { p.r = 0.24f; p.g = 0.19f; p.b = 0.12f; }
    else if (what == 3) { p.r = p.g = 0.55f; p.b = 0.58f; }
    else if (what == 1) { p.r = p.g = p.b = 0.25f; }
    else { p.r = 0.42f; p.g = 0.39f; p.b = 0.35f; }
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
    const float bad = 1 - health / 0.78f;
    if (often(4 + 13 * bad, dt)) {
        Particle p{};
        p.position = at + scatter(0.18f);
        p.velocity = velocity * 0.45f + Vec3{0, range(0.7f, 1.3f), 0} + scatter(0.25f);
        p.size = 0.14f + 0.10f * bad;
        p.grow = 0.55f + 0.5f * bad;
        p.life = range(1.6f, 2.6f) + 1.6f * bad;
        p.rise = 0.55f;
        p.drag = 0.9f;
        const float shade = mixf(0.55f, 0.035f, clampf(bad * 1.25f, 0, 1));
        p.r = p.g = p.b = shade;
        p.density = 0.20f + 0.35f * bad;
        p.seed = random(); p.turn = random(); p.spin = range(-0.06f, 0.06f);
        add(p);
    }
    if (health < 0.12f && often(26, dt)) {
        Particle p{};
        p.position = at + Vec3{range(-0.3f, 0.3f), -0.05f, range(-0.25f, 0.25f)};
        p.velocity = velocity * 0.9f + Vec3{0, range(0.6f, 1.4f), 0};
        p.size = range(0.07f, 0.15f);
        p.grow = -0.10f;
        p.life = range(0.2f, 0.45f);
        p.rise = 1.5f;
        p.drag = 1.0f;
        p.r = 0.9f; p.g = range(0.22f, 0.42f); p.b = 0.04f;
        p.density = 0.55f;
        p.stretch = 0.08f;
        p.glow = true;
        add(p);
    }
}

void Effects::draw(DrawList& out, Vec3 eye) const {
    const auto byte = [](float v) { return uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f); };
    std::vector<std::pair<float, const Particle*>> order;
    std::vector<Particle> balls;
    addClouds(&balls, eye);
    order.reserve(puffs_.size() + balls.size());
    for (const Particle& p : balls) order.push_back({dot(p.position - eye, p.position - eye), &p});
    for (const Particle& p : puffs_) order.push_back({dot(p.position - eye, p.position - eye), &p});
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [far, q] : order) {
        const Particle& p = *q;
        const float t = p.age / p.life, in = clampf(p.age / p.soft, 0, 1);
        const float density = p.density * (p.glow ? 1 - t * t : in * (1 - t) * (1 - t * 0.4f));
        out.puffs.push_back({{p.position.x, p.position.y, p.position.z}, std::max(p.size, 0.005f), {byte(p.r), byte(p.g), byte(p.b), byte(density)},
                             {byte(p.turn - std::floor(p.turn)), p.flame ? p.flame : uint8_t(p.glow ? 255 : 0), byte(p.seed), byte(p.stretch)}});
    }
    for (const Bit& b : bits_) {
        const float s = std::sin(b.angle * 0.5f), shrink = clampf((b.life - b.age) * 2, 0, 1);
        out.add(Shape::Cube, {b.position, {b.axis.x * s, b.axis.y * s, b.axis.z * s, std::cos(b.angle * 0.5f)}}, b.half * shrink, b.paint);
    }
}

}  // namespace vern
