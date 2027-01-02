"""Meshes as loose corners, and what can be done to them before they go into the game."""
import os, struct, subprocess, sys, tempfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.environ.get('GEAR_BIN', '/home/claude/work/imp')


class Soup:
    """Triangles as rows of three corners: pos (n, 3), nor (n, 3), uv (n, 2), layer (n,)."""

    def __init__(self, pos, nor, uv, layer=0):
        self.pos, self.nor, self.uv = np.asarray(pos, float).copy(), np.asarray(nor, float).copy(), np.asarray(uv, float).copy()
        self.layer = np.broadcast_to(np.asarray(layer, float), (len(self.pos),)).copy()

    def __add__(self, o):
        return Soup(np.vstack([self.pos, o.pos]), np.vstack([self.nor, o.nor]), np.vstack([self.uv, o.uv]), np.concatenate([self.layer, o.layer]))

    def copy(self): return Soup(self.pos, self.nor, self.uv, self.layer)

    def moved(self, by):
        s = self.copy(); s.pos += by
        return s

    def turned(self, m, scale=1.0):
        """m: a rotation matrix (or a mirror: then the triangles are turned round too)."""
        s = self.copy(); m = np.asarray(m, float)
        s.pos, s.nor = s.pos @ m.T * scale, s.nor @ m.T
        return s.flipped() if np.linalg.det(m) < 0 else s

    def flipped(self):
        s = self.copy(); order = np.arange(len(s.pos)).reshape(-1, 3)[:, ::-1].reshape(-1)
        s.pos, s.nor, s.uv, s.layer = s.pos[order], s.nor[order], s.uv[order], s.layer[order]
        return s

    def where(self, keep):
        """Keeps the triangles for which keep(centre) is true."""
        k = np.repeat(keep(self.pos.reshape(-1, 3, 3).mean(1)), 3)
        return Soup(self.pos[k], self.nor[k], self.uv[k], self.layer[k])

    def tangents(self):
        p, uv = self.pos.reshape(-1, 3, 3), self.uv.reshape(-1, 3, 2)
        e1, e2, d1, d2 = p[:, 1] - p[:, 0], p[:, 2] - p[:, 0], uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
        det = d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]
        k = np.where(np.abs(det) > 1e-14, 1 / np.where(np.abs(det) > 1e-14, det, 1), 0)[:, None]
        t, b = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) * k, (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) * k
        fn = np.cross(e1, e2)
        hand = np.where((np.cross(fn, t) * b).sum(1) < 0, -1.0, 1.0)
        area = np.linalg.norm(fn, axis=1)[:, None]
        t = t / np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-12) * area
        t, hand = np.repeat(t, 3, 0), np.repeat(hand, 3)
        key = np.round(np.hstack([self.pos * 2e5, self.nor * 500, self.uv * 2e4, hand[:, None]])).astype(np.int64)
        _, inv = np.unique(key, axis=0, return_inverse=True)
        inv = inv.reshape(-1)
        total = np.zeros((inv.max() + 1, 3))
        np.add.at(total, inv, t)
        t = total[inv]
        t -= self.nor * (t * self.nor).sum(1, keepdims=True)
        bad = np.linalg.norm(t, axis=1) < 1e-9
        t[bad] = np.cross(self.nor[bad], np.array([0.31, 0.9, 0.17]))
        return t / np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-12), hand


def soup(m, layer=0):
    """From one of the readers."""
    i = m['tri'].reshape(-1)
    n = m['nor']
    if n is None:
        v = m.get('vert', np.arange(len(m['pos'])))
        n = smooth(m['pos'], m['tri'], v)
    return Soup(m['pos'][i], n[i] if len(n) == len(m['pos']) else n, m['uv'][i], layer)


def smooth(pos, tri, vert, sharp=0.72):
    """Normals for corners that share a vertex, except across hard edges."""
    f = np.cross(pos[tri[:, 1]] - pos[tri[:, 0]], pos[tri[:, 2]] - pos[tri[:, 0]])
    unit = f / np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-20)
    out = np.zeros_like(pos)
    ids = vert[tri]
    order = np.argsort(ids.reshape(-1), kind='stable')
    faces = np.repeat(np.arange(len(tri)), 3)[order]
    corners = tri.reshape(-1)[order]
    vs = ids.reshape(-1)[order]
    ends = np.nonzero(np.diff(vs))[0] + 1
    for a, b in zip(np.r_[0, ends], np.r_[ends, len(vs)]):
        fs = faces[a:b]
        same = unit[fs] @ unit[fs].T > sharp
        n = same @ f[fs]
        out[corners[a:b]] = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-20)
    return out


def versions(s, steps, care=1.0, rough=True):
    """steps: [(share of triangles, error in metres)], finest first. Returns [(corners (n, 13), indices)]."""
    t, hand = s.tangents()
    c = np.hstack([s.pos, s.nor, s.uv, t, hand[:, None], s.layer[:, None]]).astype('<f4')
    with tempfile.TemporaryDirectory() as d:
        with open(d + '/in', 'wb') as f:
            f.write(struct.pack('<2I', len(c), len(steps)))
            f.write(np.asarray(steps, '<f4').tobytes())
            f.write(c.tobytes())
        subprocess.run([BIN + '/simplify', d + '/in', d + '/out', str(care)] + (['rough'] if rough else []), check=True)
        b, out, p = open(d + '/out', 'rb').read(), [], 0
        for _ in steps:
            n, m = struct.unpack_from('<2I', b, p); p += 8
            v = np.frombuffer(b, '<f4', n * 13, p).reshape(-1, 13); p += n * 52
            i = np.frombuffer(b, '<u4', m, p); p += m * 4
            out.append((v, i))
        return out


def look_around(s, size, light=0.04, edge=0.002, round_=0.0008, others=None):
    """place, normal (size, size, 3), light reaching it, how much of an edge it is, where anything is, the slope of rounded edges, and which triangle."""
    t, hand = s.tangents()
    tri = np.hstack([s.pos, s.nor, s.uv, t, hand[:, None]]).astype('<f4')
    block = np.vstack([np.hstack([o.pos, o.nor]) for o in [s] + (others or [])]).astype('<f4')
    with tempfile.TemporaryDirectory() as d:
        with open(d + '/in', 'wb') as f:
            f.write(struct.pack('<3i3f', len(tri) // 3, len(block) // 3, size, light, edge, round_))
            f.write(tri.tobytes()); f.write(block.tobytes())
        subprocess.run([BIN + '/texbake', d + '/in', d + '/out'], check=True)
        a = np.fromfile(d + '/out', '<f4').reshape(size, size, 13)
    return a[..., :3], a[..., 3:6], a[..., 6], a[..., 7], a[..., 8] > 0.2, a[..., 9:12], a[..., 12].astype(int)


def pack_boxes(sizes, size, margin=5):
    """Places rectangles (n, 2) in a unit square, as large as will fit. Returns their corners and the scale."""
    order = np.lexsort((-sizes[:, 0], -sizes[:, 1]))

    def pack(scale):
        where = np.zeros((len(sizes), 2)); gap = margin / size
        free = [(gap, gap, 1 - gap, 1 - gap)]  # rectangles that are still empty
        for k in order:
            need = sizes[k] * scale + gap
            best = None
            for i, (x0, y0, x1, y1) in enumerate(free):
                if x1 - x0 >= need[0] and y1 - y0 >= need[1]:
                    fit = min(x1 - x0 - need[0], y1 - y0 - need[1])
                    if best is None or (y0, fit) < best[0]: best = ((y0, fit), i)
            if best is None: return None
            x0, y0, x1, y1 = free[best[1]]
            where[k] = x0, y0
            hit = (x0, y0, x0 + need[0], y0 + need[1])
            new = []
            for r in free:
                if hit[0] >= r[2] or hit[2] <= r[0] or hit[1] >= r[3] or hit[3] <= r[1]: new.append(r); continue
                if hit[0] > r[0]: new.append((r[0], r[1], hit[0], r[3]))
                if hit[2] < r[2]: new.append((hit[2], r[1], r[2], r[3]))
                if hit[1] > r[1]: new.append((r[0], r[1], r[2], hit[1]))
                if hit[3] < r[3]: new.append((r[0], hit[3], r[2], r[3]))
            new = [r for r in new if r[2] - r[0] > gap and r[3] - r[1] > gap]
            free = [r for i, r in enumerate(new) if not any(j != i and q[0] <= r[0] and q[1] <= r[1] and q[2] >= r[2] and q[3] >= r[3] and (q != r or j < i) for j, q in enumerate(new))]
        return where

    lo, hi, best, keep = 0.0, (1.0 / max((sizes[:, 0] * sizes[:, 1]).sum(), 1e-12)) ** 0.5, None, 0
    for _ in range(12):
        mid = (lo + hi) / 2
        got = pack(mid)
        if got is None: hi = mid
        else: lo, best, keep = mid, got, mid
    return best, keep


def unwrap(s, size, margin=5, lean=0.66, along=(0, 0, 1), weight=None):
    """Gives a model without a picture layout one: pieces that face about the same way, laid flat and packed.

    weight: how much room each triangle's part deserves (1 = as large as it is).
    """
    p = s.pos.reshape(-1, 3, 3)
    n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    area = np.linalg.norm(n, axis=1)
    n /= np.maximum(area[:, None], 1e-20)
    span = np.ptp(s.pos, axis=0).max()
    _, v = np.unique(np.round(s.pos / span * 2e5).astype(np.int64), axis=0, return_inverse=True)
    v = v.reshape(-1, 3)
    edges = {}
    for t in range(len(v)):
        for k in range(3):
            e = (v[t, k], v[t, (k + 1) % 3])
            edges.setdefault((min(e), max(e)), []).append(t)
    near = [[] for _ in range(len(v))]
    for ts in edges.values():
        if len(ts) < 7:
            for a in ts: near[a] += [b for b in ts if b != a]
    w = np.ones(len(v)) if weight is None else np.asarray(weight, float)
    chart, charts = np.full(len(v), -1), []
    for start in np.argsort(-area):
        if chart[start] >= 0: continue
        mine, queue, mean = [], [start], n[start]
        chart[start] = len(charts)
        while queue:
            t = queue.pop()
            mine.append(t)
            for b in near[t]:
                if chart[b] < 0 and n[b] @ n[start] > lean and w[b] == w[start]:
                    chart[b] = len(charts); queue.append(b)
        charts.append(np.array(mine))
    along = np.asarray(along, float)
    flat, sizes = np.zeros((len(v), 3, 2)), []
    for ts in charts:
        m = (n[ts] * area[ts, None]).sum(0); m /= max(np.linalg.norm(m), 1e-20)
        u = along - m * (along @ m)
        if np.linalg.norm(u) < 0.2: u = np.array([1.0, 0, 0]) - m * m[0]
        u /= np.linalg.norm(u)
        b = np.cross(m, u)
        q = np.stack([p[ts] @ u, p[ts] @ b], -1) * w[ts[0]]
        lo = q.reshape(-1, 2).min(0)
        flat[ts] = q - lo
        sizes.append(np.ptp(q.reshape(-1, 2), axis=0))
    sizes = np.array(sizes)
    turned = sizes[:, 1] > sizes[:, 0]
    for k in np.nonzero(turned)[0]:
        f = flat[charts[k]]
        flat[charts[k]] = np.stack([f[..., 1], sizes[k, 0] - f[..., 0]], -1)
    sizes[turned] = sizes[turned][:, ::-1]
    best, keep = pack_boxes(sizes, size, margin)
    out = s.copy()
    uv = flat * keep
    for k, ts in enumerate(charts): uv[ts] += best[k]
    out.uv = uv.reshape(-1, 2)
    print('    laid out in %d pieces, %.2f mm to a texel' % (len(charts), 1000 / (keep * size)))
    return out
