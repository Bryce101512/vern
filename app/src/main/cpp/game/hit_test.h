// Does a bullet's stretch of flight, a to b, pass within r of the line p to q?
#pragma once

#include <algorithm>

#include "../core/math.h"

namespace vern {

inline bool passes(Vec3 a, Vec3 b, Vec3 p, Vec3 q, float r, float* share) {
    const Vec3 u = b - a, v = q - p, w = a - p;
    const float uu = dot(u, u), uv = dot(u, v), vv = std::max(dot(v, v), 1e-9f), uw = dot(u, w), vw = dot(v, w);
    const float d = uu * vv - uv * uv;
    float s = d > 1e-9f ? clampf((uv * vw - vv * uw) / d, 0, 1) : 0;
    const float t = clampf((uv * s + vw) / vv, 0, 1);
    s = uu > 1e-9f ? clampf((uv * t - uw) / uu, 0, 1) : 0;
    if (length(w + u * s - v * t) > r) return false;
    *share = s;
    return true;
}

}  // namespace vern
