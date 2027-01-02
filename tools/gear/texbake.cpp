// Looks at a model from every texel of its pictures: how much light gets there,
// how much of an edge it sits on, and which way the skin would face if all its
// edges were a little round. Used by build.py to add grime, wear and bevels.
//   texbake in.bin out.raw
// in:  triangle count, occluder count, picture size, longest ray for light and
//      for edges, radius of the round edges (metres); then triangles:
//      3 x (place 3, normal 3, picture 2, tangent 3, handedness);
//      then occluders: 3 x (place 3, normal 3)
// out: size x size x (place 3, normal 3, light, edge, covered, slope 3, which triangle) floats
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

struct V { float x, y, z; };
static V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static V unit(V a) { const float l = std::sqrt(dot(a, a)); return l > 0 ? a * (1 / l) : V{0, 1, 0}; }

struct Tri { V a, e, f, na, nb, nc; };
struct Node { V lo, hi; uint32_t left, count; };
static std::vector<Tri> tris;
static std::vector<Node> nodes;

static void split(uint32_t at, uint32_t first, uint32_t count) {
    V lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}, cl = lo, ch = hi;
    const auto grow = [](V& l, V& h, V p) { l = {std::min(l.x, p.x), std::min(l.y, p.y), std::min(l.z, p.z)}; h = {std::max(h.x, p.x), std::max(h.y, p.y), std::max(h.z, p.z)}; };
    for (uint32_t i = first; i < first + count; ++i) {
        const Tri& t = tris[i];
        grow(lo, hi, t.a); grow(lo, hi, t.a + t.e); grow(lo, hi, t.a + t.f);
        grow(cl, ch, t.a + (t.e + t.f) * (1.0f / 3));
    }
    nodes[at] = {lo, hi, first, count};
    if (count <= 4) return;
    const V d = ch - cl;
    const int axis = d.x > d.y ? (d.x > d.z ? 0 : 2) : (d.y > d.z ? 1 : 2);
    const auto key = [&](const Tri& t) { const V c = t.a + (t.e + t.f) * (1.0f / 3); return axis == 0 ? c.x : axis == 1 ? c.y : c.z; };
    std::nth_element(tris.begin() + first, tris.begin() + first + count / 2, tris.begin() + first + count, [&](const Tri& p, const Tri& q) { return key(p) < key(q); });
    const uint32_t child = uint32_t(nodes.size());
    nodes.resize(nodes.size() + 2);
    nodes[at].left = child;
    nodes[at].count = 0;
    split(child, first, count / 2);
    split(child + 1, first + count / 2, count - count / 2);
}

static float cast(V o, V d, float far, V* normal = nullptr) {
    const V inv{1 / (std::fabs(d.x) < 1e-9f ? 1e-9f : d.x), 1 / (std::fabs(d.y) < 1e-9f ? 1e-9f : d.y), 1 / (std::fabs(d.z) < 1e-9f ? 1e-9f : d.z)};
    uint32_t stack[64];
    int top = 0;
    stack[top++] = 0;
    while (top) {
        const Node& n = nodes[stack[--top]];
        const float ax = (n.lo.x - o.x) * inv.x, bx = (n.hi.x - o.x) * inv.x, ay = (n.lo.y - o.y) * inv.y, by = (n.hi.y - o.y) * inv.y, az = (n.lo.z - o.z) * inv.z, bz = (n.hi.z - o.z) * inv.z;
        const float t0 = std::max({std::min(ax, bx), std::min(ay, by), std::min(az, bz), 0.0f}), t1 = std::min({std::max(ax, bx), std::max(ay, by), std::max(az, bz), far});
        if (t0 > t1) continue;
        if (!n.count) { stack[top++] = n.left; stack[top++] = n.left + 1; continue; }
        for (uint32_t i = n.left; i < n.left + n.count; ++i) {
            const Tri& t = tris[i];
            const V p = cross(d, t.f);
            const float det = dot(t.e, p);
            if (std::fabs(det) < 1e-14f) continue;
            const V s = o - t.a;
            const float u = dot(s, p) / det;
            if (u < 0 || u > 1) continue;
            const V q = cross(s, t.e);
            const float v = dot(d, q) / det;
            if (v < 0 || u + v > 1) continue;
            const float k = dot(t.f, q) / det;
            if (k > 1e-6f && k < far) { far = k; if (normal) *normal = t.na * (1 - u - v) + t.nb * u + t.nc * v; }
        }
    }
    return far;
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    FILE* f = fopen(argv[1], "rb");
    int32_t head[3];
    float reach[3];
    if (!f || fread(head, 4, 3, f) != 3 || fread(reach, 4, 3, f) != 3) return 1;
    std::vector<float> in(size_t(head[0]) * 36), block(size_t(head[1]) * 18);
    if (fread(in.data(), 4, in.size(), f) != in.size() || fread(block.data(), 4, block.size(), f) != block.size()) return 1;
    fclose(f);
    for (int i = 0; i < head[1]; ++i) {
        const float* p = &block[size_t(i) * 18];
        const V a{p[0], p[1], p[2]}, b{p[6], p[7], p[8]}, c{p[12], p[13], p[14]};
        tris.push_back({a, b - a, c - a, {p[3], p[4], p[5]}, {p[9], p[10], p[11]}, {p[15], p[16], p[17]}});
    }
    nodes.reserve(tris.size() * 2);
    nodes.resize(1);
    split(0, 0, uint32_t(tris.size()));

    const int size = head[2];
    constexpr size_t kOut = 13;
    std::vector<float> out(size_t(size) * size_t(size) * kOut), side(size_t(size) * size_t(size) * 4);
    std::vector<int> owner(size_t(size) * size_t(size), -1);
    for (int i = 0; i < head[0]; ++i) {  // where each triangle lies in the picture, with a margin
        const float* t = &in[size_t(i) * 36];
        float x[3], y[3];
        for (int k = 0; k < 3; ++k) { x[k] = t[k * 12 + 6] * float(size); y[k] = (1 - t[k * 12 + 7]) * float(size); }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (std::fabs(area) < 1e-6f) continue;
        for (int yy = std::max(0, int(std::min({y[0], y[1], y[2]}) - 2)); yy <= std::min(size - 1, int(std::max({y[0], y[1], y[2]}) + 2)); ++yy)
            for (int xx = std::max(0, int(std::min({x[0], x[1], x[2]}) - 2)); xx <= std::min(size - 1, int(std::max({x[0], x[1], x[2]}) + 2)); ++xx) {
                const float px = float(xx) + 0.5f, py = float(yy) + 0.5f;
                float a = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / area, b = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / area, c = 1 - a - b;
                const float outside = -std::min({a, b, c});
                const size_t at = size_t(yy) * size_t(size) + size_t(xx);
                float* o = &out[at * kOut];
                if (outside > 0) {
                    if (outside * std::sqrt(std::fabs(area)) > 3 || o[8] > 0.5f) continue;
                    a = std::max(a, 0.0f); b = std::max(b, 0.0f); c = std::max(c, 0.0f);
                    const float s = 1 / (a + b + c);
                    a *= s; b *= s; c *= s;
                }
                for (int k = 0; k < 6; ++k) o[k] = t[k] * a + t[12 + k] * b + t[24 + k] * c;
                for (int k = 0; k < 4; ++k) side[at * 4 + size_t(k)] = t[8 + k] * a + t[20 + k] * b + t[32 + k] * c;
                o[8] = outside > 0 ? 0.4f : 1.0f;
                owner[at] = i;
                o[12] = float(i);
            }
    }
    std::atomic<int> row{0};
    const auto work = [&] {
        for (int y; (y = row.fetch_add(1)) < size;)
            for (int x = 0; x < size; ++x) {
                const size_t at = size_t(y) * size_t(size) + size_t(x);
                if (owner[at] < 0) continue;
                float* o = &out[at * kOut];
                const V p{o[0], o[1], o[2]}, n = unit({o[3], o[4], o[5]});
                const V t = unit(cross(std::fabs(n.y) < 0.9f ? V{0, 1, 0} : V{1, 0, 0}, n)), b = cross(n, t);
                constexpr int kRays = 40;
                float open = 0, all = 0, edge = 0;
                const float spin = float((x * 73 + y * 151) & 63) * 0.0982f;
                for (int r = 0; r < kRays; ++r) {
                    const float z = (float(r) + 0.5f) / kRays, q = std::sqrt(1 - z * z), a = 2.3999632f * float(r) + spin;
                    const V d = t * (q * std::cos(a)) + b * (q * std::sin(a)) + n * z;
                    const float far = cast(p + n * (reach[1] * 0.03f), d, reach[0]);
                    open += z * std::min(1.0f, std::sqrt(far / reach[0]));
                    all += z;
                }
                // From just under the skin: near an edge, rays soon come out at the other side.
                constexpr int kEdge = 24;
                const V under = p - n * (reach[1] * 0.35f);
                for (int r = 0; r < kEdge; ++r) {
                    const float z = -0.25f + 0.5f * (float(r) + 0.5f) / kEdge, q = std::sqrt(1 - z * z), a = 2.3999632f * float(r) + spin;
                    edge += cast(under, t * (q * std::cos(a)) + b * (q * std::sin(a)) + n * z, reach[1]) < reach[1] * 0.999f ? 1.0f : 0.0f;
                }
                o[6] = open / all;
                o[7] = edge / kEdge;
                // Round edges: what the skin nearby faces, on average.
                V around = n * 0.35f;
                constexpr int kRound = 48;
                for (int r = 0; r < kRound; ++r) {
                    const float q = std::sqrt((float(r) + 0.5f) / kRound), a = 2.3999632f * float(r) + spin;
                    const V axis = r % 4 == 1 ? t : r % 4 == 3 ? b : n, u = r % 4 == 1 ? n : t, w = r % 4 == 3 ? n : b;
                    const float deep = std::sqrt(std::max(0.0f, 1 - q * q)) * reach[2];
                    const V from = p + (u * std::cos(a) + w * std::sin(a)) * (q * reach[2]);
                    for (const float way : {1.0f, -1.0f}) {
                        V m;
                        if (cast(from + axis * (way * reach[2] * 0.002f), axis * way, deep, &m) < deep && dot(m, n) > -0.2f) around = around + unit(m) * (axis.x == n.x && axis.y == n.y && axis.z == n.z ? 1.0f : std::fabs(dot(m, axis)));
                    }
                }
                around = unit(around);
                const float* s = &side[at * 4];
                const V ut = unit(V{s[0], s[1], s[2]} - n * (s[0] * n.x + s[1] * n.y + s[2] * n.z)), ub = cross(n, ut) * (s[3] < 0 ? -1.0f : 1.0f);
                o[9] = dot(around, ut);
                o[10] = dot(around, ub);
                o[11] = dot(around, n);
            }
    };
    std::vector<std::thread> crew;
    for (unsigned k = 0; k < std::thread::hardware_concurrency(); ++k) crew.emplace_back(work);
    for (std::thread& t : crew) t.join();
    f = fopen(argv[2], "wb");
    fwrite(out.data(), 4, out.size(), f);
    fclose(f);
}
