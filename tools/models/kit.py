"""A small modelling kit: everything VERN's detailed models are made of.

Metres, +X right, +Y up, -Z forward. A Part collects triangles; each vertex has a
colour, a finish (what the surface is made of), a share of team paint, and wear
(bare metal on edges). tools/models/build.py runs all of it and writes
app/src/main/cpp/render/models.bin and model_names.h.
"""
import math
import numpy as np

# Must match the table in tools/gear/guns.py.
PAINT, GUNMETAL, POLYMER, STEEL, RUBBER, CLOTH, SKIN, GLASS, BRASS, GLOW, WEBBING, WOOD, LENS = range(13)

LOD = 0  # which version is being made: 0 near, 1 middling, 2 far


def fine(): return LOD == 0
def level(a, b, c=None): return (a, b, b if c is None else c)[LOD]


class Look:
    """How a surface looks. `paint` is how much of the colour the game decides (camouflage, team)."""
    def __init__(self, rgb, finish=PAINT, paint=0.0, wear=0.0, lamp=0.0):
        self.rgb, self.finish, self.paint, self.wear, self.lamp = rgb, finish, paint, wear, lamp

    def but(self, **k):
        n = Look(self.rgb, self.finish, self.paint, self.wear, self.lamp)
        n.__dict__.update(k)
        return n


def rot(axis, angle):
    a = np.array(axis, float); a /= np.linalg.norm(a)
    c, s = math.cos(angle), math.sin(angle); x, y, z = a
    return np.array([[c + x*x*(1-c), x*y*(1-c) - z*s, x*z*(1-c) + y*s],
                     [y*x*(1-c) + z*s, c + y*y*(1-c), y*z*(1-c) - x*s],
                     [z*x*(1-c) - y*s, z*y*(1-c) + x*s, c + z*z*(1-c)]])


def unit(v):
    v = np.asarray(v, float); n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(n, 1e-12)


def earcut(loops):
    """Triangulates a flat shape: an outline and holes, as lists of (x, y). Returns corners numbered through all loops."""
    def area(p): return 0.5 * sum(p[i-1][0]*p[i][1] - p[i][0]*p[i-1][1] for i in range(len(p)))
    pts, rings, k = [], [], 0
    for j, loop in enumerate(loops):
        ids = list(range(k, k + len(loop))); k += len(loop); pts += [tuple(map(float, q)) for q in loop]
        if (area(loop) > 0) != (j == 0): ids.reverse()
        rings.append(ids)
    flip = area(loops[0]) < 0
    outer = rings[0]
    for hole in sorted(rings[1:], key=lambda r: -max(pts[i][0] for i in r)):
        h = max(range(len(hole)), key=lambda i: pts[hole[i]][0]); H = pts[hole[h]]
        order = sorted(range(len(outer)), key=lambda i: (pts[outer[i]][0]-H[0])**2 + (pts[outer[i]][1]-H[1])**2)
        def crosses(a, b, c, d):
            o = lambda p, q, r: (q[0]-p[0])*(r[1]-p[1]) - (q[1]-p[1])*(r[0]-p[0])
            return o(a, b, c)*o(a, b, d) < -1e-16 and o(c, d, a)*o(c, d, b) < -1e-16
        for o in order:
            O = pts[outer[o]]
            segs = [(outer[i-1], outer[i]) for i in range(len(outer))] + [(r[i-1], r[i]) for r in rings[1:] for i in range(len(r))]
            if not any(crosses(H, O, pts[a], pts[b]) for a, b in segs): break
        outer = outer[:o+1] + hole[h:] + hole[:h+1] + outer[o:]
    tris, idx = [], outer
    def cross(a, b, c): return (pts[b][0]-pts[a][0])*(pts[c][1]-pts[a][1]) - (pts[b][1]-pts[a][1])*(pts[c][0]-pts[a][0])
    guard = 0
    while len(idx) > 3 and guard < 10000:
        guard += 1
        best, n = None, len(idx)
        for i in range(n):
            a, b, c = idx[i-1], idx[i], idx[(i+1) % n]
            w = cross(a, b, c)
            if w <= 1e-14: continue
            if any(q not in (a, b, c) and pts[q] not in (pts[a], pts[b], pts[c]) and cross(a, b, q) >= 0 and cross(b, c, q) >= 0 and cross(c, a, q) >= 0 for q in idx): continue
            la = max((pts[p][0]-pts[q][0])**2 + (pts[p][1]-pts[q][1])**2 for p, q in ((a, b), (b, c), (c, a)))
            score = w / la
            if best is None or score > best[0]: best = (score, i)
        if best is None:  # only slivers are left
            i = min(range(n), key=lambda i: abs(cross(idx[i-1], idx[i], idx[(i+1) % n])))
        else:
            i = best[1]; tris.append((idx[i-1], idx[i], idx[(i+1) % n]))
        idx = idx[:i] + idx[i+1:]
    if len(idx) == 3: tris.append(tuple(idx))
    return [(a, c, b) for a, b, c in tris] if flip else tris


class Part:
    def __init__(self, name, ao=0.25, closed=False):
        """ao: how far away (metres) things still darken a corner."""
        self.name, self.ao = name, ao
        self.P, self.N, self.C, self.S, self.T, self.n = [], [], [], [], [], 0
        self.stack = [(np.eye(3), np.zeros(3))]
        self.mirror = False

    # ---- placing
    def at(self, pos=(0, 0, 0), *turns):
        """with part.at((x,y,z), ((0,1,0), angle), ...): everything inside is placed there."""
        part = self
        R = np.eye(3)
        for axis, angle in turns: R = R @ rot(axis, angle)
        class Frame:
            def __enter__(s):
                R0, t0 = part.stack[-1]; part.stack.append((R0 @ R, R0 @ np.array(pos, float) + t0))
            def __exit__(s, *a): part.stack.pop()
        return Frame()

    def raw(self, P, N, T, look, wear=None, lamp=None):
        P, N = np.asarray(P, float).reshape(-1, 3), np.asarray(N, float).reshape(-1, 3)
        R, t = self.stack[-1]
        T = np.asarray(T, int).reshape(-1, 3)
        P, N = P @ R.T + t, unit(N @ R.T)
        if self.mirror:
            P, N, T = P * [-1, 1, 1], N * [-1, 1, 1], T[:, ::-1]
        k = len(P)
        w = np.full(k, look.wear) if wear is None else np.broadcast_to(np.asarray(wear, float), (k,))
        rgb = look.rgb if np.ndim(look.rgb) == 2 else np.tile(look.rgb, (k, 1))
        self.P.append(P); self.N.append(np.c_[N, w]); self.C.append(np.c_[rgb, np.full(k, look.paint)])
        self.S.append(np.c_[np.ones(k), np.full(k, look.finish), np.full(k, look.lamp) if lamp is None else lamp])
        self.T.append(T + self.n); self.n += k

    # ---- solids
    def solid(self, V, faces, look, bevel=0.003, crease=32, wear=0.55, skip=(), drop=None):
        """Flat faces (each a loop of corners, or [outline, hole, ...]), counter-clockwise from outside.
        Sharp edges are rounded off by `bevel`; faces that meet at less than `crease` degrees run into each other."""
        V = np.asarray(V, float)
        if LOD == 2 or (LOD == 1 and bevel < 0.004): bevel = 0
        F = [[list(l) for l in f] if isinstance(f[0], (list, tuple)) else [list(f)] for f in faces]
        Nf = []
        for f in F:
            l = V[f[0]]; n = np.zeros(3)
            for i in range(len(l)): n += np.cross(l[i-1], l[i])
            Nf.append(unit(n))
        if drop: skip = list(skip) + [i for i, f in enumerate(F) if drop(Nf[i], V[f[0]].mean(0))]   # faces nobody may see
        edge = {}
        for fi, f in enumerate(F):
            for li, l in enumerate(f):
                for i in range(len(l)): edge[(l[i-1], l[i])] = (fi, li, i)
        cosc = math.cos(math.radians(crease))
        def smooth(a, b):
            if (b, a) not in edge or (a, b) not in edge: return None
            return float(Nf[edge[(a, b)][0]] @ Nf[edge[(b, a)][0]]) > cosc
        pos, nor, ids, tri, wr = [], [], {}, [], []
        # Corner normals: the mean over faces joined to this one by smooth edges round that corner.
        around = {}
        for fi, f in enumerate(F):
            for li, l in enumerate(f):
                for i, v in enumerate(l): around.setdefault(v, []).append((fi, li, i))
        def group(fi, li, i):
            v = F[fi][li][i]; seen, todo = {fi}, [(fi, li, i)]
            while todo:
                a, b, c = todo.pop(); l = F[a][b]
                for e in ((l[c-1], v), (v, l[(c+1) % len(l)])):
                    if smooth(*e):
                        g, h, k = edge[(e[1], e[0])]
                        if g not in seen:
                            seen.add(g); todo.append((g, h, F[g][h].index(v)))
            return seen
        for fi, f in enumerate(F):
            for li, l in enumerate(f):
                n = len(l)
                for i, v in enumerate(l):
                    p, a, b = V[v], V[l[i-1]], V[l[(i+1) % n]]
                    e0, e1 = unit(p - a), unit(b - p)
                    s0, s1 = smooth(l[i-1], v), smooth(v, l[(i+1) % n])
                    c0, c1 = (bevel if s is False else 0 for s in (s0, s1))
                    i0, i1 = np.cross(Nf[fi], e0), np.cross(Nf[fi], e1)   # inward in the plane of the face
                    d = e0[0]*0 + float(np.dot(np.cross(e0, e1), Nf[fi]))
                    if abs(d) < 0.05: q = p + i0 * max(c0, c1)
                    else:
                        # p + x e0 + y e1, c0 from the first edge and c1 from the second
                        y = c0 / float(i0 @ e1); x = c1 / float(i1 @ e0)
                        q = p + x * e0 + y * e1
                    ids[(fi, li, i)] = len(pos); pos.append(q)
                    nor.append(unit(sum(Nf[g] for g in group(fi, li, i)))); wr.append(0)
        for fi, f in enumerate(F):
            if fi in skip: continue
            axis = Nf[fi]; u = unit(np.cross(axis, [0, 1, 0] if abs(axis[1]) < 0.9 else [1, 0, 0])); w = np.cross(axis, u)
            flat = [ids[(fi, li, i)] for li, l in enumerate(f) for i in range(len(l))]
            loops = [[(pos[ids[(fi, li, i)]] @ u, pos[ids[(fi, li, i)]] @ w) for i in range(len(l))] for li, l in enumerate(f)]
            for a, b, c in earcut(loops): tri.append((flat[a], flat[b], flat[c]))
        if bevel:
            def own(k):
                pos.append(pos[k]); nor.append(nor[k]); wr.append(wear); return len(pos) - 1
            copies = {}
            def worn(k):
                if k not in copies: copies[k] = own(k)
                return copies[k]
            for (a, b), (fi, li, i) in edge.items():
                if a > b or (b, a) not in edge or fi in skip: continue
                g, h, k = edge[(b, a)]
                if g in skip: continue
                n0, n1 = len(F[fi][li]), len(F[g][h])
                q = [ids[(fi, li, (i-1) % n0)], ids[(fi, li, i)], ids[(g, h, (k-1) % n1)], ids[(g, h, k)]]
                # fi has a->b; g has b->a: its corners are b then a
                A0, B0, B1, A1 = q
                if smooth(a, b) and np.allclose(pos[A0], pos[A1]) and np.allclose(pos[B0], pos[B1]): continue
                A0, B0, B1, A1 = map(worn, (A0, B0, B1, A1))
                tri += [(A0, A1, B1), (A0, B1, B0)]
            for v, corners in around.items():
                ring, c = [], corners[0]
                while c not in ring and len(ring) < 20:
                    ring.append(c); l = F[c[0]][c[1]]; e = (v, l[(c[2]+1) % len(l)])
                    if (e[1], e[0]) not in edge: ring = []; break
                    g, h, k = edge[(e[1], e[0])]; c = (g, h, F[g][h].index(v))
                if len(ring) < 3: continue
                q = [worn(ids[x]) for x in ring]
                mean = sum(nor[x] for x in q)
                for j in range(1, len(q) - 1):
                    a, b, c = q[0], q[j], q[j+1]
                    n = np.cross(pos[b] - pos[a], pos[c] - pos[a])
                    if np.linalg.norm(n) < 1e-14: continue
                    tri.append((a, b, c) if n @ mean > 0 else (a, c, b))
        pos = np.array(pos); tri = np.array(tri)
        area = np.linalg.norm(np.cross(pos[tri[:, 1]] - pos[tri[:, 0]], pos[tri[:, 2]] - pos[tri[:, 0]]), axis=1)
        self.raw(pos, nor, tri[area > 1e-12], look, wear=np.maximum(wr, look.wear) if bevel else None)

    def box(self, lo, hi, look, bevel=0.003, wear=0.55, skip=''):
        """skip: faces never seen, as a string of -x +x -y +y -z +z."""
        x0, y0, z0 = lo; x1, y1, z1 = hi
        V = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        F = {'-x': (0, 4, 7, 3), '+x': (1, 2, 6, 5), '-y': (0, 1, 5, 4), '+y': (3, 7, 6, 2), '-z': (0, 3, 2, 1), '+z': (4, 5, 6, 7)}
        b = min(bevel, 0.45 * min(x1-x0, y1-y0, z1-z0))
        names = list(F)
        self.solid(V, list(F.values()), look, b, wear=wear, skip=[names.index(s) for s in skip.split()])

    def block(self, centre, half, look, bevel=0.003, wear=0.55, turn=()):
        with self.at(centre, *turn): self.box([-h for h in half], half, look, bevel, wear)

    def prism(self, outline, z0, z1, look, bevel=0.003, holes=(), crease=32, wear=0.55, axis='z', shrink=None, drop=None):
        """An outline pushed from z0 to z1. axis 'x': outline is (z, y) seen from the right... see code; 'y': outline (x, z)."""
        loops = [list(outline)] + [list(h) for h in holes]
        def ccw(p): return sum(p[i-1][0]*p[i][1] - p[i][0]*p[i-1][1] for i in range(len(p))) > 0
        V, F, top, bottom = [], [], [], []
        for j, l in enumerate(loops):
            if ccw(l) != (j == 0): l = l[::-1]
            k, n = len(V), len(l)
            for x, y in l: V.append((x, y, z0))
            for x, y in l:
                if shrink: x, y = x*shrink, y*shrink
                V.append((x, y, z1))
            bottom.append([k + i for i in range(n)][::-1]); top.append([k + n + i for i in range(n)])
            for i in range(n): F.append([k + i, k + (i+1) % n, k + n + (i+1) % n, k + n + i])
        F += [top, bottom]
        V = np.array(V, float)
        if axis == 'x':   # outline given as (z, y); pushed along x
            V = np.c_[V[:, 2], V[:, 1], V[:, 0]]; F = [[list(l)[::-1] for l in (f if isinstance(f[0], list) else [f])] for f in F]
        elif axis == 'y':  # outline given as (x, z); pushed up
            V = np.c_[V[:, 0], V[:, 2], V[:, 1]]; F = [[list(l)[::-1] for l in (f if isinstance(f[0], list) else [f])] for f in F]
        self.solid(V, F, look, bevel, crease, wear, drop=drop)

    def plate(self, corners, thick, look, holes=(), bevel=0.004, wear=0.55, both=True):
        """A flat plate: corners in space, counter-clockwise from its outer side, `thick` deep behind it. Holes lie in it too."""
        C = np.array(corners, float); n = np.zeros(3)
        for i in range(len(C)): n += np.cross(C[i-1], C[i])
        n = unit(n); V, F, front, back = [], [], [], []
        for j, l in enumerate([C] + [np.array(h, float) for h in holes]):
            m = np.zeros(3)
            for i in range(len(l)): m += np.cross(l[i-1] - l[0], l[i] - l[0])
            if (m @ n > 0) != (j == 0): l = l[::-1]
            k, c = len(V), len(l)
            V += list(l) + list(l - n * thick)
            front.append([k + i for i in range(c)]); back.append([k + c + i for i in range(c)][::-1])
            for i in range(c): F.append([k + (i+1) % c, k + i, k + c + i, k + c + (i+1) % c])
        F += [front] + ([back] if both else [])
        self.solid(V, F, look, bevel, 20, wear)

    # ---- round things
    def lathe(self, profile, look, n=24, axis='z', start=0.0, turn=2*math.pi, crease=40, wear=0.0, caps=True):
        """profile: [(radius, along)], in order; the outside is on the left when going along +axis with radius up... looks: a Look or one per stretch."""
        if LOD: n = max(level(n, max(8, n // 2), 6), 3)
        pr = [(float(r), float(h)) for r, h in profile]
        full = abs(turn - 2*math.pi) < 1e-6
        m = n + 1
        ang = start + turn * np.arange(m) / n
        cs, sn = np.cos(ang), np.sin(ang)
        seg = []
        for i in range(len(pr) - 1):
            dr, dh = pr[i+1][0] - pr[i][0], pr[i+1][1] - pr[i][1]
            L = math.hypot(dr, dh); seg.append((dh / L, -dr / L) if L > 1e-9 else None)   # (radial, along) normal
        cosc = math.cos(math.radians(crease))
        for i in range(len(pr) - 1):
            if seg[i] is None: continue
            lk = look[i] if isinstance(look, (list, tuple)) else look
            ends = []
            for j, other in ((i, i-1), (i+1, i+1)):
                a = np.array(seg[i])
                if 0 <= other < len(seg) and seg[other] is not None:
                    b = np.array(seg[other])
                    if a @ b > cosc: a = a + b
                ends.append(unit(a))
            P, N = [], []
            for (r, h), (nr, nh) in zip((pr[i], pr[i+1]), ends):
                P.append(np.c_[cs*r, sn*r, np.full(m, h)]); N.append(np.c_[cs*nr, sn*nr, np.full(m, nh)])
            P, N = np.concatenate(P), np.concatenate(N)
            T = []
            for k in range(n):
                a, b, c, d = k, k+1, m+k+1, m+k
                if pr[i][0] > 1e-7: T.append((a, b, c))
                if pr[i+1][0] > 1e-7: T.append((a, c, d))
            L = math.hypot(pr[i+1][0]-pr[i][0], pr[i+1][1]-pr[i][1])
            self.raw(self._axis(P, axis), self._axis(N, axis), T, lk, wear=max(lk.wear, wear if L < 0.006 else 0))

    @staticmethod
    def _axis(P, axis):
        if axis == 'z': return P
        if axis == 'y': return np.c_[P[:, 1], P[:, 2], P[:, 0]]
        return np.c_[P[:, 2], P[:, 0], P[:, 1]]

    def rod(self, a, b, r, look, r2=None, n=12, bevel=0.0, caps=True):
        """A round bar from a to b."""
        a, b = np.array(a, float), np.array(b, float); d = b - a; L = np.linalg.norm(d); r2 = r if r2 is None else r2
        z = d / L; x = unit(np.cross([0, 1, 0] if abs(z[1]) < 0.9 else [1, 0, 0], z)); y = np.cross(z, x)
        bv = 0 if LOD == 2 else min(bevel, 0.4*L, 0.9*min(r, r2))
        prof = ([(0, 0), (r - bv, 0)] if caps else []) + ([(r, bv)] if bv or not caps else []) + ([(r2, L - bv)] if bv or not caps else []) + ([(r2 - bv, L), (0, L)] if caps else [])
        self.stack.append((self.stack[-1][0] @ np.c_[x, y, z], self.stack[-1][0] @ a + self.stack[-1][1]))
        self.lathe(prof, look, n, wear=0.5 if bevel else 0)
        self.stack.pop()

    def tube(self, path, r, look, n=8, closed=False, caps=True):
        """A bent pipe or cable. r: one radius or one for each point."""
        P = np.array(path, float); m = len(P); R = np.broadcast_to(np.asarray(r, float), (m,))
        if LOD: n = level(n, max(5, n // 2), 4)
        t = unit(np.gradient(P, axis=0)) if not closed else unit(np.roll(P, -1, 0) - np.roll(P, 1, 0))
        u = unit(np.cross(t[0], [0, 1, 0] if abs(t[0][1]) < 0.9 else [1, 0, 0]))
        V, N, T = [], [], []
        a = 2*np.pi*np.arange(n + 1)/n
        for i in range(m):
            u = unit(u - t[i]*(u @ t[i])); w = np.cross(t[i], u)
            d = np.outer(np.cos(a), u) + np.outer(np.sin(a), w)
            V.append(P[i] + d*R[i]); N.append(d)
        for i in range(m if closed else m - 1):
            for k in range(n):
                A, B, C, D = i*(n+1)+k, i*(n+1)+k+1, ((i+1) % m)*(n+1)+k+1, ((i+1) % m)*(n+1)+k
                T += [(A, B, C), (A, C, D)]
        V, N = np.concatenate(V), np.concatenate(N)
        if caps and not closed:
            for i, s in ((0, -1), (m-1, 1)):
                k = len(V); ring = V[i*(n+1):i*(n+1)+n]
                V = np.r_[V, ring]; N = np.r_[N, np.tile(t[i]*s, (n, 1))]
                for j in range(1, n-1): T.append((k, k+j, k+j+1) if s > 0 else (k, k+j+1, k+j))
        self.raw(V, N, T, look)

    def sheet(self, f, nu, nv, look, crease=180, flip=False, both=False, wear=None, out=None):
        """A smooth surface f(u, v) -> point, u and v from 0 to 1. Its outside is where dv x du... use flip if it comes out inside out."""
        u, v = np.meshgrid(np.linspace(0, 1, nu+1), np.linspace(0, 1, nv+1))
        P = np.array([f(a, b) for a, b in zip(u.ravel(), v.ravel())], float).reshape(nv+1, nu+1, 3)
        self.grid(P, look, flip, both, wear, out=out)

    def grid(self, P, look, flip=False, both=False, wear=None, closeu=False, out=None):
        """out: a point behind the surface, if which side is outside is not known."""
        P = np.asarray(P, float); nv, nu = P.shape[0], P.shape[1]
        if closeu: P = np.concatenate([P, P[:, :1]], 1); nu += 1
        N = np.zeros_like(P); T = []
        q = np.cross(P[:-1, 1:] - P[:-1, :-1], P[1:, :-1] - P[:-1, :-1]) + np.cross(P[1:, :-1] - P[1:, 1:], P[:-1, 1:] - P[1:, 1:])
        if out is not None: flip = float((q * (P[:-1, :-1] - np.asarray(out, float))).sum()) < 0
        for a in (0, 1):
            for b in (0, 1): N[a:nv-1+a, b:nu-1+b] += q
        if closeu: s = N[:, 0] + N[:, -1]; N[:, 0] = N[:, -1] = s
        for j in range(nv-1):
            for i in range(nu-1):
                A, B, C, D = j*nu+i, j*nu+i+1, (j+1)*nu+i+1, (j+1)*nu+i
                T += [(A, B, C), (A, C, D)]
        T = np.array(T); N = unit(N)
        wr = None if wear is None else np.asarray(wear).ravel()
        if not flip or both: self.raw(P.reshape(-1, 3), N.reshape(-1, 3), T, look, wr)
        if flip or both: self.raw(P.reshape(-1, 3), -N.reshape(-1, 3), T[:, ::-1], look, wr)

    def ball(self, c, r, look, n=12, squash=(1, 1, 1)):
        m = max(3, level(n, n*2//3, 4) // 2)
        prof = [(r*math.sin(math.pi*i/m), -r*math.cos(math.pi*i/m)) for i in range(m+1)]
        with self.at(c):
            R, t = self.stack[-1]; self.stack[-1] = (R @ np.diag(squash), t)
            self.lathe(prof, look, n, crease=180)

    # ---- small things every machine has
    def bolt(self, at, normal, r, look, h=None, sides=6):
        """A bolt head."""
        if not fine(): return
        h = h or r * 0.7; z = unit(normal); x = unit(np.cross([0, 1, 0] if abs(z[1]) < 0.9 else [1, 0, 0], z)); y = np.cross(z, x)
        self.stack.append((self.stack[-1][0] @ np.c_[x, y, z], self.stack[-1][0] @ np.array(at, float) + self.stack[-1][1]))
        self.lathe([(r, 0), (r, h*0.75), (r*0.82, h), (0, h)], look, sides, crease=10, wear=0.5)
        self.stack.pop()

    def weld(self, a, b, look, r=0.006):
        if not fine(): return
        a, b = np.array(a, float), np.array(b, float); n = max(2, int(np.linalg.norm(b - a) / 0.05))
        self.tube([a + (b-a)*i/n for i in range(n+1)], [r*(0.85 + 0.3*((i*7) % 3)/2) for i in range(n+1)], look, 5, caps=False)

    def mirrored(self):
        part = self
        class M:
            def __enter__(s): part.mirror = not part.mirror
            def __exit__(s, *a): part.mirror = not part.mirror
        return M()

    def both_sides(self, f):
        """Runs f for the right side as written, and again mirrored to the left."""
        f()
        with self.mirrored(): f()

    def arrays(self):
        P, N, C, S, T = (np.concatenate(x) for x in (self.P, self.N, self.C, self.S, self.T))
        return P, N, C, S, T


def circle(r, n=24, c=(0, 0), start=0.0): return [(c[0] + r*math.cos(start + 2*math.pi*i/n), c[1] + r*math.sin(start + 2*math.pi*i/n)) for i in range(n)]
def rect(x0, y0, x1, y1): return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
def rounded(x0, y0, x1, y1, r, n=3):
    o = []
    for cx, cy, a in ((x1-r, y1-r, 0), (x0+r, y1-r, 90), (x0+r, y0+r, 180), (x1-r, y0+r, 270)):
        for i in range(n+1): t = math.radians(a + 90*i/n); o.append((cx + r*math.cos(t), cy + r*math.sin(t)))
    return o
def arc(c, r, a0, a1, n): return [(c[0] + r*math.cos(math.radians(a0 + (a1-a0)*i/n)), c[1] + r*math.sin(math.radians(a0 + (a1-a0)*i/n))) for i in range(n+1)]


def dust(part, low, high, amount=0.6, rgb=(0.125, 0.108, 0.080)):
    """Road dust: thick at height `low`, none at `high`."""
    for P, C in zip(part.P, part.C):
        k = (np.clip((high - P[:, 1]) / (high - low), 0, 1) ** 1.5 * amount)[:, None]
        # The paint itself is only known in the game; about a tenth of the light comes back from it.
        a = C[:, 3:] * (1 - k); coat = lambda share: 1 - share * 0.9
        C[:, :3] = (C[:, :3] * coat(C[:, 3:]) * (1 - k) + np.array(rgb) * k) / coat(a); C[:, 3:] = a


def lit(part, amount):
    """The same lamp light all over."""
    for S in part.S: S[:, 2] = np.maximum(S[:, 2], amount)
    return part


def lamps(part, lights, floor=0.05):
    """Light from small lamps inside something: [(position, strength)]."""
    for P, N, S in zip(part.P, part.N, part.S):
        s = np.full(len(P), floor)
        for at, k in lights:
            d = np.array(at) - P; r2 = (d ** 2).sum(1) + 0.02
            s += k * np.clip((d * N[:, :3]).sum(1) / np.sqrt(r2), 0, 1) / r2 + k * 0.12 / (r2 + 0.3)
        S[:, 2] = np.clip(np.maximum(S[:, 2], s), 0, 1)

RETICLE, HOLOGRAM, EYEPIECE, BEAM = 13, 14, 15, 16   # only in models whose names end in "Glass": see shaders/glass.frag
