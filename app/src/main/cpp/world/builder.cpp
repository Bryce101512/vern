#include "builder.h"

#include <atomic>
#include <thread>

namespace vern {
namespace {

bool rayHits(const Occluder& o, Vec3 origin, Vec3 dir, float maxDist) {
    if (o.sphere) {
        const Vec3 c = (o.lo + o.hi) * 0.5f;
        const Vec3 r = (o.hi - o.lo) * 0.5f;
        const Vec3 p{(origin.x - c.x) / r.x, (origin.y - c.y) / r.y, (origin.z - c.z) / r.z};
        const Vec3 d{dir.x / r.x, dir.y / r.y, dir.z / r.z};
        const float a = dot(d, d), b = dot(p, d), k = dot(p, p) - 1.0f;
        if (k < 0.0f) return false;  // started inside: the surface shades itself
        const float disc = b * b - a * k;
        if (disc < 0.0f) return false;
        const float t = (-b - std::sqrt(disc)) / a;
        return t > 0.0f && t < maxDist;
    }
    float t0 = 0.0f, t1 = maxDist;
    const float org[3] = {origin.x, origin.y, origin.z};
    const float dr[3] = {dir.x, dir.y, dir.z};
    const float lo[3] = {o.lo.x, o.lo.y, o.lo.z};
    const float hi[3] = {o.hi.x, o.hi.y, o.hi.z};
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(dr[i]) < 1e-7f) {
            if (org[i] < lo[i] || org[i] > hi[i]) return false;
            continue;
        }
        float a = (lo[i] - org[i]) / dr[i];
        float b = (hi[i] - org[i]) / dr[i];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 >= t1) return false;
    }
    return true;
}


// Occluders sorted into a 2D grid over some pair of axes, so that a lookup
// returns only the few that could matter.
class OccluderGrid {
public:
    OccluderGrid(float half, int cells) : half_(half), cells_(cells), lists_(size_t(cells * cells)) {}
    void add(uint32_t index, float u0, float u1, float v0, float v1) {
        for (int y = cell(v0); y <= cell(v1); ++y)
            for (int x = cell(u0); x <= cell(u1); ++x) lists_[size_t(y * cells_ + x)].push_back(index);
    }
    const std::vector<uint32_t>& at(float u, float v) const { return lists_[size_t(cell(v) * cells_ + cell(u))]; }

private:
    int cell(float x) const { return std::clamp(int((x + half_) / (2 * half_) * float(cells_)), 0, cells_ - 1); }
    float half_;
    int cells_;
    std::vector<std::vector<uint32_t>> lists_;
};

constexpr float kAoRange = 7.0f;

}  // namespace

void Builder::bakeLight() {
    // What is close by is looked up in a grid lying on the ground.
    OccluderGrid ground(640, 420);
    for (uint32_t i = 0; i < occluders.size(); ++i) {
        const Occluder& o = occluders[i];
        ground.add(i, o.lo.x - kAoRange, o.hi.x + kAoRange, o.lo.z - kAoRange, o.hi.z + kAoRange);
    }

    constexpr float kLampRange = 6.0f;
    OccluderGrid lit(640, 210);
    for (uint32_t i = 0; i < lamps.size(); ++i) lit.add(i, lamps[i].x - kLampRange, lamps[i].x + kLampRange, lamps[i].z - kLampRange, lamps[i].z + kLampRange);

    constexpr float kStreetRange = 15.0f;
    OccluderGrid street(640, 160);
    for (uint32_t i = 0; i < streetLamps.size(); ++i) street.add(i, streetLamps[i].x - kStreetRange, streetLamps[i].x + kStreetRange, streetLamps[i].z - kStreetRange, streetLamps[i].z + kStreetRange);

    const auto bake = [&](size_t from, size_t to) {
        constexpr int kAoRays = 16;
        std::vector<uint32_t> nearby;
        for (size_t index = from; index < to; ++index) {
            Vertex& vert = mesh.vertices[index];
            const Material m = Material(vert.surface[2]);
            if (m == Material::Emissive || m == Material::Water || m == Material::Glow) continue;
            const Vec3 p{vert.position[0], vert.position[1], vert.position[2]};
            const Vec3 n = normalize(Vec3{vert.normal[0] / 127.0f, vert.normal[1] / 127.0f, vert.normal[2] / 127.0f});
            const Vec3 origin = p + n * 0.03f;

            nearby.clear();
            for (uint32_t i : ground.at(origin.x, origin.z)) {
                const Occluder& o = occluders[i];
                if (origin.x > o.lo.x - kAoRange && origin.x < o.hi.x + kAoRange &&
                    origin.y > o.lo.y - kAoRange && origin.y < o.hi.y + kAoRange &&
                    origin.z > o.lo.z - kAoRange && origin.z < o.hi.z + kAoRange) nearby.push_back(i);
            }
            float open = 0, total = 0;
            const Vec3 ref = std::fabs(n.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
            const Vec3 t = normalize(cross(ref, n)), b = cross(n, t);
            for (int r = 0; r < kAoRays; ++r) {  // Fibonacci hemisphere around the normal
                const float z = (float(r) + 0.5f) / kAoRays;
                const float rad = std::sqrt(1.0f - z * z), a = 2.3999632f * float(r);
                const Vec3 d = t * (rad * std::cos(a)) + b * (rad * std::sin(a)) + n * z;
                total += z;
                bool blocked = d.y < 0.0f && origin.y + d.y * kAoRange < 0.0f && n.y < 0.5f && origin.y < 1.0f;
                for (size_t i = 0; i < nearby.size() && !blocked; ++i)
                    blocked = rayHits(occluders[nearby[i]], origin, d, kAoRange);
                if (!blocked) open += z;
            }
            float room = 0, lamp = 0;
            for (uint32_t i : lit.at(origin.x, origin.z)) {
                const Vec3 to = lamps[i] - origin;
                const float far = length(to);
                if (far > kLampRange || origin.y > lamps[i].y + 0.1f || lamps[i].y - origin.y > 3.3f) continue;
                const Vec3 d = to * (1.0f / std::max(far, 0.05f));
                const float facing = std::max(dot(n, d), n.y < -0.5f ? 0.40f : 0.0f);  // ceilings are lit by the floor
                bool blocked = facing <= 0;
                for (size_t k = 0; k < nearby.size() && !blocked; ++k) blocked = rayHits(occluders[nearby[k]], origin, d, far - 0.25f);
                if (!blocked) room += 0.85f * facing * (1 - far / kLampRange);
            }
            for (uint32_t i : street.at(origin.x, origin.z)) {
                const Vec3 to = streetLamps[i] - origin;
                const float far = length(to);
                if (far > kStreetRange || to.y < 0) continue;
                const Vec3 d = to * (1.0f / far);
                const float facing = dot(n, d);
                if (facing <= 0) continue;
                bool blocked = false;
                for (int s = 0; s < 5 && !blocked; ++s) {  // whatever stands along the way
                    const Vec3 on = origin + to * (float(s) * 0.22f);
                    for (uint32_t k : ground.at(on.x, on.z)) if (rayHits(occluders[k], origin, d, far - 0.5f)) { blocked = true; break; }
                }
                if (!blocked) lamp += 0.75f * facing * (d.y * 0.7f + 0.3f) * smooth01(1 - far / kStreetRange);
            }
            vert.color[3] = toUnorm(lamp);
            vert.normal[3] = toSnorm(room);
            vert.surface[1] = toUnorm(0.10f + 0.90f * open / total);
        }
    };
    // Vertices are independent, so share them out between cores.
    const size_t workers = std::clamp<size_t>(std::thread::hardware_concurrency(), 1, 6), slice = 2048;
    std::atomic<size_t> next{0};
    const auto work = [&] {
        for (size_t at; (at = next.fetch_add(slice)) < mesh.vertices.size();) bake(at, std::min(at + slice, mesh.vertices.size()));
    };
    std::vector<std::thread> threads;
    for (size_t i = 1; i < workers; ++i) threads.emplace_back(work);
    work();
    for (std::thread& t : threads) t.join();

    // Trees and street furniture are lit as a whole.
    const auto holds = [](const Occluder& o, Vec3 p) { return p.x > o.lo.x && p.x < o.hi.x && p.y > o.lo.y && p.y < o.hi.y && p.z > o.lo.z && p.z < o.hi.z; };
    for (SceneMesh::Furniture& f : mesh.furniture) {
        const Vec3 origin = f.at + Vec3{0, 1.2f, 0};
        float lamp = 0;
        for (uint32_t i : street.at(origin.x, origin.z)) {
            const Vec3 to = streetLamps[i] - origin;
            const float far = length(to);
            if (far > kStreetRange || to.y < 0) continue;
            const Vec3 d = to * (1.0f / far);
            bool blocked = false;
            for (int s = 0; s < 5 && !blocked; ++s) {
                const Vec3 on = origin + to * (float(s) * 0.22f);
                for (uint32_t k : ground.at(on.x, on.z)) if (!holds(occluders[k], origin) && !occluders[k].sphere && rayHits(occluders[k], origin, d, far - 0.5f)) { blocked = true; break; }
            }
            if (!blocked) lamp += 0.75f * (d.y * 0.7f + 0.3f) * smooth01(1 - far / kStreetRange);
        }
        f.lamp = std::min(lamp, 1.0f);
    }
}

void Builder::makeChunks() {
    struct Key { uint32_t where; uint32_t triangle; };
    std::vector<Key> keys(tags.size());
    for (uint32_t t = 0; t < keys.size(); ++t) {
        Vec3 middle;
        for (int k = 0; k < 3; ++k) {
            const Vertex& v = mesh.vertices[mesh.indices[t * 3 + size_t(k)]];
            middle = middle + Vec3{v.position[0], 0, v.position[2]} * (1.0f / 3);
        }
        keys[t] = {uint32_t(tags[t].square >= 0 ? tags[t].square : squareOf(middle)) * kDetails + uint32_t(tags[t].detail), t};
    }
    std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.where < b.where; });

    std::vector<uint32_t> sorted;
    sorted.reserve(mesh.indices.size());
    uint32_t current = ~0u;
    for (const Key& key : keys) {
        if (key.where / kDetails != current) {
            current = key.where / kDetails;
            Chunk c;
            c.lo = {1e9f, 1e9f, 1e9f};
            c.hi = {-1e9f, -1e9f, -1e9f};
            mesh.chunks.push_back(c);
        }
        Chunk& c = mesh.chunks.back();
        const uint32_t part = key.where % kDetails;
        if (c.count[part] == 0) c.first[part] = uint32_t(sorted.size());
        c.count[part] += 3;
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t i = mesh.indices[key.triangle * 3 + k];
            const float* v = mesh.vertices[i].position;
            c.lo = lowest(c.lo, {v[0], v[1], v[2]});
            c.hi = highest(c.hi, {v[0], v[1], v[2]});
            sorted.push_back(i);
        }
    }
    mesh.indices = std::move(sorted);
}

}  // namespace vern
