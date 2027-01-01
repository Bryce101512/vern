#include "car_skin.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {

// Smooth bumps, about 7 cm across, that are always in the same place on the car.
float crease(Vec3 p) {
    return std::sin(p.x * 41 + std::sin(p.z * 23) * 1.7f) * std::sin(p.z * 37 + std::sin(p.y * 29) * 1.3f) + 0.5f * std::sin(p.y * 61 + p.x * 53 + p.z * 47);
}

}  // namespace

void CarSkin::follow(const CarModel& model, const SoftBody& metal) {
    if (version_ == metal.version()) return;
    version_ = metal.version();
    const size_t n = model.skin.size();
    place_.resize(n);
    normal_.assign(n, {});
    vertices_.resize(n);
    const bool dented = metal.isDented();
    for (size_t i = 0; i < n; ++i) {
        place_[i] = model.skin[i];
        float wear = 0;
        if (dented) {
            const Binding& b = model.bindings[i];
            Vec3 moved[4], mean;
            for (size_t k = 0; k < 4; ++k) { moved[k] = metal.moved(b.node[k]); mean = mean + moved[k] * b.weight[k]; }
            float strain = 0;  // how differently the metal around here has moved
            for (size_t k = 0; k < 4; ++k) strain = std::max(strain, length(moved[k] - mean) * std::min(1.0f, b.weight[k] * 5));
            place_[i] = place_[i] + mean;
            if (strain > 0.008f) {
                const float fold = crease(model.skin[i]) * std::min(0.030f, strain * 0.22f);
                place_[i] = place_[i] + Vec3{fold * 0.35f, fold, fold * 0.35f};
            }
            wear = clampf((strain - 0.03f) * 4.5f, 0, 1);
        }
        vertices_[i].normal[3] = int8_t(wear * 127);
    }
    const auto& t = model.triangles;
    for (size_t i = 0; i + 2 < t.size(); i += 3) {
        const Vec3 face = cross(place_[t[i + 1]] - place_[t[i]], place_[t[i + 2]] - place_[t[i]]);  // longer for bigger triangles, as wanted
        for (size_t k = 0; k < 3; ++k) normal_[t[i + k]] = normal_[t[i + k]] + face;
    }
    for (size_t i = 0; i < n; ++i) {
        const Vec3 u = normalize(normal_[i]);
        Vertex& v = vertices_[i];
        v.position[0] = place_[i].x; v.position[1] = place_[i].y; v.position[2] = place_[i].z;
        v.normal[0] = int8_t(u.x * 127); v.normal[1] = int8_t(u.y * 127); v.normal[2] = int8_t(u.z * 127);
    }
    damage_ = assessDamage(model, metal);
}

}  // namespace vern
