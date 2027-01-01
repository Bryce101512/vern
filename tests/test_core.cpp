// Runs on an ordinary computer (no headset). Checks the parts of VERN that do
// not need the GPU: matrices and the generated world.
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "../app/src/main/cpp/core/math.h"
#include "../app/src/main/cpp/world/scene.h"

using namespace vern;

static int failures = 0;
#define EXPECT(cond) \
    do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)
static bool close(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) < eps; }

struct V4 { float x, y, z, w; };
static V4 mul(const Mat4& m, Vec3 p, float w) {
    const auto r = [&](int i) { return m.m[i] * p.x + m.m[4 + i] * p.y + m.m[8 + i] * p.z + m.m[12 + i] * w; };
    return {r(0), r(1), r(2), r(3)};
}

static void testProjection() {
    const FovTan fov{-1.2f, 0.9f, 1.0f, -1.1f};  // lopsided, like a real headset eye
    const Mat4 p = projectionFromFov(fov, 0.1f);
    V4 c = mul(p, {fov.left * 5, fov.up * 5, -5}, 1);       // top-left corner of the view
    EXPECT(close(c.x / c.w, -1) && close(c.y / c.w, -1));   // Vulkan: top-left is (-1,-1)
    c = mul(p, {fov.right * 5, fov.down * 5, -5}, 1);
    EXPECT(close(c.x / c.w, 1) && close(c.y / c.w, 1));
    c = mul(p, {0, 0, -0.1f}, 1);
    EXPECT(close(c.z / c.w, 1));                            // near plane -> 1
    c = mul(p, {0, 0, -100000}, 1);
    EXPECT(c.z / c.w > 0 && c.z / c.w < 1e-5f);             // far away -> 0
}

static void testViewAndSky() {
    const float a = 0.7f;
    const Quat q{0, std::sin(a / 2), 0, std::cos(a / 2)};   // head turned left
    const Vec3 eye{1, 1.7f, 2};
    const Mat4 v = viewFromPose(eye, q);
    V4 o = mul(v, eye, 1);
    EXPECT(close(o.x, 0) && close(o.y, 0) && close(o.z, 0));
    const Vec3 ahead = eye + rotate(q, {0, 0, -3});
    o = mul(v, ahead, 1);
    EXPECT(close(o.x, 0) && close(o.y, 0) && close(o.z, -3));
    EXPECT(rotate(q, {0, 0, -1}).x < 0);                    // turning left looks toward -X

    // The sky ray through a pixel must agree with the projection of that ray.
    const FovTan fov{-1.2f, 0.9f, 1.0f, -1.1f};
    const Mat4 sky = skyRayMatrix(q, fov), vp = projectionFromFov(fov, 0.1f) * v;
    const V4 d = mul(sky, {0.3f, -0.6f, 1}, 0);
    const V4 c = mul(vp, eye + Vec3{d.x, d.y, d.z} * 7.0f, 1);
    EXPECT(close(c.x / c.w, 0.3f) && close(c.y / c.w, -0.6f));
}

static void testScene(const char* dumpPath) {
    const auto t0 = std::chrono::steady_clock::now();
    const SceneMesh s = buildRavenCityBlock();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("world: %zu vertices, %zu triangles, built in %.0f ms\n", s.vertices.size(), s.indices.size() / 3, ms);
    EXPECT(s.indices.size() % 3 == 0);
    EXPECT(s.indices.size() / 3 < 300000);                  // Phase 1 triangle budget
    bool inRange = true, windingOk = true, finite = true;
    int lit = 0, shadowed = 0, wrong = 0;
    for (uint32_t i : s.indices) inRange &= i < s.vertices.size();
    EXPECT(inRange);
    for (const Vertex& v : s.vertices) {
        finite &= std::isfinite(v.position[0]) && std::isfinite(v.position[1]) && std::isfinite(v.position[2]);
        if (v.normal[1] > 120) (v.surface[0] > 127 ? lit : shadowed)++;
    }
    EXPECT(finite);
    EXPECT(lit > 1000 && shadowed > 1000);                  // the sun bake did something
    for (size_t i = 0; i < s.indices.size(); i += 3) {
        const Vertex* t[3] = {&s.vertices[s.indices[i]], &s.vertices[s.indices[i + 1]], &s.vertices[s.indices[i + 2]]};
        const auto P = [&](int k) { return Vec3{t[k]->position[0], t[k]->position[1], t[k]->position[2]}; };
        const Vec3 n{float(t[0]->normal[0]), float(t[0]->normal[1]), float(t[0]->normal[2])};
        if (dot(cross(P(1) - P(0), P(2) - P(0)), n) < -1e-4f) { windingOk = false; ++wrong; }
    }
    EXPECT(windingOk);
    if (wrong) std::printf("  %d triangles face the wrong way\n", wrong);
    // Nothing solid may sit where the player spawns.
    for (const Vertex& v : s.vertices)
        EXPECT(!(std::fabs(v.position[0]) < 1.0f && std::fabs(v.position[2]) < 1.0f && v.position[1] > 0.02f));
    if (dumpPath) {
        FILE* f = std::fopen(dumpPath, "wb");
        const uint32_t counts[2] = {uint32_t(s.vertices.size()), uint32_t(s.indices.size())};
        std::fwrite(counts, 4, 2, f);
        std::fwrite(s.vertices.data(), sizeof(Vertex), s.vertices.size(), f);
        std::fwrite(s.indices.data(), 4, s.indices.size(), f);
        std::fclose(f);
    }
}

int main(int argc, char** argv) {
    testProjection();
    testViewAndSky();
    testScene(argc > 1 ? argv[1] : nullptr);
    std::printf(failures ? "%d FAILED\n" : "all tests passed\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
