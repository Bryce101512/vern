"""Trees and bushes, from Poly Haven's photographed plants (CC0).

Theirs have millions of triangles. Here the trunk and the thicker branches are
simplified, and the leaves become a few hundred cards: pictures of clusters taken
from the plant itself (cards.cpp), placed where its clusters are.
"""
import glob, os, struct, subprocess, tempfile
import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

import mesh, paint, read_gltf, vtex
from mesh import Soup, soup
from paint import Pictures, load

GET = os.environ.get('GEAR_SOURCES', '/home/claude/cc0/get') + '/ph/'


def triangles(m, pic):
    i = m['tri'].reshape(-1)
    t = np.hstack([m['pos'][i], m['nor'][i], m['uv'][i]]).astype('<f4').reshape(-1, 24)
    return np.hstack([t, np.full((len(t), 1), pic, '<f4')]).astype('<f4')


def shoot(tris, pictures, cells, size, finer=4):
    with tempfile.TemporaryDirectory() as d:
        with open(d + '/in', 'wb') as f:
            f.write(struct.pack('<5i', len(cells), size, finer, len(pictures), len(tris)))
            for p in pictures:
                p = p.convert('RGBA')
                f.write(struct.pack('<2i', *p.size)); f.write(p.tobytes())
            f.write(tris.tobytes()); f.write(np.asarray(cells, '<f4').tobytes())
        subprocess.run([mesh.BIN + '/cards', d + '/in', d + '/out'], check=True)
        return np.fromfile(d + '/out', '<f4').reshape(len(cells), size, size, 8)


def cluster(points, k, rng, rounds=14):
    c = points[rng.choice(len(points), k, replace=False)].copy()
    for _ in range(rounds):
        who = np.argmin(((points[:, None] - c[None]) ** 2).sum(2), 1) if len(points) * k < 4e7 else nearest(points, c)
        for j in range(k):
            m = who == j
            if m.any(): c[j] = points[m].mean(0)
    return c, who


def nearest(points, c):
    from scipy.spatial import cKDTree
    return cKDTree(c).query(points)[1]


def unit(v): return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def plant(name, get, height, counts=(420, 170, 56), wood=(2600, 900, 160), trunk='trunk', branches='branches', leaves='leaves', part=None, seed=1, spread=1.0, bark_at=(0.5, 0.5), green=(1, 1, 1), ragged=0.0, size=1024):
    """Returns (wood pictures, leaf pictures, wood versions, leaf versions)."""
    rng = np.random.default_rng(seed)
    path = glob.glob(GET + name + '/*.gltf')[0]
    parts, image, j = read_gltf.load(path)
    if part: parts = [m for m in parts if m['name'].startswith(part)]
    pick = lambda what: [m for m in parts if what and m['mat'].get('name', '').endswith(what)]
    tr, br, lv = pick(trunk), pick(branches), [m for w in leaves.split('|') for m in pick(w)]
    lo = min(m['pos'][:, 1].min() for m in tr)
    hi = max(m['pos'][:, 1].max() for m in lv)
    foot = np.concatenate([m['pos'][m['pos'][:, 1] < lo + (hi - lo) * 0.03] for m in tr]).mean(0)
    k = height / (hi - lo)
    for m in parts:
        m['pos'] = (m['pos'] - [foot[0], lo, foot[2]]) * k
    picture = lambda m, what: image(m['mat']['pbrMetallicRoughness']['baseColorTexture']) if what == 'diff' else None
    pics, tris = [], []
    for m in lv + br:
        p = m['mat'].get('pbrMetallicRoughness', {}).get('baseColorTexture') or m['mat'].get('extensions', {}).get('KHR_materials_pbrSpecularGlossiness', {}).get('diffuseTexture')
        im = Image.open(image(p)).convert('RGB') if p else Image.new('RGB', (4, 4), (70, 60, 48))
        a = np.asarray(im)
        bright = a.max(2)
        if (bright < 6).mean() > 0.10:  # a picture of leaves on black
            a = np.dstack([a, np.where(ndimage.binary_erosion(bright > 14, iterations=1), 255, 0).astype(np.uint8)])
            im = Image.fromarray(a)
        pics.append(im)
        tris.append(triangles(m, len(pics) - 1))
    all_ = np.vstack(tris)
    lt = np.vstack(tris[:len(lv)])
    mid = lt[:, :24].reshape(-1, 3, 8)[:, :, :3].mean(1)
    some = mid[rng.choice(len(mid), min(len(mid), 60000), replace=False)]
    centre = some.mean(0)
    radii = np.maximum(np.quantile(np.abs(some - centre), 0.95, axis=0), 0.2)

    # Three sizes of cluster, each with pictures of its own.
    cells, owner, cards, px = [], [], [], size // 4
    shots = (8, 4, 4)
    from scipy.spatial import cKDTree
    tree = cKDTree(mid)
    for lod, n in enumerate(counts):
        c, who = cluster(some, n, rng)
        reach = np.array([np.quantile(np.linalg.norm(some[who == j] - c[j], axis=1), 0.9) if (who == j).sum() > 4 else 0 for j in range(n)])
        ok = reach > 0
        c, reach = c[ok], np.clip(reach[ok], np.median(reach[ok]) * 0.6, np.median(reach[ok]) * 1.7)
        out = unit((c - centre) / radii)
        fill = np.array([len(x) for x in tree.query_ball_point(c, reach)])
        good = np.argsort(-fill * (1 - np.abs(reach / np.median(reach) - 1)))[:max(shots[lod] * 3, 12)]
        take = rng.permutation(good)[:shots[lod]]
        first = len(cells)
        for t in take:
            z = unit(out[t] * [1, 0.35, 1] + [0, 0.12, 0])
            r = unit(np.cross([0, 1, 0], z)); u = np.cross(z, r)
            cells.append(np.concatenate([c[t], r, u, [reach[t] * 1.30, reach[t] * 1.6]]))
            owner.append((t, c, reach[t]))
        cards.append((c, reach, out, first, shots[lod]))
    wood_mid = np.vstack(tris[len(lv):])[:, :24].reshape(-1, 3, 8)[:, :, :3].mean(1) if br else np.zeros((0, 3))
    shots_taken = []
    for n in range(len(cells)):  # only leaves that are nearer to this cluster than to any other, so that its outline is theirs
        t, c, r = owner[n]
        near = np.nonzero(((mid - cells[n][:3]) ** 2).sum(1) < (cells[n][9] * 1.3) ** 2)[0]
        mine = near[nearest(mid[near], c) == t]
        sticks = np.nonzero(((wood_mid - cells[n][:3]) ** 2).sum(1) < (cells[n][9] * 0.72) ** 2)[0] + len(lt)
        shots_taken.append(shoot(np.vstack([all_[mine], all_[sticks]]), pics, [cells[n]], px)[0])
    a = np.array(shots_taken)
    p = Pictures(size)
    p.cutout = True
    p.alpha[:] = 0
    for n in range(len(cells)):
        x, y = (n % 4) * px, (n // 4) * px
        s = a[n]
        there = s[..., 3] > 0.02
        depth = np.where(there, s[..., 7], s[..., 7][there].min() if there.any() else 0)
        w = ndimage.gaussian_filter(there.astype(np.float32), 5) + 1e-3
        sunk = ndimage.gaussian_filter(depth * there, 5) / w - depth
        dark = np.clip(1.06 - np.clip(sunk / (cells[n][9] * 0.35), 0, 1) * 0.55, 0, 1)
        i = ndimage.distance_transform_edt(~there, return_distances=False, return_indices=True)
        p.color[y:y + px, x:x + px] = (s[..., :3] * dark[..., None])[i[0], i[1]] * np.asarray(green)
        nn = s[..., 4:7] * [0.75, 0.75, 1] + [0, 0, 0.25]
        p.normal[y:y + px, x:x + px] = unit(nn)[i[0], i[1]]
        cover = s[..., 3].copy()
        if ragged > 0:  # small leaves seen as one mass: tear the outline, more toward the edge
            g = np.random.default_rng(seed * 100 + n)
            torn = sum(w_ * ndimage.gaussian_filter(g.normal(0, 1, (px, px)), q_) * q_ for w_, q_ in ((1.0, 1.6), (1.0, 3.6), (0.8, 8.0)))
            torn = (torn - torn.mean()) / torn.std()
            inside = ndimage.distance_transform_edt(there) / (px * 0.16)
            cover *= np.clip((torn * 0.55 + np.clip(inside, 0, 1.3) * 2.2 - 0.55 * ragged) * 2.0, 0, 1)
        cover[:3] = cover[-3:] = 0; cover[:, :3] = cover[:, -3:] = 0
        p.alpha[y:y + px, x:x + px] = np.clip(cover * 1.25, 0, 1)
        p.ao[y:y + px, x:x + px] = dark[i[0], i[1]]
    p.rough[:] = 0.62
    versions = []
    for lod, (c, reach, out, first, shots_) in enumerate(cards):
        v, idx = [], []
        for n in range(len(c)):
            for twin in range(2 if lod < 2 else 1):
                turn = rng.normal(0, 0.55) + twin * 1.5
                z = unit(out[n] * [1, 0.5, 1] + rng.normal(0, 0.22, 3) + [0, 0.18, 0])
                flat = np.array([z[0] * np.cos(turn) + z[2] * np.sin(turn), z[1], z[2] * np.cos(turn) - z[0] * np.sin(turn)])
                z = unit(flat)
                r = unit(np.cross([0, 1, 0], z)) if abs(z[1]) < 0.97 else np.array([1.0, 0, 0])
                u = np.cross(z, r)
                lean = rng.normal(0, 0.28)
                r, u = r * np.cos(lean) + u * np.sin(lean), u * np.cos(lean) - r * np.sin(lean)
                h = reach[n] * 1.30 * spread * (1.0 if lod < 2 else 1.12)
                cell = first + rng.integers(shots_)
                flip = rng.random() < 0.5
                x0, y0 = (cell % 4) / 4, (cell // 4) / 4
                base = len(v)
                for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    at = c[n] + (r * sx + u * sy) * h
                    nor = unit(unit((at - centre) / radii) * 0.72 + z * 0.35 + [0, 0.12, 0])
                    tu = -sx if flip else sx
                    t = unit(r - nor * (r @ nor)) * (-1 if flip else 1)
                    v.append([*at, *nor, x0 + (tu * 0.5 + 0.5) / 4, 1 - (y0 + (0.5 - sy * 0.5) / 4), *t, -1 if flip else 1, 0])
                idx += [base, base + 1, base + 2, base, base + 2, base + 3]
        versions.append((np.array(v, np.float32), np.array(idx, np.uint32)))

    # The wood. Thin branches are in the pictures already: only thick ones stay.
    q = Pictures(size)
    base = tr[0]['mat']
    tex = lambda ref: image(ref)
    q.color = load(tex(base['pbrMetallicRoughness']['baseColorTexture']), size)
    arm = load(tex(base['pbrMetallicRoughness']['metallicRoughnessTexture']), size, True)
    q.ao, q.rough, q.metal = arm[..., 0], np.clip(arm[..., 1], 0.5, 1), arm[..., 2] * 0
    if 'normalTexture' in base: q.normal = load(tex(base['normalTexture']), size, True) * 2 - 1
    woods = []
    pieces = []
    for m in tr + br:
        v = np.unique(np.round(m['pos'] / (height * 1e-5)).astype(np.int64), axis=0, return_inverse=True)[1].reshape(-1)
        t = v[m['tri']]
        g = coo_matrix((np.ones(len(t) * 2), (np.r_[t[:, 0], t[:, 1]], np.r_[t[:, 1], t[:, 2]])), shape=(v.max() + 1,) * 2)
        l = connected_components(g, directed=False)[1][t[:, 0]]
        area = np.linalg.norm(np.cross(m['pos'][m['tri'][:, 1]] - m['pos'][m['tri'][:, 0]], m['pos'][m['tri'][:, 2]] - m['pos'][m['tri'][:, 0]]), axis=1)
        total = np.bincount(l, area)
        foot_ = np.isin(np.arange(len(total)), l[m['pos'][m['tri'][:, 0], 1] < height * 0.05])
        pieces.append((m, l, np.where(foot_, total.max() * 10, total), total.max()))  # never lose what stands on the ground
    wave = lambda x: np.abs((x % 2) - 1)
    for count, most, error in zip(wood, (40, 14, 5), (0.004, 0.010, 0.014)):
        w = None
        for at, (m, l, total, largest) in enumerate(pieces):
            keep = np.isin(l, np.argsort(-total)[:most]) & (total[l] > largest * 0.03)
            s = soup(dict(m, tri=m['tri'][keep]))
            if at >= len(tr): s.uv = np.stack([bark_at[0] + 0.10 * wave(s.pos[:, 0] * 1.3 + s.pos[:, 2] * 1.3), bark_at[1] + 0.16 * wave(s.pos[:, 1] * 0.9)], 1)
            w = s if w is None else w + s
        woods += mesh.versions(w, [(min(0.999, count * 3 / len(w.pos)), height * error)], 0.12, False)
    return q, p, woods, versions
