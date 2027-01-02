#include "visible.h"

#include <algorithm>
#include <cmath>

namespace vern {

bool boxInView(const Mat4& m, Vec3 lo, Vec3 hi) {
    int left = 0, right = 0, low = 0, high = 0, behind = 0;
    for (int i = 0; i < 8; ++i) {
        const float x = i & 1 ? hi.x : lo.x, y = i & 2 ? hi.y : lo.y, z = i & 4 ? hi.z : lo.z;
        const float cx = m.m[0] * x + m.m[4] * y + m.m[8] * z + m.m[12], cy = m.m[1] * x + m.m[5] * y + m.m[9] * z + m.m[13];
        const float w = m.m[3] * x + m.m[7] * y + m.m[11] * z + m.m[15];
        left += cx < -w; right += cx > w;
        low += cy < -w; high += cy > w;
        behind += w < 0;
    }
    return left < 8 && right < 8 && low < 8 && high < 8 && behind < 8;
}

float distanceToBox(Vec3 p, Vec3 lo, Vec3 hi) {
    const Vec3 d{std::max({lo.x - p.x, 0.0f, p.x - hi.x}), std::max({lo.y - p.y, 0.0f, p.y - hi.y}), std::max({lo.z - p.z, 0.0f, p.z - hi.z})};
    return length(d);
}

void findVisible(const std::vector<Chunk>& chunks, const Mat4 viewProj[2], Vec3 eye, std::vector<DrawRange>* out, float nearDetail) {
    struct Seen { float distance; uint32_t chunk; };
    static thread_local std::vector<Seen> seen;
    seen.clear();
    for (uint32_t i = 0; i < chunks.size(); ++i) {
        const Chunk& c = chunks[i];
        if (boxInView(viewProj[0], c.lo, c.hi) || boxInView(viewProj[1], c.lo, c.hi)) seen.push_back({distanceToBox(eye, c.lo, c.hi), i});
    }
    std::sort(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) { return a.distance < b.distance; });
    out->clear();
    const auto add = [&](uint32_t first, uint32_t count) {
        if (!count) return;
        if (!out->empty() && out->back().first + out->back().count == first) out->back().count += count;  // carry on the same run
        else out->push_back({first, count});
    };
    for (const Seen& s : seen) {
        const Chunk& c = chunks[s.chunk];
        const size_t extra = s.distance < nearDetail ? size_t(Detail::Near) : size_t(Detail::Far);
        const size_t fine = s.distance < nearDetail * (kCloseDetail / kNearDetail) ? size_t(Detail::Close) : size_t(Detail::Beyond);
        add(c.first[0], c.count[0]);
        add(c.first[extra], c.count[extra]);
        add(c.first[fine], c.count[fine]);
    }
}

}  // namespace vern
