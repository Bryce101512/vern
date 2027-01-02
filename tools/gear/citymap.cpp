// Writes what Raven City looks like from above, for the maps on displays:
//   g++ -std=c++20 -O2 -I app/src/main/cpp tools/gear/citymap.cpp <game sources> -o citymap && ./citymap out.raw size half x z
// For each pixel: kind (0 nothing, 1 road, 2 grass, 3 building, 4 water, 5 paving), and height in metres.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "world/scene.h"

using namespace vern;

int main(int argc, char** argv) {
    if (argc < 6) return 1;
    const int n = std::atoi(argv[2]);
    const float half = float(std::atof(argv[3])), cx = float(std::atof(argv[4])), cz = float(std::atof(argv[5]));
    const SceneMesh s = buildRavenCity(false);
    std::vector<float> top(size_t(n) * n, -100.0f);
    std::vector<uint8_t> out(size_t(n) * n * 2, 0);
    const auto pixel = [&](float v, float c) { return (v - c + half) / (2 * half) * float(n); };
    for (const Chunk& c : s.chunks)
        for (int d : {int(Detail::Always), int(Detail::Near), int(Detail::Close)})
            for (uint32_t i = c.first[d]; i + 2 < c.first[d] + c.count[d]; i += 3) {
                const Vertex* v[3] = {&s.vertices[s.indices[i]], &s.vertices[s.indices[i + 1]], &s.vertices[s.indices[i + 2]]};
                float x[3], y[3], h[3];
                for (int k = 0; k < 3; ++k) { x[k] = pixel(v[k]->position[0], cx); y[k] = pixel(v[k]->position[2], cz); h[k] = v[k]->position[1]; }
                const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
                if (std::fabs(area) < 1e-6f) continue;
                const Material m = Material(v[0]->surface[2]);
                const int x0 = std::max(0, int(std::min({x[0], x[1], x[2]}))), x1 = std::min(n - 1, int(std::max({x[0], x[1], x[2]}))), y0 = std::max(0, int(std::min({y[0], y[1], y[2]}))), y1 = std::min(n - 1, int(std::max({y[0], y[1], y[2]})));
                for (int py = y0; py <= y1; ++py)
                    for (int px = x0; px <= x1; ++px) {
                        const float fx = float(px) + 0.5f, fy = float(py) + 0.5f;
                        const float a = ((x[1] - fx) * (y[2] - fy) - (x[2] - fx) * (y[1] - fy)) / area, b = ((x[2] - fx) * (y[0] - fy) - (x[0] - fx) * (y[2] - fy)) / area;
                        if (a < 0 || b < 0 || a + b > 1) continue;
                        const float height = a * h[0] + b * h[1] + (1 - a - b) * h[2];
                        const size_t at = size_t(py) * n + px;
                        if (height <= top[at]) continue;
                        top[at] = height;
                        out[at * 2] = m == Material::Water ? 4 : m == Material::Ground ? 2 : height > 2.2f ? 3 : m == Material::Road || m == Material::Paint ? 1 : 5;
                        out[at * 2 + 1] = uint8_t(std::min(255.0f, std::max(0.0f, height)));
                    }
            }
    FILE* f = std::fopen(argv[1], "wb");
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
}
