// Photographs clusters of modelled leaves straight on, so that a tree with two
// million leaf triangles can be built from a few hundred cards. Used by nature.py.
//   cards in.bin out.raw
// in:  cell count, picture size of a cell, finer samples across a pixel, texture
//      count, triangle count; then for every texture width, height, RGBA8 pixels;
//      then triangles: 3 x (place 3, normal 3, picture 2), texture number (25
//      floats); then cells: middle 3, right 3, up 3, half size, how deep
// out: for every cell size x size x (linear colour 3, cover, normal 3, depth) floats
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

struct Picture { int w, h; std::vector<uint8_t> px; };

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    FILE* f = fopen(argv[1], "rb");
    int32_t head[5];
    if (!f || fread(head, 4, 5, f) != 5) return 1;
    std::vector<Picture> pics;
    pics.resize(size_t(head[3]));
    for (Picture& p : pics) {
        int32_t s[2];
        if (fread(s, 4, 2, f) != 2) return 1;
        p = {s[0], s[1], std::vector<uint8_t>(size_t(s[0]) * size_t(s[1]) * 4)};
        if (fread(p.px.data(), 1, p.px.size(), f) != p.px.size()) return 1;
    }
    std::vector<float> tri(size_t(head[4]) * 25), cell(size_t(head[0]) * 11);
    if (fread(tri.data(), 4, tri.size(), f) != tri.size() || fread(cell.data(), 4, cell.size(), f) != cell.size()) return 1;
    fclose(f);
    float linear[256];
    for (int i = 0; i < 256; ++i) { const float c = float(i) / 255; linear[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
    f = fopen(argv[2], "wb");
    const int out = head[1], ss = head[2], n = out * ss;
    for (int c = 0; c < head[0]; ++c) {
        const float *m = &cell[size_t(c) * 11], *r = m + 3, *u = m + 6, half = m[9], deep = m[10];
        const float z[3] = {r[1] * u[2] - r[2] * u[1], r[2] * u[0] - r[0] * u[2], r[0] * u[1] - r[1] * u[0]};
        struct Dot { float color[3], normal[3], far; bool hit; };
        std::vector<Dot> dots(size_t(n) * size_t(n), Dot{{0, 0, 0}, {0, 0, 0}, -1e9f, false});
        for (int t = 0; t < head[4]; ++t) {
            const float* p = &tri[size_t(t) * 25];
            float x[3], y[3], d[3], mx = 0, my = 0, md = 0;
            for (int k = 0; k < 3; ++k) {
                const float q[3] = {p[k * 8] - m[0], p[k * 8 + 1] - m[1], p[k * 8 + 2] - m[2]};
                x[k] = q[0] * r[0] + q[1] * r[1] + q[2] * r[2];
                y[k] = q[0] * u[0] + q[1] * u[1] + q[2] * u[2];
                d[k] = q[0] * z[0] + q[1] * z[1] + q[2] * z[2];
                mx += x[k] / 3; my += y[k] / 3; md += d[k] / 3;
            }
            if (mx * mx + my * my > half * half * 0.96f || std::fabs(md) > deep) continue;
            for (int k = 0; k < 3; ++k) { x[k] = (x[k] / half * 0.5f + 0.5f) * float(n); y[k] = (0.5f - y[k] / half * 0.5f) * float(n); }
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
            if (std::fabs(area) < 1e-9f) continue;
            const Picture& pic = pics[size_t(p[24])];
            for (int yy = std::max(0, int(std::floor(std::min({y[0], y[1], y[2]}) - 0.5f))); yy <= std::min(n - 1, int(std::max({y[0], y[1], y[2]}) + 0.5f)); ++yy)
                for (int xx = std::max(0, int(std::floor(std::min({x[0], x[1], x[2]}) - 0.5f))); xx <= std::min(n - 1, int(std::max({x[0], x[1], x[2]}) + 0.5f)); ++xx) {
                    const float px = float(xx) + 0.5f, py = float(yy) + 0.5f;
                    const float a = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / area, b = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / area, e = 1 - a - b;
                    if (a < 0 || b < 0 || e < 0) continue;
                    const float far = d[0] * a + d[1] * b + d[2] * e;
                    Dot& o = dots[size_t(yy) * size_t(n) + size_t(xx)];
                    if (far <= o.far) continue;
                    float uu = p[6] * a + p[14] * b + p[22] * e, vv = 1 - (p[7] * a + p[15] * b + p[23] * e);
                    uu -= std::floor(uu); vv -= std::floor(vv);
                    const uint8_t* s = &pic.px[(size_t(std::min(pic.h - 1, int(vv * float(pic.h)))) * size_t(pic.w) + size_t(std::min(pic.w - 1, int(uu * float(pic.w))))) * 4];
                    if (s[3] < 100) continue;
                    float nn[3];
                    for (int k = 0; k < 3; ++k) nn[k] = p[3 + k] * a + p[11 + k] * b + p[19 + k] * e;
                    float w[3] = {nn[0] * r[0] + nn[1] * r[1] + nn[2] * r[2], nn[0] * u[0] + nn[1] * u[1] + nn[2] * u[2], nn[0] * z[0] + nn[1] * z[1] + nn[2] * z[2]};
                    if (w[2] < 0) for (float& v : w) v = -v;
                    o = {{linear[s[0]], linear[s[1]], linear[s[2]]}, {w[0], w[1], w[2]}, far, true};
                }
        }
        for (int yy = 0; yy < out; ++yy)
            for (int xx = 0; xx < out; ++xx) {
                float o[8] = {0, 0, 0, 0, 0, 0, 0, 0};
                for (int j = 0; j < ss; ++j)
                    for (int i = 0; i < ss; ++i) {
                        const Dot& t = dots[size_t(yy * ss + j) * size_t(n) + size_t(xx * ss + i)];
                        if (!t.hit) continue;
                        for (int k = 0; k < 3; ++k) { o[k] += t.color[k]; o[4 + k] += t.normal[k]; }
                        o[3] += 1;
                        o[7] += t.far;
                    }
                if (o[3] > 0) { for (int k : {0, 1, 2, 4, 5, 6, 7}) o[k] /= o[3]; o[3] /= float(ss * ss); }
                fwrite(o, 4, 8, f);
            }
    }
    fclose(f);
}
