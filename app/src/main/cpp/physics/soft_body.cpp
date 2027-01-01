#include "soft_body.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {
constexpr float kSoft = 0.15f, kGive = 0.20f;
constexpr float kFriction = 0.45f;
constexpr float kFurthest = 1.1f;     // no part moves further than this, whatever happens
constexpr float kSpike = 0.13f;       // how far a point may stand out from those around it
constexpr float kShortest = 0.22f;    // a crushed beam cannot get shorter than this share of its length
}

SoftBody::SoftBody(const Cage& cage) : cage_(&cage) {
    for (const SoftNode& n : cage.nodes) position_.push_back(n.rest);
    before_ = position_;
    velocity_.resize(position_.size());
    live_.resize(position_.size());
    around_.resize(position_.size());
    for (const SoftBeam& b : cage.beams) length_.push_back(b.length);
}

void SoftBody::rest() {
    awake_ = 0;
    calm_ = 0;
    std::fill(velocity_.begin(), velocity_.end(), Vec3{});
    for (size_t i = 0; i < length_.size(); ++i) length_[i] = length(position_[cage_->beams[i].a] - position_[cage_->beams[i].b]);
}

void SoftBody::step(float dt, Chassis& chassis, std::vector<SoftContact> contacts, std::vector<SoftPush>* pushes) {
    const float h = dt / float(kSteps);
    const auto& nodes = cage_->nodes;
    const auto& beams = cage_->beams;
    Vec3 lastVelocity = chassis.velocity, lastSpin = chassis.spin;

    // A hit on the nose does nothing to the boot: work out only the part of the
    // car near a contact, and whatever is still moving.
    float near = 1e9f, far = -1e9f;
    for (const SoftContact& c : contacts) {
        near = std::min(near, nodes[c.node].rest.z);
        far = std::max(far, nodes[c.node].rest.z);
    }
    moving_.clear();
    for (size_t i = 0; i < nodes.size(); ++i) {
        const float z = nodes[i].rest.z;
        live_[i] = (z > near - 1.1f && z < far + 1.1f) || dot(velocity_[i], velocity_[i]) > 0.3f;
        if (!live_[i]) velocity_[i] = {};
        else if (nodes[i].inverseMass > 0) moving_.push_back(uint16_t(i));
    }
    working_.clear();
    for (size_t i = 0; i < beams.size(); ++i) {
        const SoftBeam& b = beams[i];
        if (!live_[b.a] || !live_[b.b]) continue;
        working_.push_back({b.a, b.b, uint16_t(i), nodes[b.a].inverseMass, nodes[b.b].inverseMass, b.yield * h * h, b.length, length_[i]});
    }
    for (int s = 0; s < kSteps; ++s) {
        // The cage is measured from the cabin. When the cabin slows down,
        // everything in front of it seems to rush forward, as it should.
        const Vec3 change = chassis.velocity - lastVelocity, twist = chassis.spin - lastSpin;
        lastVelocity = chassis.velocity;
        lastSpin = chassis.spin;
        for (uint16_t i : moving_) {
            before_[i] = position_[i];
            velocity_[i] = velocity_[i] - change - cross(twist, position_[i] - chassis.centre);
            position_[i] = position_[i] + velocity_[i] * h;
        }

        // Beams: pull each pair back to its length, with no more force than the
        // metal can take. What is left over, the beam gives way to, for good.
        for (Work& b : working_) {
            const float w = b.wa + b.wb;
            const Vec3 d = position_[b.b] - position_[b.a];
            const float square = dot(d, d);
            if (square < 1e-10f) continue;
            const float now = std::sqrt(square);
            const float crushed = std::max(0.0f, 1 - b.length / b.whole);  // folded metal gets harder to fold
            const float most = b.most * (1 + 5 * crushed * crushed);
            float pull = (now - b.length) / w;
            if (std::fabs(pull) > most) {
                pull = pull > 0 ? most : -most;
                const float left = now - pull * w;
                b.length = clampf(left, b.whole * kShortest, b.whole * 1.5f);
                if (left < b.length) pull = (now - b.length) / w;  // squashed solid: it gives no further
            } else if (std::fabs(pull) > most * kSoft && crushed < 1 - kShortest * 1.2f) {
                b.length = mixf(b.length, now, kGive);  // metal is no spring: most of a knock is soaked up
            }
            const Vec3 push = d * (pull / now);
            position_[b.a] = position_[b.a] + push * b.wa;
            position_[b.b] = position_[b.b] - push * b.wb;
            if (b.wa == 0) chassis.push(push * (1 / h), position_[b.a]);
            if (b.wb == 0) chassis.push(push * (-1 / h), position_[b.b]);
        }

        // Surfaces.
        for (SoftContact& c : contacts) {
            const Vec3 slide = c.velocity - chassis.velocityAt(c.point);
            c.point = c.point + slide * h;
            const float w = nodes[c.node].inverseMass;
            if (w == 0) continue;
            Vec3& p = position_[c.node];
            // Never pushed out faster than the surface arrives, plus a little to recover lost ground.
            const float deep = std::min(-dot(p - c.point, c.normal), 0.004f + length(slide) * h * 1.5f);
            if (deep <= 0) continue;
            Vec3 fix = c.normal * deep;
            Vec3 along = (p - before_[c.node]) - slide * h;
            along = along - c.normal * dot(along, c.normal);
            const float rub = length(along);
            if (rub > 1e-6f) fix = fix - along * (std::min(rub, kFriction * deep) / rub);
            p = p + fix;
            if (c.other >= 0 && pushes) {
                const Vec3 back = fix * (-1 / (w * h));
                (*pushes)[size_t(c.other)].impulse = (*pushes)[size_t(c.other)].impulse + back;
                (*pushes)[size_t(c.other)].twist = (*pushes)[size_t(c.other)].twist + cross(p, back);
            }
            if (dot(slide, slide) > 0.5f * 0.5f) awake_ = std::max(awake_, 0.20f);  // leaning on something is not a crash
        }

        float fastest = 0;
        for (uint16_t i : moving_) {
            const Vec3 away = position_[i] - nodes[i].rest;
            const float far = length(away);
            if (!(far < kFurthest)) {
                position_[i] = far > 0 && std::isfinite(far) ? nodes[i].rest + away * (kFurthest / far) : nodes[i].rest;
                before_[i] = position_[i];
            }
            velocity_[i] = (position_[i] - before_[i]) * (0.996f / h);
            fastest = std::max(fastest, dot(velocity_[i], velocity_[i]));
        }
        if (fastest > 0.6f * 0.6f) awake_ = std::max(awake_, 0.06f);
    }
    for (const Work& b : working_) length_[b.beam] = b.length;

    // Sheet metal resists being drawn out into a spike: a point that has gone much
    // further than its neighbours is brought back towards them.
    std::fill(around_.begin(), around_.end(), Around{});
    for (const Work& b : working_) {
        const Vec3 ma = position_[b.a] - nodes[b.a].rest, mb = position_[b.b] - nodes[b.b].rest;
        around_[b.a].sum = around_[b.a].sum + mb; ++around_[b.a].count;
        around_[b.b].sum = around_[b.b].sum + ma; ++around_[b.b].count;
    }
    for (uint16_t i : moving_) {
        if (around_[i].count < 3) continue;
        const Vec3 mean = around_[i].sum * (1 / float(around_[i].count)), ahead = position_[i] - nodes[i].rest - mean;
        const float far = length(ahead);
        if (far <= kSpike) continue;
        position_[i] = position_[i] - ahead * (0.4f * (far - kSpike) / far);
        velocity_[i] = velocity_[i] * 0.7f;
    }
    awake_ -= dt;
    // Lying still, or rocking on its own crushed metal: the crash is over.
    const bool calm = dot(chassis.velocity, chassis.velocity) < 0.8f * 0.8f && dot(chassis.spin, chassis.spin) < 1.0f;
    calm_ = calm ? calm_ + dt : 0;
    if (calm_ > 0.35f) awake_ = 0;
    dented_ = true;
    ++version_;
    if (awake_ <= 0) rest();
}

void SoftBody::setShape(const std::vector<Vec3>& moved) {
    dented_ = false;
    for (size_t i = 0; i < position_.size(); ++i) {
        const Vec3 m = i < moved.size() ? moved[i] : Vec3{};
        position_[i] = cage_->nodes[i].rest + m;
        dented_ |= dot(m, m) > 1e-6f;
    }
    ++version_;
    rest();
}

void SoftBody::mend(float amount) {
    std::vector<Vec3> m(position_.size());
    bool any = false;
    for (size_t i = 0; i < m.size(); ++i) {
        m[i] = moved(i);
        const float far = length(m[i]), keep = std::max(0.0f, far - amount * 0.8f);
        m[i] = far > 1e-5f ? m[i] * (keep / far) : Vec3{};
        any |= keep > 0.004f;
    }
    setShape(any ? m : std::vector<Vec3>{});
}

}  // namespace vern
