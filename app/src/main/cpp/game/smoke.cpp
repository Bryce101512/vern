#include "smoke.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {

//                         colour                      second colour              rise  cool   burn  fall  drag  swirl eddy  spread mix   life  ragged crisp grain forward tall
constexpr SmokeProfile kProfiles[size_t(SmokeKind::Count)] = {
    /* Gun     */ {{0.74f, 0.76f, 0.80f}, {0.74f, 0.76f, 0.80f}, 2.2f, 0.80f, 4.0f, 0.00f, 4.2f, 0.30f, 0.30f, 0.0060f, 0.090f, 2.8f, 0.80f, 0.35f, 0.50f, 0.60f},
    /* Blast   */ {{0.17f, 0.155f, 0.14f}, {0.46f, 0.41f, 0.34f}, 4.2f, 0.16f, 2.1f, 0.10f, 1.9f, 0.70f, 2.8f, 0.110f, 0.120f, 14.0f, 0.95f, 0.85f, 0.46f, 0.30f},
    /* Vehicle */ {{0.70f, 0.71f, 0.72f}, {0.060f, 0.058f, 0.057f}, 3.4f, 0.30f, 2.0f, 0.00f, 1.5f, 0.55f, 1.6f, 0.045f, 0.095f, 8.0f, 0.85f, 0.60f, 0.48f, 0.35f},
    /* Flame   */ {{0.050f, 0.040f, 0.034f}, {0.050f, 0.040f, 0.034f}, 7.5f, 0.50f, 1.5f, 0.00f, 2.4f, 0.55f, 0.50f, 0.012f, 0.050f, 1.0f, 0.97f, 0.90f, 0.62f, 0.25f, 2.1f},
    /* Fire    */ {{0.050f, 0.043f, 0.038f}, {0.20f, 0.18f, 0.16f}, 5.0f, 0.24f, 1.9f, 0.00f, 1.3f, 0.80f, 1.6f, 0.050f, 0.090f, 11.0f, 0.95f, 0.85f, 0.48f, 0.25f},
    /* Dust    */ {{0.50f, 0.42f, 0.32f}, {0.52f, 0.51f, 0.49f}, 0.0f, 1.00f, 9.0f, 0.22f, 2.2f, 0.60f, 1.8f, 0.100f, 0.120f, 6.0f, 0.52f, 0.30f, 0.44f, 0.55f},
    /* Thick   */ {{0.78f, 0.79f, 0.80f}, {0.78f, 0.79f, 0.80f}, 0.8f, 0.50f, 9.0f, 0.00f, 1.6f, 0.50f, 1.6f, 0.050f, 0.100f, 8.0f, 0.80f, 0.55f, 0.50f, 0.60f}};

constexpr Vec3 kWind{1.05f, 0, 0.50f};

// As a parcel grows, its smoke is spread over more air. A little less than the whole volume, because only its rim mixes.
float room(float radius) { return radius * radius * std::sqrt(radius); }

// Air that stirs without piling up anywhere: slanting waves, each blowing across its own direction. Their
// lengths do not fit each other, so it never repeats.
struct Wave { Vec3 along, blows; float rate, phase; };
constexpr int kWaves = 9;
const Wave* waves() {
    static const auto made = [] {
        struct { Wave w[kWaves]; } m;
        uint32_t dice = 77123;
        const auto r = [&] { dice = dice * 1664525u + 1013904223u; return float(dice >> 8) / 16777216.0f * 2 - 1; };
        for (Wave& w : m.w) {
            const Vec3 d = normalize(Vec3{r(), r() * 0.8f, r()});
            w.along = d * (6.2831853f * (0.75f + 0.25f * r() + 0.35f));
            w.blows = normalize(cross(d, normalize(Vec3{r(), r(), r()}))) * (1.41f / std::sqrt(float(kWaves) / 3.0f));
            w.rate = 1.1f + 0.7f * r();
            w.phase = 3.14f * r();
        }
        return m;
    }();
    return made.w;
}
Vec3 stir(Vec3 p, float t) {  // about one metre per second, over about one metre
    Vec3 sum;
    const Wave* w = waves();
    for (int i = 0; i < kWaves; ++i) sum = sum + w[i].blows * std::sin(dot(w[i].along, p) + w[i].rate * t + w[i].phase);
    return sum * 0.58f;
}
Vec3 eddies(Vec3 p, float t, float size) { const float k = 1 / size; return stir(p * k, t * 0.9f * k + 3.1f) + stir(p * (2.3f * k) + Vec3{11.3f, 4.7f, 8.1f}, t * 1.7f * k) * 0.55f; }

Quat spun(Quat q, Vec3 w, float dt) {
    const float a = length(w) * dt;
    if (a < 1e-6f) return q;
    const Vec3 n = normalize(w);
    const float s = std::sin(a * 0.5f);
    return normalize(Quat{n.x * s, n.y * s, n.z * s, std::cos(a * 0.5f)} * q);
}

float hash(uint32_t n) { n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15; return float(n >> 8) / 16777216.0f; }

}  // namespace

const SmokeProfile& smokeProfile(SmokeKind kind) { return kProfiles[size_t(kind)]; }

// Slower near the ground, gusting, and never from quite the same side.
Vec3 Smoke::airAt(Vec3 p, float ground) const {
    const float t = clock_, high = 0.28f + 0.72f * smooth01((p.y - ground) / 7.0f);
    const float gust = 1 + 0.34f * std::sin(t * 0.41f + p.x * 0.05f) + 0.22f * std::sin(t * 0.97f + p.z * 0.07f + 1.3f) + 0.12f * std::sin(t * 2.13f + p.x * 0.11f);
    const float veer = 0.35f * std::sin(t * 0.137f) + 0.2f * std::sin(t * 0.31f + 2.0f);
    return rotate(yawRotation(veer), kWind) * (high * gust);
}

void Smoke::makeRoom() {
    while (clouds_.size() > kMostClouds || (parcels() > kMostParcels && !clouds_.empty())) {
        // The cloud that has been quiet longest goes, or else the oldest parcel of the largest one.
        auto worst = clouds_.begin();
        for (auto c = clouds_.begin(); c != clouds_.end(); ++c) if (c->quiet > worst->quiet) worst = c;
        if (worst->quiet > 3.0f || clouds_.size() > kMostClouds) { clouds_.erase(worst); continue; }
        for (auto c = clouds_.begin(); c != clouds_.end(); ++c) if (c->parcels.size() > worst->parcels.size()) worst = c;
        if (worst->parcels.empty()) { clouds_.erase(worst); continue; }
        worst->parcels.erase(worst->parcels.begin());
    }
}

Smoke::Cloud& Smoke::begin(SmokeKind kind, Vec3 at, float ground) {
    clouds_.emplace_back();
    Cloud& c = clouds_.back();
    c.kind = kind;
    c.color[0] = smokeProfile(kind).color;
    c.color[1] = smokeProfile(kind).second;
    c.source = at;
    c.ground = ground;
    makeRoom();  // never takes the newest: it has not been quiet at all
    return clouds_.back();
}

Smoke::Cloud& Smoke::keepOn(SmokeKind kind, Vec3 at, float ground, float within, const Vec3* color) {
    Cloud* best = nullptr;
    float nearest = within;
    for (Cloud& c : clouds_) {
        const float far = length(c.source - at);
        if (c.kind == kind && c.quiet < 1.2f && far < nearest && (!color || length(c.color[0] - *color) < 0.02f)) { nearest = far; best = &c; }
    }
    if (!best) {
        Cloud& made = begin(kind, at, ground);
        if (color) made.color[0] = *color;
        return made;
    }
    best->source = at;
    best->ground = ground;
    return *best;
}

Smoke::Parcel& Smoke::add(Cloud& c, Vec3 at, Vec3 velocity, float radius, float thick, float heat, float tint) {
    if (c.parcels.size() >= kMostEach) c.parcels.erase(c.parcels.begin());
    const SmokeProfile& k = smokeProfile(c.kind);
    Parcel p{};
    p.at = at;
    p.velocity = velocity;
    p.radius = radius;
    p.mass = thick * room(radius);
    p.heat = heat;
    p.warm = std::min(heat, 1.0f);
    p.life = k.life * range(0.75f, 1.15f);
    p.tint = tint;
    p.ragged = k.ragged * range(0.85f, 1.1f);
    p.grain = k.grain * range(0.85f, 1.2f);
    p.soft = 0.05f;
    p.turn = normalize(Quat{range(-1, 1), range(-1, 1), range(-1, 1), range(-1, 1)});
    p.spin = k.tall > 1 ? Vec3{} : scatter(0.55f);
    if (k.tall > 1) p.turn = yawRotation(range(0, 6.28f));  // what is drawn out upward stays upright
    p.noise = {range(0, 1), range(0, 1), range(0, 1)};
    p.drift = scatter(0.045f);
    c.parcels.push_back(p);
    c.quiet = 0;
    return c.parcels.back();
}

void Smoke::step(Cloud& c, float dt, const PhysicsWorld* physics) {
    const SmokeProfile& k = smokeProfile(c.kind);
    c.quiet += dt;
    c.age += dt;
    if (c.ring.strength > 0.05f) {
        c.ring.at = c.ring.at + (Vec3{0, c.ring.rising, 0} + airAt(c.ring.at, c.ground) * 0.5f) * dt;
        c.ring.radius += c.ring.strength * 0.16f * dt;
        c.ring.strength *= std::exp(-0.62f * dt);
        c.ring.rising *= std::exp(-0.50f * dt);
    }
    ++c.turnOfWalls;
    const float eddy = k.eddy * c.size;
    for (size_t i = 0; i < c.parcels.size(); ++i) {
        Parcel& p = c.parcels[i];
        p.age += dt;
        Vec3 air = airAt(p.at, c.ground) + eddies(p.at, clock_, eddy) * (k.swirl * c.size * smooth01(p.age / 0.5f));
        if (c.ring.strength > 0.05f) {  // up through the middle, out over the top, down outside
            const Vec3 d = p.at - c.ring.at;
            const float out = std::hypot(d.x, d.z), a = out - c.ring.radius, big = std::max(0.4f, c.ring.radius * 0.95f);
            const float pull = c.ring.strength * std::exp(-(a * a + d.y * d.y) / (big * big)) / (big * 0.55f);
            const Vec3 way = out > 0.01f ? Vec3{d.x / out, 0, d.z / out} : Vec3{};
            air = air + way * (pull * d.y) + Vec3{0, -pull * a + c.ring.rising * 0.6f * std::exp(-(out * out + d.y * d.y) / (big * big * 4)), 0};
            p.spin = mix(p.spin, cross(Vec3{0, 1, 0}, way) * (c.ring.strength / big * 0.55f), easing(3, dt));
        }
        for (const Blower& b : blowers_) {  // down under the rotor, and out along the ground
            const Vec3 d = p.at - b.hub;
            const float out = std::hypot(d.x, d.z), below = -d.y, above = p.at.y - c.ground;
            if (below < 0 || below > 24 || out > b.reach * 3.2f) continue;
            const float fade = (1 - below / 24) * std::exp(-(out * out) / (b.reach * b.reach * 2.2f)), low = std::exp(-above / 1.6f);
            const Vec3 way = out > 0.05f ? Vec3{d.x / out, 0, d.z / out} : Vec3{};
            air = air + Vec3{0, -b.speed * fade * (1 - low), 0} + way * (b.speed * 0.75f * low * (1 - below / 24) * std::min(1.0f, out / b.reach) * std::exp(-std::max(0.0f, out - b.reach * 0.8f) / (b.reach * 0.45f)));
            // Where it runs out of breath it rolls up, and is drawn back in above.
            const float rim = (out - b.reach * 1.45f) / (b.reach * 0.40f), over = (above - 2.2f) / 1.3f;
            air = air + Vec3{0, b.speed * 0.28f * (1 - below / 24) * std::exp(-rim * rim) * std::exp(-above / 3.5f), 0} - way * (b.speed * 0.20f * std::exp(-over * over) * std::exp(-rim * rim * 0.4f));
        }
        const Vec3 slip = p.velocity - air;
        const float was = p.radius;
        p.radius += (k.mix * length(slip) + k.spread / (2 * std::max(p.radius, 0.02f))) * dt;
        const float share = was / p.radius;  // the air it takes in has to be brought up to speed, and cools it
        p.velocity = air + slip * (std::exp(-k.drag * dt) * share * share) + Vec3{0, (p.warm * k.rise - k.fall) * dt, 0};
        p.heat *= std::exp(-k.burn * dt) * share;
        p.warm *= std::exp(-k.cool * dt) * share;
        p.grow = (p.radius - was) / dt;
        p.at = p.at + p.velocity * dt;
        // It flattens out on the ground, and slides along walls.
        const float low = c.ground + 0.42f * p.radius;
        if (p.at.y < low) {
            p.at.y += (low - p.at.y) * easing(9, dt);
            if (p.velocity.y < 0) { p.velocity.x *= 1 + 0.4f * dt; p.velocity.z *= 1 + 0.4f * dt; p.velocity.y *= std::exp(-10 * dt); }
        }
        if (physics && p.radius > 0.25f && (c.turnOfWalls + i) % 8 == 0) {
            const float speed = length(p.velocity);
            if (speed > 0.15f) {
                const Vec3 way = p.velocity * (1 / speed);
                const float room = 0.45f * p.radius + speed * dt * 8, far = physics->raycast(p.at, way, room, true);
                if (far < room) {  // turn it along whichever side is open
                    const Vec3 side = normalize(cross(way, {0, 1, 0}));
                    const float l = physics->raycast(p.at, side * -1.0f, 2.0f, true), r = physics->raycast(p.at, side, 2.0f, true);
                    p.velocity = (side * (r > l ? 0.5f : -0.5f) + Vec3{0, 0.55f, 0}) * speed;
                }
            }
        }
        p.turn = spun(p.turn, p.spin, dt);
        p.noise = p.noise + p.drift * dt;
    }
    c.parcels.erase(std::remove_if(c.parcels.begin(), c.parcels.end(), [](const Parcel& p) { return p.age >= p.life || p.mass / room(p.radius) * p.radius < 0.012f; }), c.parcels.end());
}

void Smoke::update(float dt, const PhysicsWorld* physics) {
    // Even steps, so that it moves the same at any frame rate.
    constexpr float kStep = 1.0f / 60;
    owed_ = std::min(owed_ + dt, 4 * kStep);
    while (owed_ >= kStep) {
        owed_ -= kStep;
        clock_ += kStep;
        for (Cloud& c : clouds_) step(c, kStep, physics);
    }
    clouds_.remove_if([](const Cloud& c) { return c.parcels.empty() && c.quiet > 1.5f; });
    makeRoom();
    blowers_.clear();
}

void Smoke::thick(Vec3 at, float strength, float age) {
    if (strength > 0.01f && grenades_.size() < 8) grenades_.push_back({at, strength, age});
}

// A dome that fills from the middle: parcels shoot up out of the grenade, lean out to their places, roll there for a
// while and are replaced. Six large slow ones underneath close every gap.
void Smoke::grenadeParcels(const Grenade& g, std::vector<SmokeParcel>* out) const {
    const SmokeProfile& k = smokeProfile(SmokeKind::Thick);
    const float s = g.strength, t = g.age;
    const Vec3 wind = kWind * 0.16f;
    for (int i = 0; i < 6; ++i) {
        const float a = float(i) * 1.2566f + t * 0.045f;
        SmokeParcel p;
        p.at = g.at + (i == 5 ? Vec3{0, 1.9f, 0} : Vec3{std::cos(a) * 1.75f, 1.05f + 0.15f * std::sin(t * 0.5f + float(i)), std::sin(a) * 1.75f}) * s;
        p.radius = 2.75f * (0.25f + 0.75f * s);
        p.turn = spun(normalize(Quat{hash(uint32_t(i) + 11) - 0.5f, hash(uint32_t(i) + 23) - 0.5f, hash(uint32_t(i) + 37) - 0.5f, 0.7f}), {0.07f, 0.11f * (i & 1 ? 1.0f : -1.0f), 0.05f}, t);
        p.noise = Vec3{hash(uint32_t(i) + 41), hash(uint32_t(i) + 53), hash(uint32_t(i) + 67)} + Vec3{0.011f, 0.019f, -0.013f} * t;
        p.grain = k.grain * 0.8f;
        p.thick = 0.45f * std::min(1.0f, 0.25f + s);
        p.ragged = 0.55f;
        out->push_back(p);
    }
    constexpr int kParcels = 34;
    for (int i = 0; i < kParcels; ++i) {
        const uint32_t seed = uint32_t(i) * 131u;
        const float period = 6.0f + 3.0f * hash(seed + 1), first = 2.6f * float(i) / kParcels;  // all of them out within three seconds
        if (t < first) continue;
        const uint32_t round = uint32_t((t - first) / period);
        const float a = t - first - float(round) * period, u = a / period;
        const auto dice = [&](uint32_t n) { return hash(seed * 7u + round * 977u + n); };
        const float turn = float(i) * 2.39996f + dice(2) * 1.2f, up = 0.06f + 0.94f * std::pow((float(i) + dice(3)) / kParcels, 0.8f);
        const float side = std::sqrt(std::max(0.0f, 1 - up * up)), reach = 3.05f * (0.70f + 0.30f * dice(4)) * s;
        const Vec3 goal{std::cos(turn) * side * reach, 0.45f + up * 2.9f * s, std::sin(turn) * side * reach};
        const float go = 1 - std::exp(-a * 1.25f), jet = std::exp(-a * 1.6f);
        SmokeParcel p;
        p.at = g.at + Vec3{goal.x * go, 0.15f + goal.y * (go + 0.35f * jet * std::min(1.0f, a * 3)), goal.z * go} + wind * a + stir(goal * 0.45f + Vec3{float(i), 0, 0}, t * 0.55f) * (0.42f * go);
        p.radius = (0.28f + 1.55f * (1 - std::exp(-a * 0.75f))) * (0.45f + 0.55f * s);
        p.turn = spun(normalize(Quat{dice(5) - 0.5f, dice(6) - 0.5f, dice(7) - 0.5f, dice(8) - 0.5f}), normalize(cross({0, 1, 0}, goal) + Vec3{0, 0.01f, 0}) * (0.25f + 0.9f * jet), a);
        p.noise = Vec3{dice(9), dice(10), dice(11)} + Vec3{dice(12) - 0.5f, dice(13) - 0.5f, dice(14) - 0.5f} * (0.06f * a);
        p.grain = k.grain * (0.85f + 0.35f * dice(15));
        p.thick = (0.62f + 4.5f * std::exp(-a * 1.3f)) * smooth01(a / 0.25f) * smooth01((1 - u) / 0.35f);
        p.ragged = k.ragged;
        p.heat = 0;
        if (p.thick > 0.01f) out->push_back(p);
    }
}

void Smoke::show(std::vector<SmokeCloud>* clouds, std::vector<SmokeParcel>* parcels) {
    for (Cloud& c : clouds_) {
        const SmokeProfile& k = smokeProfile(c.kind);
        SmokeCloud look;
        look.first = uint32_t(parcels->size());
        for (const Parcel& p : c.parcels) {
            SmokeParcel s;  // where it has got to since the last step
            s.at = p.at + p.velocity * owed_;
            s.radius = p.radius + p.grow * owed_;
            s.turn = spun(p.turn, p.spin, owed_);
            s.noise = p.noise + p.drift * owed_;
            s.grain = p.grain;
            const float age = p.age + owed_;
            s.thick = p.mass / room(s.radius) * smooth01(age / p.soft) * (1 - smooth01((age / p.life - 0.55f) / 0.45f));
            s.heat = std::min(p.heat, 1.0f);
            s.ragged = clampf(p.ragged, 0, 0.98f);
            s.tint = p.tint;
            if (s.thick * s.radius > 0.006f) parcels->push_back(s);
        }
        look.count = uint32_t(parcels->size()) - look.first;
        look.color[0] = c.color[0];
        look.color[1] = c.color[1];
        look.crisp = k.crisp;
        look.forward = k.forward;
        look.tall = k.tall;
        look.solid = &c.solid;
        look.time = c.age + owed_;
        if (look.count) clouds->push_back(look);
    }
    for (size_t i = 0; i < grenades_.size(); ++i) {
        const SmokeProfile& k = smokeProfile(SmokeKind::Thick);
        SmokeCloud look;
        look.first = uint32_t(parcels->size());
        grenadeParcels(grenades_[i], parcels);
        look.count = uint32_t(parcels->size()) - look.first;
        look.color[0] = k.color;
        look.color[1] = k.second;
        look.crisp = k.crisp;
        look.forward = k.forward;
        look.solid = &thickSolid_[i];
        look.time = grenades_[i].age;
        clouds->push_back(look);
    }
}

}  // namespace vern
