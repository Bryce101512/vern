#include "damage.h"

#include <algorithm>
#include <cmath>

#include "../physics/jeep_spec.h"

namespace vern {
namespace {

constexpr float kReach = 0.95f;       // how far around a hit the metal moves
constexpr float kDeepest = 0.46f;

}  // namespace

bool addDent(Dents& dents, Vec3 at, Vec3 into, float speed) {
    const float depth = clampf((speed - 2.2f) * 0.026f, 0, 0.34f);
    if (depth < 0.012f) return false;
    Dent* near = nullptr;
    float best = dents.size() >= kMaxDents ? 1e9f : 0.50f;
    for (Dent& d : dents)
        if (const float far = length(d.at - at); far < best) { best = far; near = &d; }
    if (!near) {
        dents.push_back({at, into * depth});
        return true;
    }
    near->at = mix(near->at, at, 0.3f);
    near->push = near->push + into * (depth * 0.7f);  // already crushed metal gives less
    if (const float l = length(near->push); l > kDeepest) near->push = near->push * (kDeepest / l);
    return true;
}

void repairDents(Dents& dents, float amount) {
    for (Dent& d : dents) d.push = d.push - normalize(d.push) * std::min(length(d.push), amount * kDeepest);
    dents.erase(std::remove_if(dents.begin(), dents.end(), [](const Dent& d) { return length(d.push) < 0.008f; }), dents.end());
}

Vec3 bend(const Dents& dents, Vec3 p) {
    Vec3 moved;
    for (const Dent& d : dents) {
        const float t = length(p - d.at) / kReach;
        if (t < 1) moved = moved + d.push * ((1 - t * t) * (1 - t * t));
    }
    return p + moved;
}

float frontDamage(const Dents& dents) {
    float sum = 0;
    for (const Dent& d : dents) if (d.at.z < -0.75f) sum += length(d.push);
    return sum;
}
float rearDamage(const Dents& dents) {
    float sum = 0;
    for (const Dent& d : dents) if (d.at.z > 1.4f) sum += length(d.push);
    return sum;
}
float engineHealth(const Dents& dents) { return 1 - clampf((frontDamage(dents) - 0.10f) / 0.75f, 0, 1); }

float steeringPull(const Dents& dents) {
    float sum = 0;
    for (const Dent& d : dents)
        if (d.at.z < -0.75f) sum += length(d.push) * clampf(d.at.x / 0.5f, -1, 1);
    return clampf(sum * 0.16f, -0.09f, 0.09f);
}

bool tyreFlat(const Dents& dents, int wheel) {
    const Vec3 c = jeep::wheelTop(wheel) - Vec3{0, 0.25f, 0};
    float sum = 0;
    for (const Dent& d : dents) if (length(d.at - c) < 0.62f) sum += length(d.push);
    return sum > 0.20f;
}

}  // namespace vern
