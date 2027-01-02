"""Flowing shapes, like the body of a car, told by how far any point is from their skin (negative inside).

Such shapes join, cut and round off exactly, and their slope is known everywhere, so the pictures
can show more than the triangles do. Points are (n, 3) arrays in metres.
"""
import numpy as np
from numba import njit, prange


# ---------------------------------------------------------------- joining and cutting

def both(a, b, r=0.0):
    """What is inside both, its edge rounded by r."""
    if np.ndim(r) == 0 and r <= 0: return np.maximum(a, b)
    return np.minimum(-r, np.maximum(a, b)) + np.hypot(np.maximum(r + a, 0), np.maximum(r + b, 0))


def either(a, b, r=0.0):
    """Joined, with a fillet of r."""
    if np.ndim(r) == 0 and r <= 0: return np.minimum(a, b)
    return np.maximum(r, np.minimum(a, b)) - np.hypot(np.maximum(r - a, 0), np.maximum(r - b, 0))


def without(a, b, r=0.0): return both(a, -b, r)


# ---------------------------------------------------------------- flat outlines

def curve(points, steps=10, closed=False, corners=()):
    """A smooth line through points (Catmull-Rom). `corners`: which of them stay sharp."""
    p = np.asarray(points, float)
    n = len(p)
    out = []
    for i in range(n if closed else n - 1):
        a, b = p[i], p[(i + 1) % n]
        before = p[i - 1] if closed or i else a
        after = p[(i + 2) % n] if closed or i + 2 < n else b
        d = np.linalg.norm(b - a)
        ta = np.zeros(2) if i in corners else (b - before) / max(np.linalg.norm(a - before) + d, 1e-9) * d
        tb = np.zeros(2) if (i + 1) % n in corners else (after - a) / max(np.linalg.norm(after - b) + d, 1e-9) * d
        if i in corners: ta = (b - a) * 0.9
        if (i + 1) % n in corners: tb = (b - a) * 0.9
        for k in range(steps):
            t = k / steps
            out.append(a * (2*t**3 - 3*t*t + 1) + ta * (t**3 - 2*t*t + t) + b * (3*t*t - 2*t**3) + tb * (t**3 - t*t))
    if not closed: out.append(p[-1])
    return np.array(out)


@njit(parallel=True, fastmath=True, cache=True)
def _outline(u, v, q):
    out = np.empty(u.shape[0], np.float32)
    n = q.shape[0]
    for k in prange(u.shape[0]):
        x, y, best, inside = u[k], v[k], 1e18, False
        j = n - 1
        for i in range(n):
            ax, ay, bx, by = q[j, 0], q[j, 1], q[i, 0], q[i, 1]
            ex, ey, wx, wy = bx - ax, by - ay, x - ax, y - ay
            t = (wx * ex + wy * ey) / (ex * ex + ey * ey + 1e-18)
            t = 0.0 if t < 0 else (1.0 if t > 1 else t)
            dx, dy = wx - ex * t, wy - ey * t
            d = dx * dx + dy * dy
            if d < best: best = d
            if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax: inside = not inside
            j = i
        out[k] = -np.sqrt(best) if inside else np.sqrt(best)
    return out


def outline(u, v, points):
    """Distance to a closed flat outline."""
    return _outline(np.asarray(u, np.float32), np.asarray(v, np.float32), np.asarray(points, np.float64))


@njit(parallel=True, fastmath=True, cache=True)
def _along(u, v, q, far):
    s, d = np.empty(u.shape[0], np.float32), np.empty(u.shape[0], np.float32)
    for k in prange(u.shape[0]):
        best = 1e18
        for i in range(q.shape[0] - 1):
            ex, ey, wx, wy = q[i + 1, 0] - q[i, 0], q[i + 1, 1] - q[i, 1], u[k] - q[i, 0], v[k] - q[i, 1]
            t = (wx * ex + wy * ey) / (ex * ex + ey * ey + 1e-18)
            t = 0.0 if t < 0 else (1.0 if t > 1 else t)
            dx, dy = wx - ex * t, wy - ey * t
            r = dx * dx + dy * dy
            if r < best: best = r; s[k] = far[i] + t * (far[i + 1] - far[i])
        d[k] = np.sqrt(best)
    return s, d


def along(u, v, points):
    """How far along an open line the nearest place on it is, and how far away it is."""
    q = np.asarray(points, np.float64)
    far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
    return _along(np.asarray(u, np.float32), np.asarray(v, np.float32), q, far)


# ---------------------------------------------------------------- solids

def box(p, centre, half, r=0.0):
    q = np.abs(p - np.asarray(centre, np.float32)) - (np.asarray(half, np.float32) - r)
    return np.linalg.norm(np.maximum(q, 0), axis=1) + np.minimum(q.max(1), 0) - r


def ball(p, centre, radii):
    q = (p - np.asarray(centre, np.float32)) / np.asarray(radii, np.float32)
    k0 = np.linalg.norm(q, axis=1)
    k1 = np.linalg.norm(q / np.asarray(radii, np.float32), axis=1)
    return np.where(k0 < 1e-6, -min(radii), k0 * (k0 - 1) / np.maximum(k1, 1e-9))


def rod(p, a, b, r, r2=None):
    """A round bar with round ends, thinner or thicker at b."""
    a, b = np.asarray(a, np.float32), np.asarray(b, np.float32)
    w, e = p - a, b - a
    t = np.clip(w @ e / (e @ e), 0, 1)
    return np.linalg.norm(w - t[:, None] * e, axis=1) - (r if r2 is None else r + (r2 - r) * t)


def smooth(x, lo, hi):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------- to triangles

def slope(f, p, e=0.0015):
    """Which way the skin faces."""
    p = np.asarray(p, np.float32)
    n = np.empty(p.shape, np.float32)
    for k in range(3):
        d = np.zeros(3, np.float32); d[k] = e
        n[:, k] = f(p + d) - f(p - d)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def onto(f, p, rounds=3, most=0.02, keep=None):
    """Moves points to the skin. `keep`: axes along which a point may not move, (n, 3) of bool."""
    p = np.asarray(p, np.float32).copy()
    for _ in range(rounds):
        n = slope(f, p)
        step = np.clip(f(p), -most, most)[:, None] * n
        if keep is not None: step = np.where(keep, 0, step)
        p -= step
    return p


def half_mesh(f, lo, hi, cell, e=0.0015):
    """Triangles of the right half of a mirrored shape: (corners, triangles), cut off exactly at x = 0."""
    from skimage.measure import marching_cubes
    n = [int(np.ceil((hi[k] - lo[k]) / cell)) + 1 for k in range(3)]
    axes = [np.float32(lo[k] + cell * np.arange(n[k])) for k in range(3)]
    d = np.empty(n, np.float32)
    yz = np.stack(np.meshgrid(axes[1], axes[2], indexing='ij'), -1).reshape(-1, 2)
    step = max(1, 1500000 // len(yz))
    for i in range(0, n[0], step):
        x = axes[0][i:i + step]
        q = np.empty((len(x) * len(yz), 3), np.float32)
        q[:, 0] = np.repeat(x, len(yz)); q[:, 1:] = np.tile(yz, (len(x), 1))
        d[i:i + step] = f(q).reshape(len(x), n[1], n[2])
    v, t, _, _ = marching_cubes(d, 0.0, spacing=(cell,) * 3)
    v = (v + np.asarray(lo)).astype(np.float32)
    middle = np.abs(v[:, 0]) < 1e-5
    keep = np.zeros(v.shape, bool); keep[middle, 0] = True
    v = onto(f, v, 2, cell * 0.5, keep)
    v[middle, 0] = 0
    v, t = weld(v, t)
    return v, face_out(f, v, t)


def weld(v, t, grid=1e-5):
    _, first, back = np.unique(np.round(v / grid).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    t = back.reshape(-1)[t]
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    return v[first], t


def face_out(f, v, t):
    """Turns the triangles so that they face away from the inside."""
    n = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    k = np.argsort(-np.linalg.norm(n, axis=1))[:4000]
    s = slope(f, v[t[k]].mean(1))
    return t[:, ::-1] if (s * n[k]).sum() < 0 else t


def split_long(f, v, t, most, rounds=6, keep_x0=True):
    """Halves edges that are longer than `most`, so that the metal has corners enough to crumple."""
    for _ in range(rounds):
        e = np.sort(np.vstack([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), axis=1)
        u, back = np.unique(e, axis=0, return_inverse=True)
        back = back.reshape(3, -1).T            # for each triangle: its edges 01, 12, 20
        far = np.linalg.norm(v[u[:, 0]] - v[u[:, 1]], axis=1)
        cut = far > most
        if not cut.any(): break
        # Only the longest edge of each triangle may be cut in one round, and only if both neighbours agree or it is far too long.
        longest = back[np.arange(len(t)), far[back].argmax(1)]
        votes = np.bincount(longest, minlength=len(u)); has = np.bincount(back.reshape(-1), minlength=len(u))
        cut &= votes > 0
        new = np.full(len(u), -1); ids = np.nonzero(cut)[0]
        new[ids] = len(v) + np.arange(len(ids))
        mid = (v[u[ids, 0]] + v[u[ids, 1]]) / 2
        keep = np.zeros(mid.shape, bool)
        on = np.abs(mid[:, 0]) < 1e-5
        if keep_x0: keep[on, 0] = True
        mid = onto(f, mid, 2, 0.02, keep)
        v = np.vstack([v, mid])
        m = new[back]
        out = []
        for a in range(8):
            pick = ((m[:, 0] >= 0) * 1 + (m[:, 1] >= 0) * 2 + (m[:, 2] >= 0) * 4) == a
            if not pick.any(): continue
            T, M = t[pick], m[pick]
            A, B, C, ab, bc, ca = T[:, 0], T[:, 1], T[:, 2], M[:, 0], M[:, 1], M[:, 2]
            add = lambda *c: out.append(np.stack(c, 1))
            if a == 0: add(A, B, C)
            elif a == 1: add(A, ab, C); add(ab, B, C)
            elif a == 2: add(A, B, bc); add(A, bc, C)
            elif a == 4: add(A, B, ca); add(ca, B, C)
            elif a == 3: add(ab, B, bc); add(A, ab, bc); add(A, bc, C)
            elif a == 6: add(bc, C, ca); add(A, B, bc); add(A, bc, ca)
            elif a == 5: add(A, ab, ca); add(ab, B, C); add(ab, C, ca)
            else: add(A, ab, ca); add(ab, B, bc); add(bc, C, ca); add(ab, bc, ca)
        t = np.vstack(out)
    return v, t
