#include "smoke.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {

// How far the balls are bent out of shape, in radii, from one extreme to the other.
constexpr float kBend = 1.1f;
constexpr int kWidest = 88, kMargin = 2;  // cells: of one grid, and of what it reaches beyond its part on every side

// The part of a cloud that one grid answers for. Parts of the same cloud lie side by side, and what touches two of them is in both.
struct Part {
    size_t cloud;
    std::vector<uint32_t> parcels;
    Vec3 lo, hi;
};
struct Whole {
    float weight = 0;   // how much of the view it may cover
    float ball = 1;     // how large its parcels are on average
    Vec3 middle;
};

float axis(Vec3 v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
void setAxis(Vec3* v, int i, float to) { (i == 0 ? v->x : i == 1 ? v->y : v->z) = to; }
float widest(Vec3 e) { return std::max({e.x, e.y, e.z}); }
Vec3 least(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
Vec3 most(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

// As far as its parcels reach, but not beyond where it was.
void shrink(Part* p, const std::vector<SmokeParcel>& all, float ball, float tall) {
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (uint32_t i : p->parcels) {
        const float r = all[i].radius + kBend * 0.5f * ball;
        lo = least(lo, all[i].at - Vec3{r, r * tall, r});
        hi = most(hi, all[i].at + Vec3{r, r * tall, r});
    }
    p->lo = most(p->lo, lo);
    p->hi = least(p->hi, hi);
}

float distance(const Part& p, Vec3 eye) { return length(eye - most(p.lo, least(p.hi, eye))); }

// A third of a degree for each cell would be as fine as anyone can see; finer than its smallest lumps is no use either, and soft smoke has no small ones.
float wanted(const Part& p, Vec3 eye, float ball, float crisp, float coarse) { return (1.7f - 0.75f * crisp) * std::max({0.011f, ball * 0.055f * std::pow(coarse, 0.45f), distance(p, eye) * 0.0052f * coarse}); }

// Sizes that go up in steps, and corners on a raster: then the cells stay where they are while the cloud moves through them.
float stepped(float cell) { return std::exp2(std::ceil(std::log2(cell) * 8) / 8); }

// Finds a place in the big grid for each, in layers of rows. They come largest first.
bool place(std::vector<SmokeVolume>* made) {
    std::vector<size_t> order(made->size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return std::make_pair((*made)[a].size[2], (*made)[a].size[1]) > std::make_pair((*made)[b].size[2], (*made)[b].size[1]); });
    int x = 0, y = 0, z = 0, rowHigh = 0, layerDeep = 0;
    for (size_t i : order) {
        SmokeVolume& v = (*made)[i];
        if (x + v.size[0] > kGridWide) { x = 0; y += rowHigh; rowHigh = 0; }
        if (y + v.size[1] > kGridHigh) { x = y = rowHigh = 0; z += layerDeep; layerDeep = 0; }
        if (z + v.size[2] > kGridDeep) return false;
        v.place[0] = x; v.place[1] = y; v.place[2] = z;
        x += v.size[0];
        rowHigh = std::max(rowHigh, v.size[1]);
        layerDeep = std::max(layerDeep, v.size[2]);
    }
    return true;
}

}  // namespace

void planSmoke(const std::vector<SmokeCloud>& clouds, const std::vector<SmokeParcel>& all, Vec3 eye, int cells, float dt,
               std::vector<SmokeVolume>* volumes, std::vector<SmokeParcel>* parcels, std::vector<SmokeBall>* balls) {
    volumes->clear();
    parcels->clear();
    balls->clear();
    std::vector<Whole> wholes(clouds.size());
    std::vector<size_t> order;
    for (size_t c = 0; c < clouds.size(); ++c) {
        Whole& w = wholes[c];
        if (!clouds[c].count) continue;
        w.ball = 0;
        float sum = 0;
        for (uint32_t i = clouds[c].first; i < clouds[c].first + clouds[c].count; ++i) {
            const SmokeParcel& s = all[i];
            const float far = std::max(length(s.at - eye), s.radius * 0.7f), much = std::min(1.0f, s.thick * s.radius) + 1e-4f;
            w.weight += (s.radius * s.radius) / (far * far) * much;
            w.ball += s.radius * much;  // so that nothing jumps when one comes or goes
            w.middle = w.middle + s.at * much;
            sum += much;
        }
        w.ball /= sum;
        w.middle = w.middle * (1 / sum);
        order.push_back(c);
    }
    // A cloud that has its grid keeps it unless another has become clearly more important: otherwise they would take turns.
    const auto claim = [&](size_t c) { return wholes[c].weight * (clouds[c].solid && *clouds[c].solid > 0.5f ? 1.35f : 1.0f); };
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return claim(a) > claim(b); });
    std::vector<uint8_t> drawn(clouds.size(), 0);
    std::vector<size_t> chosen;
    size_t used = 0;
    for (size_t c : order) {
        if (chosen.size() >= 8 || wholes[c].weight < 0.0006f || used + clouds[c].count > kMostSmokeParcels * 3 / 4) continue;
        chosen.push_back(c);
        used += clouds[c].count;
        drawn[c] = 1;
    }

    // As fine as the number of cells allows: what is further away gets coarser first.
    std::vector<Part> parts;
    std::vector<SmokeVolume> made;
    std::vector<float> wide(clouds.size(), 1);
    float coarse = 1;
    for (int attempt = 0; attempt < 30 && !chosen.empty(); ++attempt, coarse *= 1.15f) {
        parts.clear();
        made.clear();
        size_t total = 0;
        for (size_t c : chosen) {
            Part p{c, {}, {-1e9f, -1e9f, -1e9f}, {1e9f, 1e9f, 1e9f}};
            for (uint32_t i = 0; i < clouds[c].count; ++i) p.parcels.push_back(clouds[c].first + i);
            total += p.parcels.size();
            shrink(&p, all, wholes[c].ball, clouds[c].tall);
            wide[c] = widest(p.hi - p.lo);
            parts.push_back(std::move(p));
        }
        while (parts.size() < kMostVolumes) {  // cut in two whatever falls furthest short of what it should be
            size_t worst = 0;
            float need = 0;
            for (size_t i = 0; i < parts.size(); ++i) {
                const float n = widest(parts[i].hi - parts[i].lo) / (float(kWidest) * wanted(parts[i], eye, wholes[parts[i].cloud].ball, clouds[parts[i].cloud].crisp, coarse));
                if (n > need) { need = n; worst = i; }
            }
            if (need < 1.05f) break;
            const Part whole = parts[worst];
            const Vec3 e = whole.hi - whole.lo;
            const int along = e.x >= e.y && e.x >= e.z ? 0 : e.y >= e.z ? 1 : 2;
            const float ball = wholes[whole.cloud].ball, cut = std::round((axis(whole.lo, along) + axis(whole.hi, along)) * 0.5f / (ball * 0.5f)) * ball * 0.5f;
            Part halves[2] = {{whole.cloud, {}, whole.lo, whole.hi}, {whole.cloud, {}, whole.lo, whole.hi}};
            setAxis(&halves[0].hi, along, cut);
            setAxis(&halves[1].lo, along, cut);
            for (uint32_t i : whole.parcels) {
                const float at = axis(all[i].at, along), r = (all[i].radius + kBend * 0.5f * ball) * (along == 1 ? clouds[whole.cloud].tall : 1);
                if (at - r < cut) halves[0].parcels.push_back(i);
                if (at + r > cut) halves[1].parcels.push_back(i);
            }
            if (halves[0].parcels.empty() || halves[1].parcels.empty() || total + halves[0].parcels.size() + halves[1].parcels.size() - whole.parcels.size() > kMostSmokeParcels) break;
            total += halves[0].parcels.size() + halves[1].parcels.size() - whole.parcels.size();
            for (Part& h : halves) shrink(&h, all, ball, clouds[whole.cloud].tall);
            parts[worst] = std::move(halves[0]);
            parts.push_back(std::move(halves[1]));
        }
        long sum = 0;
        for (const Part& p : parts) {
            SmokeVolume v;
            const Vec3 e = p.hi - p.lo;
            v.cell = stepped(std::max(wanted(p, eye, wholes[p.cloud].ball, clouds[p.cloud].crisp, coarse), widest(e) / float(kWidest)));
            const float raster = v.cell * 4;
            for (int k = 0; k < 3; ++k) {
                v.corner[k] = std::floor((axis(p.lo, k) - kMargin * v.cell) / raster) * raster;
                v.size[k] = std::min(kGridWide, int(std::ceil((axis(p.hi, k) + kMargin * v.cell - v.corner[k]) / raster)) * 4);
                v.lo[k] = axis(p.lo, k);
                v.hi[k] = axis(p.hi, k);
            }
            sum += long(v.size[0]) * v.size[1] * v.size[2];
            made.push_back(v);
        }
        if (sum <= cells && place(&made)) break;
        made.clear();
    }

    for (size_t c = 0; c < clouds.size(); ++c) {
        if (made.empty()) drawn[c] = 0;
        float* s = clouds[c].solid;
        if (s) *s = clampf(*s + (drawn[c] ? dt : -dt) / 0.30f, 0, 1);
    }
    for (size_t i = 0; i < made.size(); ++i) {
        SmokeVolume v = made[i];
        const Part& p = parts[i];
        const SmokeCloud& c = clouds[p.cloud];
        const Whole& w = wholes[p.cloud];
        v.first = int32_t(parcels->size());
        v.count = int32_t(p.parcels.size());
        for (uint32_t k : p.parcels) parcels->push_back(all[k]);
        float thickest = 0, fire = 0;
        Vec3 at;
        for (uint32_t k = c.first; k < c.first + c.count; ++k) {  // of the whole cloud, so that its parts look the same
            const SmokeParcel& s = all[k];
            thickest = std::max(thickest, s.thick);
            const float glow = std::pow(std::max(0.0f, s.heat - 0.25f), 2.0f) * s.radius * s.radius;
            at = at + s.at * glow;
            fire += glow;
        }
        for (int k = 0; k < 2; ++k) { v.color[k][0] = c.color[k].x; v.color[k][1] = c.color[k].y; v.color[k][2] = c.color[k].z; }
        v.color[0][3] = std::max(thickest * 1.8f, 0.01f);  // several parcels overlap; what is thicker still hides everything anyway
        v.color[1][3] = c.crisp;
        v.forward = c.forward;
        v.fade = c.solid ? smooth01(*c.solid) : 1.0f;
        if (fire > 1e-5f) { at = at * (1 / fire); v.fire[0] = at.x; v.fire[1] = at.y; v.fire[2] = at.z; v.fire[3] = fire; }
        v.middle[0] = w.middle.x; v.middle[1] = w.middle.y; v.middle[2] = w.middle.z;
        v.fine = 0.55f / w.ball;
        v.bend = 0.19f / w.ball;
        v.much = kBend * w.ball;
        v.time = c.time;
        v.wide = wide[p.cloud];
        v.tall = c.tall;
        v.soft = clampf(v.wide / 60, v.cell * 0.8f, v.cell * 1.25f);  // about a cell, but without its steps: they would show
        volumes->push_back(v);
    }
    for (size_t c = 0; c < clouds.size(); ++c) {
        const float rest = !drawn[c] ? 1.0f : clouds[c].solid ? 1 - smooth01(*clouds[c].solid) : 0.0f;
        if (rest <= 0.01f) continue;
        for (uint32_t i = 0; i < clouds[c].count; ++i) {
            SmokeBall b{all[clouds[c].first + i], {}, clouds[c].forward};
            b.parcel.thick *= rest;
            b.color = mix(clouds[c].color[0], clouds[c].color[1], b.parcel.tint);
            balls->push_back(b);
        }
    }
}

}  // namespace vern
