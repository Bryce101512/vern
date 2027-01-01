#include "nav_grid.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace vern {

NavGrid::NavGrid(const std::vector<Solid>& solids) : open_(size_t(kWide * kLong), 1) {
    constexpr float kBody = 0.30f;
    for (const Solid& s : solids) {
        if (s.lo.y > 1.7f || s.hi.y < 0.40f) continue;  // overhead, or low enough to step over
        const int x0 = int(std::floor(s.lo.x - kBody - kX0 + 0.5f)), x1 = int(std::floor(s.hi.x + kBody - kX0 - 0.5f));
        const int z0 = int(std::floor(s.lo.z - kBody - kZ0 + 0.5f)), z1 = int(std::floor(s.hi.z + kBody - kZ0 - 0.5f));
        for (int z = std::max(z0, 0); z <= std::min(z1, kLong - 1); ++z)
            for (int x = std::max(x0, 0); x <= std::min(x1, kWide - 1); ++x) open_[size_t(z * kWide + x)] = 0;
    }
}

int NavGrid::nearestOpen(Vec3 p) const {
    for (int ring = 0; ring < 12; ++ring)
        for (int dz = -ring; dz <= ring; ++dz)
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != ring) continue;
                const int i = cell(p + Vec3{float(dx), 0, float(dz)});
                if (i >= 0 && open_[size_t(i)]) return i;
            }
    return -1;
}

bool NavGrid::straight(Vec3 a, Vec3 b) const {
    const Vec3 way = flat(b - a);
    const int steps = std::max(1, int(length(way) / 0.4f));
    const Vec3 side = length(way) > 0.01f ? normalize(Vec3{-way.z, 0, way.x}) * 0.3f : Vec3{};
    for (int i = 0; i <= steps; ++i) {
        const Vec3 p = a + way * (float(i) / float(steps));
        if (!walkable(p + side) || !walkable(p - side)) return false;
    }
    return true;
}

std::vector<Vec3> NavGrid::path(Vec3 from, Vec3 to, uint32_t taste, const std::vector<Vec3>& avoid) const {
    const int start = nearestOpen(from), goal = nearestOpen(to);
    if (start < 0 || goal < 0) return {};
    std::vector<float> cost(open_.size(), 1e9f);
    std::vector<int> before(open_.size(), -1);
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
    const Vec3 end = middle(goal);
    const auto guess = [&](int i) { return 1.15f * length(flat(end - middle(i))); };
    const auto liking = [&](int i) {  // 1 to 2, by block of eight metres
        uint32_t h = taste * 2654435761u + uint32_t(i % kWide / 8) * 73856093u + uint32_t(i / kWide / 8) * 19349663u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        return 1.0f + float(h & 255) / 255.0f;
    };
    cost[size_t(start)] = 0;
    queue.push({guess(start), start});
    while (!queue.empty()) {
        const auto [_, i] = queue.top();
        queue.pop();
        if (i == goal) break;
        const int x = i % kWide, z = i / kWide;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                if ((!dx && !dz) || x + dx < 0 || z + dz < 0 || x + dx >= kWide || z + dz >= kLong) continue;
                const int n = (z + dz) * kWide + x + dx;
                if (!open_[size_t(n)] || !open_[size_t(z * kWide + x + dx)] || !open_[size_t((z + dz) * kWide + x)]) continue;  // no cutting corners
                float step = (dx && dz ? 1.414f : 1.0f) * liking(n);
                for (const Vec3& a : avoid) if (length(flat(middle(n) - a)) < 2.6f) step += 12;
                if (cost[size_t(i)] + step >= cost[size_t(n)]) continue;
                cost[size_t(n)] = cost[size_t(i)] + step;
                before[size_t(n)] = i;
                queue.push({cost[size_t(n)] + guess(n), n});
            }
    }
    if (start != goal && before[size_t(goal)] < 0) return {};
    std::vector<Vec3> all;
    for (int i = goal; i >= 0; i = before[size_t(i)]) all.push_back(middle(i));
    std::reverse(all.begin(), all.end());
    std::vector<Vec3> out;  // keep only the corners
    size_t at = 0;
    while (at + 1 < all.size()) {
        size_t far = at + 1;
        while (far + 1 < all.size() && far - at < 24 && straight(all[at], all[far + 1])) ++far;
        out.push_back(all[far]);
        at = far;
    }
    if (out.empty()) out.push_back(end);
    return out;
}

}  // namespace vern
