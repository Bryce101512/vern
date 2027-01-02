// Runs on an ordinary computer (no headset). Checks the parts of VERN that do
// not need the GPU: matrices and the generated world.
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "../app/src/main/cpp/core/math.h"
#include "../app/src/main/cpp/render/resolution.h"
#include "../app/src/main/cpp/render/visible.h"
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
    const SceneMesh s = buildRavenCity();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("world: %zu vertices, %zu triangles, built in %.0f ms\n", s.vertices.size(), s.indices.size() / 3, ms);
    EXPECT(s.indices.size() % 3 == 0);
    EXPECT(s.indices.size() / 3 < 1600000);                 // whole map, in memory
    bool inRange = true, windingOk = true, finite = true;
    int lit = 0, shadowed = 0, wrong = 0;
    for (uint32_t i : s.indices) inRange &= i < s.vertices.size();
    EXPECT(inRange);
    for (const Vertex& v : s.vertices) {
        finite &= std::isfinite(v.position[0]) && std::isfinite(v.position[1]) && std::isfinite(v.position[2]);
        if (v.normal[1] > 120) (v.surface[1] > 200 ? lit : shadowed)++;
    }
    EXPECT(finite);
    EXPECT(lit > 1000 && shadowed > 1000);                  // open ground, and corners that see little sky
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

// From all over the city: nothing in view may be skipped, and what is drawn must fit the budget.
static void testVisibility() {
    const SceneMesh s = buildRavenCity(false);
    size_t total = 0;
    for (const Chunk& c : s.chunks) for (const uint32_t n : c.count) total += n;
    EXPECT(total == s.indices.size());
    const FovTan fov{-1.28f, 0.84f, 0.90f, -1.11f}, other{-0.84f, 1.28f, 0.90f, -1.11f};  // like a Quest 3
    const struct { const char* name; Vec3 at; } spots[] = {{"start", {0, 1.65f, 0}}, {"downtown", {0, 1.65f, -131}}, {"roof", {16, 11.5f, 15}}, {"suburb", {-65, 1.65f, 20}},
        {"industry", {65, 1.65f, 30}}, {"base", {230, 1.65f, 45}}, {"forest", {-230, 1.65f, 60}}, {"bridge", {0, 1.65f, 200}}, {"tower", {20, 25, -100}},
        {"flying", {20, 40, 40}}, {"high up", {40, 110, 90}}, {"flying out", {260, 60, 60}}};
    for (const auto& spot : spots) {
        uint32_t most = 0;
        size_t calls = 0;
        for (int turn = 0; turn < 12; ++turn) {
            const float down = spot.at.y > 30 ? -0.20f : 0;  // looking where you fly
            const Quat q = yawRotation(float(turn) * 0.5236f) * Quat{std::sin(down), 0, 0, std::cos(down)};
            const Mat4 vp[2] = {projectionFromFov(fov, 0.05f) * viewFromPose(spot.at - rotate(q, {0.032f, 0, 0}), q),
                                projectionFromFov(other, 0.05f) * viewFromPose(spot.at + rotate(q, {0.032f, 0, 0}), q)};
            std::vector<DrawRange> seen;
            findVisible(s.chunks, vp, spot.at, &seen);
            uint32_t drawn = 0;
            std::vector<bool> is(s.indices.size() / 3);
            for (const DrawRange& r : seen) { drawn += r.count / 3; for (uint32_t t = r.first / 3; t < (r.first + r.count) / 3; ++t) is[t] = true; }
            most = std::max(most, drawn);
            calls = std::max(calls, seen.size());
            if (turn % 4) continue;
            int missing = 0;
            for (const Chunk& c : s.chunks) {
                const float far = distanceToBox(spot.at, c.lo, c.hi);
                for (size_t part : {size_t(0), size_t(far < kNearDetail ? 1 : 2), size_t(far < kCloseDetail ? 3 : 4)})
                    for (uint32_t i = c.first[part]; i < c.first[part] + c.count[part]; i += 3) {
                        bool in = false;
                        for (uint32_t k = 0; k < 3; ++k) {
                            const float* v = s.vertices[s.indices[i + k]].position;
                            const V4 p = mul(vp[0], {v[0], v[1], v[2]}, 1);
                            in |= p.w > 0 && std::fabs(p.x) < p.w && std::fabs(p.y) < p.w;
                        }
                        missing += in && !is[i / 3];
                    }
            }
            EXPECT(missing == 0);
        }
        std::printf("  %-9s at most %6u triangles in %3zu draws\n", spot.name, most, calls);
        EXPECT(most < 330000 && calls < 420);
    }
}

// A pretend headset that is late whenever it is asked to draw more than it can.
static void testResolution() {
    const float period = 1.0f / 90;
    const auto play = [&](Resolution& r, float canDraw, float seconds) {
        int late = 0, frames = 0;
        for (float t = 0; t < seconds; ++frames) {
            const float load = r.scale() * r.scale() / canDraw;
            const float passed = load > 1 ? 2 * period : period;
            late += passed > period * 1.1f;
            r.frame(passed, period);
            t += passed;
        }
        return float(late) / float(frames);
    };
    Resolution fast, slow;
    play(fast, 1.2f, 30);
    EXPECT(fast.scale() == 1);
    play(slow, 0.75f, 20);
    const float settled = play(slow, 0.75f, 120);
    std::printf("  too much to draw: settles at %.0f%% resolution, %.1f%% late frames after that\n", slow.scale() * 100, settled * 100);
    EXPECT(slow.scale() < 0.90f && slow.scale() >= Resolution::kLowest && settled < 0.03f);
    play(slow, 1.5f, 400);
    EXPECT(slow.scale() == 1);  // back to full once it can
    slow.frame(3.0f, period);   // the headset was taken off
    EXPECT(slow.scale() == 1);
}

int main(int argc, char** argv) {
    testProjection();
    testViewAndSky();
    testScene(argc > 1 ? argv[1] : nullptr);
    testVisibility();
    testResolution();
    std::printf(failures ? "%d FAILED\n" : "all tests passed\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
