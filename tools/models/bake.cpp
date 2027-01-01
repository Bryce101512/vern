// Works out how much of the sky each corner of a model sees (ambient occlusion). Built and called by build.py.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <thread>
#include <vector>
struct V { float x, y, z; };
static V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static V norm(V a) { return a * (1 / std::sqrt(std::max(dot(a, a), 1e-20f))); }
struct Tri { V a, e1, e2; };
struct Node { V lo, hi; int left, first, count; };
struct Tree {
    std::vector<Tri> t; std::vector<Node> n; std::vector<int> id; std::vector<V> mid; std::vector<V> lo, hi;
    void build(int node, int first, int count) {
        V a{1e9f, 1e9f, 1e9f}, b{-1e9f, -1e9f, -1e9f};
        for (int i = first; i < first + count; ++i) { V l = lo[id[i]], h = hi[id[i]]; a = {std::min(a.x, l.x), std::min(a.y, l.y), std::min(a.z, l.z)}; b = {std::max(b.x, h.x), std::max(b.y, h.y), std::max(b.z, h.z)}; }
        n[node] = {a, b, -1, first, count};
        if (count <= 4) return;
        V d = b - a; int ax = d.x > d.y && d.x > d.z ? 0 : d.y > d.z ? 1 : 2;
        auto key = [&](int i) { return ax == 0 ? mid[i].x : ax == 1 ? mid[i].y : mid[i].z; };
        int half = count / 2;
        std::nth_element(id.begin() + first, id.begin() + first + half, id.begin() + first + count, [&](int p, int q) { return key(p) < key(q); });
        int l = int(n.size()); n.push_back({}); n.push_back({}); n[node].left = l;
        build(l, first, half); build(l + 1, first + half, count - half);
    }
    float hit(V o, V d, float far) const {
        int st[64], sp = 0; st[sp++] = 0; V inv{1 / (d.x + 1e-12f), 1 / (d.y + 1e-12f), 1 / (d.z + 1e-12f)};
        while (sp) {
            const Node& k = n[st[--sp]];
            float x0 = (k.lo.x - o.x) * inv.x, x1 = (k.hi.x - o.x) * inv.x, y0 = (k.lo.y - o.y) * inv.y, y1 = (k.hi.y - o.y) * inv.y, z0 = (k.lo.z - o.z) * inv.z, z1 = (k.hi.z - o.z) * inv.z;
            float a = std::max({std::min(x0, x1), std::min(y0, y1), std::min(z0, z1), 0.0f}), b = std::min({std::max(x0, x1), std::max(y0, y1), std::max(z0, z1), far});
            if (a > b) continue;
            if (k.left >= 0) { st[sp++] = k.left; st[sp++] = k.left + 1; continue; }
            for (int i = k.first; i < k.first + k.count; ++i) {
                const Tri& q = t[id[i]]; V p = cross(d, q.e2); float det = dot(q.e1, p); if (std::fabs(det) < 1e-14f) continue;
                float f = 1 / det; V s = o - q.a; float u = f * dot(s, p); if (u < 0 || u > 1) continue;
                V r = cross(s, q.e1); float v = f * dot(d, r); if (v < 0 || u + v > 1) continue;
                float h = f * dot(q.e2, r); if (h > 1e-5f && h < far) far = h;
            }
        }
        return far;
    }
};
// verts[nv*3], normals[nv*3]: where to measure. tv[nt*9]: what is in the way. out[nv]: 0 to 1.
extern "C" void bake(const float* verts, const float* normals, int nv, const float* tv, int nt, float reach, int rays, float* out) {
    Tree tr; tr.t.resize(nt); tr.id.resize(nt); tr.mid.resize(nt); tr.lo.resize(nt); tr.hi.resize(nt); std::iota(tr.id.begin(), tr.id.end(), 0);
    for (int i = 0; i < nt; ++i) {
        V a{tv[i * 9], tv[i * 9 + 1], tv[i * 9 + 2]}, b{tv[i * 9 + 3], tv[i * 9 + 4], tv[i * 9 + 5]}, c{tv[i * 9 + 6], tv[i * 9 + 7], tv[i * 9 + 8]};
        tr.t[i] = {a, b - a, c - a}; tr.mid[i] = (a + b + c) * (1 / 3.0f);
        tr.lo[i] = {std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})}; tr.hi[i] = {std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})};
    }
    tr.n.push_back({}); if (nt) tr.build(0, 0, nt); else { std::fill(out, out + nv, 1.0f); return; }
    auto work = [&](int from, int to) {
        for (int i = from; i < to; ++i) {
            V n = norm({normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]}), p = V{verts[i * 3], verts[i * 3 + 1], verts[i * 3 + 2]} + n * (reach * 0.006f);
            V u = norm(cross(std::fabs(n.y) < 0.9f ? V{0, 1, 0} : V{1, 0, 0}, n)), w = cross(n, u); float sum = 0;
            for (int k = 0; k < rays; ++k) {
                float a = (k + 0.5f) / rays, b = std::fmod(k * 0.6180339887f, 1.0f) * 6.2831853f, r = std::sqrt(a), z = std::sqrt(1 - a);
                V d = u * (r * std::cos(b)) + w * (r * std::sin(b)) + n * z; float h = tr.hit(p, d, reach) / reach; sum += h;
            }
            out[i] = sum / rays;
        }
    };
    std::thread a(work, 0, nv / 2), b(work, nv / 2, nv); a.join(); b.join();
}

// Makes a mesh coarser by merging corners into their neighbours, cheapest first. Corners keep their places, so whatever
// else belongs to them still fits. tris[nt*3] is rewritten; fixed[nv] says which may not move. Returns how many triangles are left.
#include <map>
#include <queue>
#include <set>
struct Quadric {
    double a[10] = {};
    void plane(V n, double d, double w) { const double v[4] = {n.x, n.y, n.z, d}; int k = 0; for (int i = 0; i < 4; ++i) for (int j = i; j < 4; ++j) a[k++] += w * v[i] * v[j]; }
    void add(const Quadric& o) { for (int i = 0; i < 10; ++i) a[i] += o.a[i]; }
    double at(V p) const { const double x = p.x, y = p.y, z = p.z; return a[0]*x*x + 2*a[1]*x*y + 2*a[2]*x*z + 2*a[3]*x + a[4]*y*y + 2*a[5]*y*z + 2*a[6]*y + a[7]*z*z + 2*a[8]*z + a[9]; }
};
extern "C" int coarsen(const float* verts, int nv, int* tris, int nt, const unsigned char* fixed, int target) {
    std::vector<V> p(nv); for (int i = 0; i < nv; ++i) p[i] = {verts[i*3], verts[i*3+1], verts[i*3+2]};
    std::vector<std::array<int, 3>> t(nt); std::vector<char> gone(nt, 0); std::vector<std::set<int>> use(nv); std::vector<Quadric> q(nv);
    for (int i = 0; i < nt; ++i) {
        t[i] = {tris[i*3], tris[i*3+1], tris[i*3+2]};
        const V c = cross(p[t[i][1]] - p[t[i][0]], p[t[i][2]] - p[t[i][0]]); const float area = std::sqrt(dot(c, c)); const V n = norm(c);
        for (int v : t[i]) { use[v].insert(i); q[v].plane(n, -dot(n, p[t[i][0]]), area + 1e-9); }
    }
    std::vector<int> stamp(nv, 0); std::vector<char> dead(nv, 0);
    struct Move { double cost; int from, to, s0, s1; bool operator<(const Move& o) const { return cost > o.cost; } };
    std::priority_queue<Move> heap;
    const auto offer = [&](int a, int b) { if (fixed[a]) return; Quadric s = q[a]; s.add(q[b]); const V d = p[a] - p[b]; heap.push({s.at(p[b]) + 1e-7 * dot(d, d), a, b, stamp[a], stamp[b]}); };
    for (int i = 0; i < nt; ++i) for (int k = 0; k < 3; ++k) { offer(t[i][k], t[i][(k+1)%3]); offer(t[i][(k+1)%3], t[i][k]); }
    int left = nt;
    while (left > target && !heap.empty()) {
        const Move m = heap.top(); heap.pop();
        if (dead[m.from] || dead[m.to] || stamp[m.from] != m.s0 || stamp[m.to] != m.s1) continue;
        // Two corners may share just two neighbours, or the surface would pinch. Nothing may fold over.
        std::set<int> na, nb; for (int i : use[m.from]) for (int v : t[i]) na.insert(v); for (int i : use[m.to]) for (int v : t[i]) nb.insert(v);
        int common = 0; for (int v : na) common += v != m.from && v != m.to && nb.count(v); if (common > 2) continue;
        bool ok = true;
        for (int i : use[m.from]) {
            if (t[i][0] == m.to || t[i][1] == m.to || t[i][2] == m.to) continue;
            V o[3], w[3]; for (int k = 0; k < 3; ++k) { o[k] = p[t[i][k]]; w[k] = t[i][k] == m.from ? p[m.to] : o[k]; }
            const V n0 = norm(cross(o[1]-o[0], o[2]-o[0])), c1 = cross(w[1]-w[0], w[2]-w[0]);
            if (dot(c1, c1) < 1e-16f || dot(n0, norm(c1)) < 0.35f) { ok = false; break; }
        }
        if (!ok) continue;
        for (int i : std::vector<int>(use[m.from].begin(), use[m.from].end())) {
            bool has = false; for (int v : t[i]) has |= v == m.to;
            if (has) { gone[i] = 1; --left; for (int v : t[i]) use[v].erase(i); }
            else { for (int& v : t[i]) if (v == m.from) v = m.to; use[m.to].insert(i); }
        }
        use[m.from].clear(); dead[m.from] = 1; q[m.to].add(q[m.from]); ++stamp[m.to];
        std::set<int> near; for (int i : use[m.to]) for (int v : t[i]) if (v != m.to) near.insert(v);
        for (int v : near) { offer(v, m.to); offer(m.to, v); }
    }
    int n = 0; for (int i = 0; i < nt; ++i) if (!gone[i]) { for (int k = 0; k < 3; ++k) tris[n*3+k] = t[i][k]; ++n; }
    return n;
}
