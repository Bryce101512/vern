// Small math library. Conventions, used everywhere in VERN:
//   * Units are metres. +X right, +Y up, -Z forward (same as OpenXR).
//   * Matrices are column-major: m[column * 4 + row].
//   * Depth is REVERSED with an infinite far plane: near = 1, infinity = 0.
//     This keeps precision usable across kilometre-sized maps.
#pragma once

#include <cmath>

namespace vern {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalize(Vec3 a) {
    const float len = length(a);
    return len > 1e-8f ? a * (1.0f / len) : Vec3{0, 1, 0};
}

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};

inline Vec3 rotate(Quat q, Vec3 v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = cross(u, v) * 2.0f;
    return v + t * q.w + cross(u, t);
}

inline Quat operator*(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat conjugate(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Quat normalize(Quat q) {
    const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return len > 1e-8f ? Quat{q.x / len, q.y / len, q.z / len, q.w / len} : Quat{};
}
// Turn about the vertical axis. Positive turns left, like OpenXR.
// The turn that takes the axes of the world to these three, which must be at right angles and one long.
inline Quat fromAxes(Vec3 x, Vec3 y, Vec3 z) {
    const float trace = x.x + y.y + z.z;
    if (trace > 0) { const float s = std::sqrt(trace + 1) * 2; return normalize(Quat{(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s}); }
    if (x.x > y.y && x.x > z.z) { const float s = std::sqrt(1 + x.x - y.y - z.z) * 2; return normalize(Quat{0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}); }
    if (y.y > z.z) { const float s = std::sqrt(1 + y.y - x.x - z.z) * 2; return normalize(Quat{(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s}); }
    const float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
    return normalize(Quat{(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s});
}

inline Quat yawRotation(float radians) { return {0, std::sin(radians * 0.5f), 0, std::cos(radians * 0.5f)}; }
// Which way a rotation faces, ignoring pitch and roll. Inverse of yawRotation.
inline float yawOf(Quat q) {
    const Vec3 f = rotate(q, {0, 0, -1});
    const Vec3 u = rotate(q, {0, 1, 0});
    // Looking almost straight up or down, "forward" is unusable: use the top of the head.
    const Vec3 d = std::fabs(f.y) < 0.9f ? f : (f.y < 0 ? u : u * -1.0f);
    return std::atan2(-d.x, -d.z);
}
// Smallest signed difference between two angles.
inline float angleDelta(float from, float to) {
    float d = std::fmod(to - from, 6.2831853f);
    if (d > 3.14159265f) d -= 6.2831853f;
    if (d < -3.14159265f) d += 6.2831853f;
    return d;
}
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 mix(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
inline float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
// Share of the distance to close this frame so that smoothing feels the same at any frame rate.
inline float easing(float ratePerSecond, float dt) { return 1.0f - std::exp(-ratePerSecond * dt); }
inline Vec3 flat(Vec3 v) { return {v.x, 0, v.z}; }

struct Pose {
    Vec3 position;
    Quat rotation;
};
inline Pose operator*(Pose a, Pose b) { return {a.position + rotate(a.rotation, b.position), normalize(a.rotation * b.rotation)}; }
inline Pose inverse(Pose p) {
    const Quat q = conjugate(p.rotation);
    return {rotate(q, p.position * -1.0f), q};
}

struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0;
            for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[c * 4 + k];
            r.m[c * 4 + row] = sum;
        }
    }
    return r;
}

// Field of view of one eye, as the tangents of the four half-angles.
// left and down are negative, right and up are positive.
struct FovTan {
    float left = -1, right = 1, up = 1, down = -1;
};

// One eye for one frame.
struct EyeView {
    Vec3 position;
    Quat orientation;
    FovTan fov;
};

// World -> eye. The inverse of the eye's pose.
inline Mat4 viewFromPose(Vec3 p, Quat q) {
    const Vec3 x = rotate(q, {1, 0, 0});
    const Vec3 y = rotate(q, {0, 1, 0});
    const Vec3 z = rotate(q, {0, 0, 1});
    Mat4 r;
    r.m[0] = x.x; r.m[4] = x.y; r.m[8]  = x.z; r.m[12] = -dot(x, p);
    r.m[1] = y.x; r.m[5] = y.y; r.m[9]  = y.z; r.m[13] = -dot(y, p);
    r.m[2] = z.x; r.m[6] = z.y; r.m[10] = z.z; r.m[14] = -dot(z, p);
    r.m[3] = 0;   r.m[7] = 0;   r.m[11] = 0;   r.m[15] = 1;
    return r;
}

// Eye -> Vulkan clip space (Y down), reversed infinite depth, off-centre FOV.
inline Mat4 projectionFromFov(FovTan f, float nearZ) {
    const float w = f.right - f.left;
    const float h = f.down - f.up;  // negative on purpose: flips Y for Vulkan
    Mat4 r;
    for (float& v : r.m) v = 0;
    r.m[0] = 2.0f / w;
    r.m[5] = 2.0f / h;
    r.m[8] = (f.right + f.left) / w;
    r.m[9] = (f.up + f.down) / h;
    r.m[11] = -1.0f;
    r.m[14] = nearZ;
    return r;
}

// Turns a clip-space XY into a world-space view direction (used by the sky):
//   direction = (matrix * vec4(ndc.x, ndc.y, 1, 0)).xyz
inline Mat4 skyRayMatrix(Quat q, FovTan f) {
    const Vec3 cx = rotate(q, {(f.right - f.left) * 0.5f, 0, 0});
    const Vec3 cy = rotate(q, {0, (f.down - f.up) * 0.5f, 0});
    const Vec3 cz = rotate(q, {(f.right + f.left) * 0.5f, (f.up + f.down) * 0.5f, -1});
    Mat4 r;
    r.m[0] = cx.x; r.m[1] = cx.y; r.m[2]  = cx.z; r.m[3]  = 0;
    r.m[4] = cy.x; r.m[5] = cy.y; r.m[6]  = cy.z; r.m[7]  = 0;
    r.m[8] = cz.x; r.m[9] = cz.y; r.m[10] = cz.z; r.m[11] = 0;
    return r;
}

}  // namespace vern
