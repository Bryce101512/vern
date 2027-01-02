"""From a flowing shape (solid.py, cars.py) to what the game draws: triangles in several versions, laid out on a picture, and the picture itself."""
import numpy as np
from numba import njit, prange
from scipy import ndimage

import mesh, solid
from mesh import Soup
from paint import Pictures

WAYS = np.array([[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]], np.float32)


def cut(f, v, t, label, where, mirrored=True):
    """Cuts triangles whose corners carry different labels along where(a, b, labels of a, labels of b) -> share of the way from a to b.
    Returns corners, triangles, a label for each triangle, which labels are a guess, and the triangle each came from."""
    e = np.sort(np.vstack([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), axis=1)
    u, back = np.unique(e, axis=0, return_inverse=True)
    back = back.reshape(3, -1).T
    la, lb = label[u[:, 0]], label[u[:, 1]]
    ids = np.nonzero(la != lb)[0]
    new = np.full(len(u), -1)
    new[ids] = len(v) + np.arange(len(ids))
    a, b = v[u[ids, 0]], v[u[ids, 1]]
    share = np.clip(where(u[ids, 0], u[ids, 1]), 0.02, 0.98)[:, None]
    mid = a + (b - a) * share
    keep = np.zeros(mid.shape, bool)
    if mirrored: keep[(np.abs(a[:, 0]) < 1e-5) & (np.abs(b[:, 0]) < 1e-5), 0] = True
    mid = solid.onto(f, mid, 1, 0.01, keep)
    w = np.vstack([v, mid])
    m = new[back]
    out, source = [], []
    corner = np.r_[label, np.full(len(ids), -1)]
    for k in range(8):
        pick = ((m[:, 0] >= 0) * 1 + (m[:, 1] >= 0) * 2 + (m[:, 2] >= 0) * 4) == k
        if not pick.any(): continue
        A, B, C, ab, bc, ca = (*t[pick].T, *m[pick].T)
        from_ = np.nonzero(pick)[0]
        add = lambda *c: (out.append(np.stack(c, 1)), source.append(from_))
        if k == 0: add(A, B, C)
        elif k == 1: add(A, ab, C); add(ab, B, C)
        elif k == 2: add(A, B, bc); add(A, bc, C)
        elif k == 4: add(A, B, ca); add(ca, B, C)
        elif k == 3: add(ab, B, bc); add(A, ab, bc); add(A, bc, C)
        elif k == 6: add(bc, C, ca); add(A, B, bc); add(A, bc, ca)
        elif k == 5: add(A, ab, ca); add(ab, B, C); add(ab, C, ca)
        else: add(A, ab, ca); add(ab, B, bc); add(bc, C, ca); add(ab, bc, ca)
    t2 = np.vstack(out)
    lab = corner[t2].max(1)
    return w, t2, lab, lab < 0, np.concatenate(source)


def neighbours(t, n):
    e = np.sort(np.vstack([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), axis=1)
    key = e[:, 0].astype(np.int64) * n + e[:, 1]
    order = np.argsort(key, kind='stable')
    k, who = key[order], order % len(t)
    same = np.nonzero(k[1:] == k[:-1])[0]
    return who[same], who[same + 1]


def pieces(t, n, label):
    """Numbers the connected pieces that carry one label."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    a, b = neighbours(t, n)
    ok = label[a] == label[b]
    g = coo_matrix((np.ones(ok.sum()), (a[ok], b[ok])), (len(t), len(t)))
    return connected_components(g, directed=False)[1]


@njit(cache=True)
def _raster(uv, pos, chart, size, margin, place, who, far):
    for i in range(uv.shape[0]):
        x0, y0, x1, y1, x2, y2 = uv[i, 0, 0] * size, (1 - uv[i, 0, 1]) * size, uv[i, 1, 0] * size, (1 - uv[i, 1, 1]) * size, uv[i, 2, 0] * size, (1 - uv[i, 2, 1]) * size
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-9: continue
        lx, hx = max(0, int(min(x0, x1, x2) - margin)), min(size - 1, int(max(x0, x1, x2) + margin))
        ly, hy = max(0, int(min(y0, y1, y2) - margin)), min(size - 1, int(max(y0, y1, y2) + margin))
        for y in range(ly, hy + 1):
            for x in range(lx, hx + 1):
                px, py = x + 0.5, y + 0.5
                a = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area
                b = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area
                c = 1 - a - b
                # How far outside, in texels.
                d = 0.0
                if a < 0 or b < 0 or c < 0:
                    d = 1e9
                    for k in range(3):
                        ax, ay, bx, by = (x0, y0, x1, y1) if k == 0 else ((x1, y1, x2, y2) if k == 1 else (x2, y2, x0, y0))
                        ex, ey = bx - ax, by - ay
                        s = ((px - ax) * ex + (py - ay) * ey) / (ex * ex + ey * ey + 1e-12)
                        s = 0.0 if s < 0 else (1.0 if s > 1 else s)
                        d = min(d, ((px - ax - ex * s) ** 2 + (py - ay - ey * s) ** 2) ** 0.5)
                    if d > margin: continue
                if d < far[y, x]:
                    far[y, x] = d; who[y, x] = chart[i]
                    for k in range(3): place[y, x, k] = pos[i, 0, k] * a + pos[i, 1, k] * b + pos[i, 2, k] * c


def lay_out(f, v, t, size, weight=None, soft=0.05, lean=1.12, margin=6, extra=(), mirrored=True):
    """Cuts the skin into pieces that face one way each, and lays them on a square, with room for the `extra` rectangles (width, height in metres).
    Returns the cut mesh, each triangle's piece, the picture coordinates, and for each piece which way it faces and where it lies."""
    s = solid.slope(f, v, soft) @ WAYS.T
    s[:, :2] *= lean
    label = s.argmax(1)

    def where(a, b):
        i = np.arange(len(a)); la, lb = label[a], label[b]
        ga, gb = s[a, la] - s[a, lb], s[b, la] - s[b, lb]
        return ga / np.maximum(ga - gb, 1e-9)
    v, t, lab, lost, _ = cut(f, v, t, label, where, mirrored)
    if lost.any(): lab[lost] = (solid.slope(f, v[t[lost]].mean(1), soft) @ WAYS.T).argmax(1)
    area = np.linalg.norm(np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]]), axis=1) / 2
    for _ in range(4):  # crumbs join whoever is round them
        piece = pieces(t, len(v), lab)
        big = np.bincount(piece, area)
        small = big[piece] < 0.0016
        if not small.any(): break
        a, b = neighbours(t, len(v))
        votes = np.zeros((piece.max() + 1, 6))
        for p, q in ((a, b), (b, a)):
            k = small[p] & ~small[q]
            np.add.at(votes, (piece[p[k]], lab[q[k]]), 1)
        has = votes.sum(1) > 0
        k = small & has[piece]
        if not k.any(): break
        lab[k] = votes.argmax(1)[piece[k]]
    piece = pieces(t, len(v), lab)
    count = piece.max() + 1
    face = WAYS[np.array([lab[piece == k][0] for k in range(count)])]
    right = np.zeros_like(face); upward = np.zeros_like(face)
    for k in range(count):
        u = np.array([0, 0, 1.0]) if abs(face[k, 2]) < 0.5 else np.array([1.0, 0, 0])
        right[k], upward[k] = u, np.cross(face[k], u)
    q = np.stack([(v[t] * right[piece][:, None]).sum(2), (v[t] * upward[piece][:, None]).sum(2)], 2)
    middle = np.stack([ndimage.mean(v[t].mean(1)[:, k], piece, np.arange(count)) for k in range(3)], 1)
    w = np.ones(count) if weight is None else weight(face, middle)
    lo = np.stack([ndimage.minimum(q[..., k].min(1), piece, np.arange(count)) for k in range(2)], 1)
    hi = np.stack([ndimage.maximum(q[..., k].max(1), piece, np.arange(count)) for k in range(2)], 1)
    sizes = (hi - lo) * w[:, None]
    spare = np.array(extra, float).reshape(-1, 2)
    where_, scale = mesh.pack_boxes(np.vstack([sizes, spare]), size, margin)
    free, where_ = [(*c, *(d * scale)) for c, d in zip(where_[count:], spare)], where_[:count]
    uv = (q - lo[piece][:, None]) * (w[piece] * scale)[:, None, None] + where_[piece][:, None]
    texel = 1 / (scale * size)
    print('    %d pieces, %.2f mm to a texel' % (count, 1000 * texel))
    return v, t, piece, uv, dict(face=face, right=right, up=upward, texel=texel / w, lo=lo, scale=w * scale, at=where_, free=free, mirrored=mirrored)


def bake(shape, v, t, piece, uv, how, size, dirt=0.25, others=None, seed=5):
    """Paints the picture. Its alpha says how much of the car's paint shows, its colour what shows besides."""
    place, who, far = np.zeros((size, size, 3), np.float32), np.full((size, size), -1), np.full((size, size), 1e9, np.float32)
    _raster(uv.astype(np.float64), v[t].astype(np.float64), piece, size, 5.0, place, who, far)
    k = who >= 0
    p = place[k]
    w = who[k]
    m = how['face'][w]
    for _ in range(3):  # exactly onto the skin, straight down through the picture
        d = shape(p)
        g = (solid.slope(shape, p, 0.002) * m).sum(1)
        p = p - m * np.clip(d / np.where(np.abs(g) > 0.35, g, np.sign(g + 1e-6) * 0.35), -0.02, 0.02)[:, None]
    texel = how['texel'][w].astype(np.float32)
    fine = solid.slope(shape, p, float(np.median(texel)) * 0.9)
    got = shape.paint(p, fine, float(np.median(texel)) * 1.5)
    # The corners of the triangles know only this much of it:
    n = solid.slope(shape, p, 0.006)
    if getattr(shape, 'half', True): n[np.abs(p[:, 0]) < 1e-4, 0] = 0
    r, u = how['right'][w], how['up'][w]
    a = (m * n).sum(1, keepdims=True)
    tangent = r - m * (r * n).sum(1, keepdims=True) / np.where(np.abs(a) > 0.1, a, 0.1)
    tangent -= n * (tangent * n).sum(1, keepdims=True)
    tangent /= np.maximum(np.linalg.norm(tangent, axis=1, keepdims=True), 1e-9)
    side = np.cross(n, tangent)
    out = Pictures(size)
    fill = lambda a, c=0.0: _spread(a, k, size)
    high = np.zeros((size, size), np.float32); high[k] = got['high'] / texel
    dx, dy = (np.roll(high, -1, 1) - np.roll(high, 1, 1)) * 0.5, (np.roll(high, -1, 0) - np.roll(high, 1, 0)) * 0.5
    edge = ndimage.binary_erosion(k, iterations=2)
    dx, dy = np.where(edge, dx, 0)[k], np.where(edge, dy, 0)[k]
    slope = np.stack([(fine * tangent).sum(1) - dx, (fine * side).sum(1) + dy, np.maximum((fine * n).sum(1), 0.05)], 1)
    slope /= np.linalg.norm(slope, axis=1, keepdims=True)
    # How much of the sky gets there.
    open_ = np.ones(len(p), np.float32)
    for reach, strong in ((0.015, 0.30), (0.05, 0.35), (0.14, 0.40), (0.32, 0.35)):
        free = np.minimum(shape(p + n * reach), others(p + n * reach)) if others else shape(p + n * reach)
        open_ *= 1 - strong * np.clip(1 - free / reach, 0, 1)
    rng = np.random.default_rng(seed)
    smear = ndimage.gaussian_filter(rng.normal(0, 1, (size // 8,) * 2), 1.5, mode='wrap'); smear = ndimage.zoom(smear / smear.std(), 8, order=1)[k].astype(np.float32)
    grain = rng.normal(0, 1, len(p)).astype(np.float32)
    color, rough, tint = got['color'], got['rough'], got['tint']
    dust = dirt * (0.35 * solid.smooth(-p[:, 1], -0.55, -0.15) + 0.35 * (1 - open_)) * (1 + 0.35 * smear)
    dust = np.clip(dust, 0, 1)[:, None]
    brown = np.array([0.20, 0.175, 0.145], np.float32)
    color = color * (1 - dust) + np.where(tint[:, None] > 0.5, color * 0.72, brown * 0.35) * dust
    rough = rough + (0.75 - rough) * dust[:, 0] + 0.012 * smear + 0.006 * grain
    out.color, out.alpha, out.rough, out.metal = fill(color * (1 - tint[:, None])), fill(tint * color.mean(1)), fill(np.clip(rough, 0.04, 1)), fill(got['metal'] * (1 - dust[:, 0]))
    out.ao, out.normal = fill(np.clip(open_, 0.05, 1)), fill(slope)
    out.cutout = False
    how['who'], how['place'] = who, place
    return out


def _spread(a, there, size):
    """Fills the gaps between the pieces with the nearest colour."""
    full = np.zeros((size, size) + a.shape[1:], np.float32)
    full[there] = a
    i = ndimage.distance_transform_edt(~there, return_distances=False, return_indices=True)
    return full[i[0], i[1]]


def corners(shape, v, t, uv, part, mirrored=True):
    """Loose corners, with normals from the shape itself."""
    n = solid.slope(shape, v, 0.006)
    if mirrored:
        middle = np.abs(v[:, 0]) < 1e-5
        n[middle, 0] = 0
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    i = t.reshape(-1)
    return Soup(v[i], n[i], uv.reshape(-1, 2), np.repeat(part, 3))


def both_halves(lod):
    """The right half and its mirror image, as build.py wants them: (corners (n, 13), indices)."""
    v, i = lod
    o = v.copy()
    o[:, [0, 3, 8]] *= -1          # place, normal, tangent
    o[:, 11] *= -1                 # and the picture is mirrored
    j = np.asarray(i).reshape(-1, 3)[:, ::-1].reshape(-1) + len(v)
    return np.vstack([v, o]), np.concatenate([i, j])


def on_picture(how, piece, p):
    """Where places lie on the picture, if they belong to these pieces. p: (n, 3, 3)."""
    q = np.stack([(p * how['right'][piece][:, None]).sum(2), (p * how['up'][piece][:, None]).sum(2)], 2)
    return (q - how['lo'][piece][:, None]) * how['scale'][piece][:, None, None] + how['at'][piece][:, None]


def choose_piece(how, p):
    """For triangles that know nothing of the layout (n, 3, 3): the piece of the picture that shows the same place, facing the same way."""
    size = len(how['who'])
    c = p.mean(1)
    n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    best, score = np.zeros(len(p), int), np.full(len(p), -1e9)
    for k in range(len(how['face'])):
        uv = on_picture(how, np.full(len(p), k), c[:, None])[:, 0]
        x, y = np.floor(uv[:, 0] * size).astype(int), np.floor((1 - uv[:, 1]) * size).astype(int)
        ok = (x >= 0) & (y >= 0) & (x < size) & (y < size)
        X, Y = x.clip(0, size - 1), y.clip(0, size - 1)
        ok &= how['who'][Y, X] == k
        away = np.linalg.norm(how['place'][Y, X] - c, axis=1)
        s = n @ how['face'][k] + np.where(ok & (away < 0.12), 1.0 - 4 * away, -3.0 - np.minimum(np.abs(uv - how['at'][k] - 0.05).sum(1), 1))
        better = s > score
        best[better], score[better] = k, s[better]
    return best


def coarse(shape, v, t, how, count, error, region=None):
    """A simpler version that does not care where the pieces of the picture meet: for further away."""
    s = corners(shape, v, t, np.zeros((len(t), 3, 2)), np.zeros(len(t)), how['mirrored'])
    c, i = mesh.versions(s, [(min(0.999, count / len(t)), error)], 0.5, False)[0]
    p = c[np.asarray(i).reshape(-1, 3), :3].astype(float)
    piece = choose_piece(how, p)
    part = region(p.reshape(-1, 3).reshape(-1, 3, 3).mean(1)) if region else np.zeros(len(p), int)
    w = p.reshape(-1, 3)
    n = solid.slope(shape, w, 0.006)
    if how['mirrored']: n[np.abs(w[:, 0]) < 1e-5, 0] = 0
    return Soup(w, n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9), on_picture(how, piece, p).reshape(-1, 2), np.repeat(part, 3))


def finer(shape, lod, most, rounds=5):
    """Halves the long edges, so that there is enough metal to crumple."""
    v, i = lod
    c = v[np.asarray(i).reshape(-1, 3)].astype(np.float64)
    for _ in range(rounds):
        flat = np.round(c[..., :3].reshape(-1, 3) * 1e5).astype(np.int64)
        _, ids = np.unique(flat, axis=0, return_inverse=True)
        ids = ids.reshape(-1, 3)
        e = np.sort(np.stack([ids[:, [0, 1]], ids[:, [1, 2]], ids[:, [2, 0]]], 1), axis=2).reshape(-1, 2)
        u, back = np.unique(e, axis=0, return_inverse=True)
        back = back.reshape(-1, 3)
        ends = np.stack([c[:, [0, 1, 2], :3], c[:, [1, 2, 0], :3]], 2)
        far = np.linalg.norm(ends[:, :, 0] - ends[:, :, 1], axis=2)
        votes = np.bincount(back[np.arange(len(c)), far.argmax(1)], minlength=len(u))
        cut_ = (far > most) & (votes[back] > 0)
        if not cut_.any(): break
        middle = (c[:, [0, 1, 2]] + c[:, [1, 2, 0]]) / 2
        flat = middle[cut_][:, :3].astype(np.float32)
        keep = np.zeros(flat.shape, bool); keep[np.abs(flat[:, 0]) < 1e-5, 0] = True
        key = back[cut_]
        first = np.zeros(len(u), int); first[key[::-1]] = np.arange(len(key))[::-1]
        pulled = solid.onto(shape, flat, 2, 0.02, keep)[first[key]]
        nor = solid.slope(shape, pulled, 0.006); nor[np.abs(pulled[:, 0]) < 1e-5, 0] = 0
        new = middle[cut_]; new[:, :3] = pulled; new[:, 3:6] = nor / np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-9)
        middle[cut_] = new
        code = cut_ @ np.array([1, 2, 4])
        out = []
        for k in range(8):
            g = code == k
            if not g.any(): continue
            A, B, C = c[g, 0], c[g, 1], c[g, 2]; ab, bc, ca = middle[g, 0], middle[g, 1], middle[g, 2]
            add = lambda *q: out.append(np.stack(q, 1))
            if k == 0: add(A, B, C)
            elif k == 1: add(A, ab, C); add(ab, B, C)
            elif k == 2: add(A, B, bc); add(A, bc, C)
            elif k == 4: add(A, B, ca); add(ca, B, C)
            elif k == 3: add(ab, B, bc); add(A, ab, bc); add(A, bc, C)
            elif k == 6: add(bc, C, ca); add(A, B, bc); add(A, bc, ca)
            elif k == 5: add(A, ab, ca); add(ab, B, C); add(ab, C, ca)
            else: add(A, ab, ca); add(ab, B, bc); add(bc, C, ca); add(ab, bc, ca)
        c = np.vstack(out)
    w = c.reshape(-1, c.shape[2])
    return Soup(w[:, :3], w[:, 3:6], w[:, 6:8], w[:, 12])


def split_regions(f, v, t, regions):
    """Cuts the mesh along the borders of regions: regions(p) -> (n, k) distances, negative inside; the first that holds a place has it.
    Returns corners, triangles, the region of each triangle (0: none of them), and the triangle each came from."""
    d = regions(v)
    label = np.where((d < 0).any(1), (d < 0).argmax(1) + 1, 0)

    def where(a, b):
        la, lb = label[a], label[b]
        k = np.where(la == 0, lb, np.where(lb == 0, la, np.minimum(la, lb))) - 1
        ga, gb = d[a, k], d[b, k]
        return ga / np.where(np.abs(ga - gb) > 1e-9, ga - gb, 1)
    v, t, lab, lost, source = cut(f, v, t, label, where)
    if lost.any():
        q = regions(v[t[lost]].mean(1)); lab[lost] = np.where((q < 0).any(1), (q < 0).argmax(1) + 1, 0)
    return v, t, lab, source
