#include "shapes.h"

#include <cmath>

namespace vern {
namespace {

constexpr float kPi = 3.14159265f;

void push(SceneMesh& m, Vec3 p, Vec3 n) {
    Vertex v{};
    v.position[0] = p.x; v.position[1] = p.y; v.position[2] = p.z;
    v.normal[0] = int8_t(std::lround(n.x * 127)); v.normal[1] = int8_t(std::lround(n.y * 127));
    v.normal[2] = int8_t(std::lround(n.z * 127));
    m.vertices.push_back(v);
}

// Joins a (rows + 1) x (columns + 1) grid of vertices that starts at `base`.
void stitch(SceneMesh& m, uint32_t base, int rows, int columns) {
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < columns; ++c) {
            const uint32_t a = base + uint32_t(r * (columns + 1) + c), b = a + 1;
            const uint32_t d = a + uint32_t(columns) + 1, e = d + 1;
            m.indices.insert(m.indices.end(), {a, b, e, a, e, d});
        }
    }
}

// Six faces, each a grid. `round` is how much of each half-edge is rounded off.
void cube(SceneMesh& m, int cells, float round) {
    const Vec3 normals[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const Vec3& n : normals) {
        const Vec3 u = std::fabs(n.y) > 0.5f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        const Vec3 v = cross(n, u);
        const uint32_t base = uint32_t(m.vertices.size());
        for (int r = 0; r <= cells; ++r) {
            for (int c = 0; c <= cells; ++c) {
                const Vec3 p = n + u * (2.0f * c / cells - 1.0f) + v * (2.0f * r / cells - 1.0f);
                if (round <= 0) { push(m, p, n); continue; }
                const float k = 1.0f - round;
                const Vec3 core{clampf(p.x, -k, k), clampf(p.y, -k, k), clampf(p.z, -k, k)};
                const Vec3 out = normalize(p - core);
                push(m, core + out * round, out);
            }
        }
        stitch(m, base, cells, cells);
    }
}

void sphere(SceneMesh& m, int rings, int sides) {
    const uint32_t base = uint32_t(m.vertices.size());
    for (int r = 0; r <= rings; ++r) {
        const float a = kPi * r / rings;
        for (int s = 0; s <= sides; ++s) {
            const float b = 2 * kPi * s / sides;
            const Vec3 p{std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b)};
            push(m, p, p);
        }
    }
    stitch(m, base, rings, sides);
}

void cylinder(SceneMesh& m, int sides) {
    uint32_t base = uint32_t(m.vertices.size());
    for (int r = 0; r <= 1; ++r) {
        for (int s = 0; s <= sides; ++s) {
            const float b = 2 * kPi * s / sides;
            push(m, {std::cos(b), r ? -1.0f : 1.0f, std::sin(b)}, {std::cos(b), 0, std::sin(b)});
        }
    }
    stitch(m, base, 1, sides);
    for (int end = 0; end < 2; ++end) {
        const float y = end ? -1.0f : 1.0f;
        base = uint32_t(m.vertices.size());
        push(m, {0, y, 0}, {0, y, 0});
        for (int s = 0; s <= sides; ++s) {
            const float b = 2 * kPi * s / sides;
            push(m, {std::cos(b), y, std::sin(b)}, {0, y, 0});
        }
        for (int s = 0; s < sides; ++s) {
            const uint32_t i = base + 1 + uint32_t(s);
            if (end) m.indices.insert(m.indices.end(), {base, i, i + 1});
            else m.indices.insert(m.indices.end(), {base, i + 1, i});
        }
    }
}

}  // namespace

void appendShape(Shape shape, SceneMesh& mesh) {
    switch (shape) {
        case Shape::Cube: cube(mesh, 1, 0); break;
        case Shape::RoundedBox: cube(mesh, 6, 0.42f); break;
        case Shape::Sphere: sphere(mesh, 8, 12); break;
        case Shape::Cylinder: cylinder(mesh, 14); break;
        case Shape::Count: break;
    }
}

}  // namespace vern
