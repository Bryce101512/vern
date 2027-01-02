"""The soldier of tools/models/person.py, with his clothes painted in real cloth: creases, weave, webbing,
and the camouflage of each side. Two pictures, one mesh. Returns what build.py needs, and writes render/soldier.bin."""
import importlib, os, struct, sys
import numpy as np
from scipy import ndimage

import guns, mesh
from mesh import Soup
from paint import Pictures, load, noise, step, up
from guns import PAINT, GUNMETAL, POLYMER, STEEL, RUBBER, CLOTH, SKIN, GLASS, BRASS, GLOW, WEBBING, WOOD, LENS, project, worn

MODELS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models')
SECTIONS = ['Body', 'Hands', 'Head']


def lattice(P, f, seed):
    """Smooth random values in space, 0 to 1."""
    q = P * np.asarray(f, float) + seed * 17.37
    i = np.floor(q).astype(np.int64); t = (q - i).astype(np.float32); t = t * t * (3 - 2 * t)
    def h(x, y, z):
        n = (x * 374761393 + y * 668265263 + z * 2147483647 + seed * 144665) & 0xffffffff
        n = ((n ^ (n >> 13)) * 1274126177) & 0xffffffff
        return ((n ^ (n >> 16)) & 0xffff).astype(np.float32) / 65535
    o = np.zeros(P.shape[:-1], np.float32)
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (t[..., 0] if dx else 1 - t[..., 0]) * (t[..., 1] if dy else 1 - t[..., 1]) * (t[..., 2] if dz else 1 - t[..., 2])
                o += w * h(i[..., 0] + dx, i[..., 1] + dy, i[..., 2] + dz)
    return o


def layered(P, f, seed, parts=3, keep=0.5):
    f = np.asarray(f, float) * np.ones(3)
    a = [keep ** k for k in range(parts)]
    return sum(w * lattice(P, f * 2.03 ** k, seed + k * 7) for k, w in enumerate(a)) / sum(a)


rgb = lambda *c: np.array([(v / 255) ** 2.2 for v in c], np.float32)


def west(P):
    """Olive, green and brown that run into each other, as worn since the 2010s."""
    wide = np.array([1.0, 1.9, 1.0])
    a, b, c, d, e = (layered(P, f * wide, s) for f, s in ((4.2, 3), (9.5, 11), (11.0, 23), (15.0, 37), (22.0, 51)))
    col = lambda x: x[..., None]
    out = rgb(124, 122, 88) * (1 - col(step(a, 0.38, 0.64))) + rgb(92, 99, 66) * col(step(a, 0.38, 0.64))
    out += (rgb(62, 73, 46) - out) * col(step(b, 0.555, 0.600) * 0.92)
    out += (rgb(154, 147, 112) - out) * col(step(c, 0.575, 0.630) * 0.85)
    out += (rgb(86, 69, 49) - out) * col(step(d, 0.595, 0.625) * 0.95)
    out += (rgb(46, 41, 32) - out) * col(step(e, 0.660, 0.680) * 0.9)
    out += (rgb(172, 165, 134) - out) * col(step(1 - e, 0.690, 0.705) * 0.7)
    return out


def east(P):
    """Small squares of sand, brown and grey."""
    q = np.floor(P / 0.0085) * 0.0085
    a, b, c, d = (layered(q, f, s, 2, 0.6) for f, s in ((8.0, 5), (10.0, 19), (13.0, 31), (19.0, 47)))
    col = lambda x: x[..., None].astype(np.float32)
    out = np.broadcast_to(rgb(170, 152, 118), P.shape).astype(np.float32).copy()
    out += (rgb(136, 117, 86) - out) * col(a > 0.53)
    out += (rgb(112, 104, 82) - out) * col(b > 0.585)
    out += (rgb(92, 72, 52) - out) * col(c > 0.60)
    out += (rgb(202, 188, 156) - out) * col(d > 0.68)
    return out


WEB = {west: rgb(82, 86, 62), east: rgb(122, 99, 70)}  # the vest and everything on it


made = {}


def figure(get, size):
    """Mesh, layout and everything the two pictures have in common."""
    if made: return made
    sys.path.insert(0, MODELS)
    spec = importlib.util.spec_from_file_location('models_build', os.path.join(MODELS, 'build.py'))
    b = importlib.util.module_from_spec(spec); spec.loader.exec_module(b)
    import person
    bake, coarsen = b.baker()
    people = person.build(coarsen, bake)
    soups, looks, weight, bones, spans, at = [], [], [], [], {}, 0
    for section in SECTIONS:
        P, N, C, S, B, W, T = people[(section, 0)]
        T = T[np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1) > 1e-10]
        i = T.reshape(-1)
        soups.append(Soup(P[i], N[i, :3], np.zeros((len(i), 2))))
        looks.append(np.hstack([C[T].mean(1)[:, :3], S[T[:, 0], 1:2], C[T].mean(1)[:, 3:]]))
        weight.append(np.full(len(T), {'Body': 1.0, 'Hands': 1.5, 'Head': 1.6}[section]))
        bones.append(np.hstack([B[i], W[i]]))
        spans[section] = (at, at + len(i)); at += len(i)
    s = sum(soups[1:], soups[0])
    s = mesh.unwrap(s, size, weight=np.concatenate(weight), along=(0, 1, 0), lean=0.60, margin=4)
    maps = guns.place_maps(s, size, 0.16, 0.004, 0.0022)
    made.update(mesh=s, looks=np.vstack(looks), bones=np.vstack(bones), spans=spans, maps=maps)
    return made


def painted(get, size, camo):
    f = figure(get, size)
    maps, look = f['maps'], f['looks'][f['maps']['which']]
    color, finish, share = look[..., :3].astype(np.float32), look[..., 3].round().astype(int), look[..., 4]
    is_ = lambda *k: np.isin(finish, k).astype(np.float32)
    half = lambda a: a[::2, ::2]
    place = half(maps['place']).astype(np.float64)
    p = Pictures(size)
    pattern = up(camo(place), size)
    web, cloth = is_(WEBBING), is_(CLOTH)
    wears = (share > 0.5).astype(np.float32)
    grey = color.mean(2, keepdims=True)
    own = np.where(web[..., None] > 0, WEB[camo] * np.clip(grey / 0.68, 0.3, 1.3), pattern * np.clip(grey / 0.9, 0.3, 1.15))
    p.color = color * (1 - wears[..., None]) + own * wears[..., None]
    table = {PAINT: (0.55, 0), GUNMETAL: (0.47, 0.45), POLYMER: (0.60, 0), STEEL: (0.38, 0.95), RUBBER: (0.84, 0), CLOTH: (0.90, 0), SKIN: (0.52, 0), GLASS: (0.08, 0), BRASS: (0.3, 1), GLOW: (0.6, 0), WEBBING: (0.86, 0), WOOD: (0.5, 0), LENS: (0.06, 0)}
    for k, (r, m) in table.items(): w = finish == k; p.rough[w], p.metal[w] = r, m
    texel = guns.density(f['mesh'], size) / 1000
    # Creases, deepest where cloth bends, and the weave.
    warp = np.stack([lattice(place, 7, s) for s in (61, 62, 63)], -1) * 0.09
    ridge = lambda a: 1 - np.abs(a * 2 - 1)
    fold = 0.0085 * ridge(lattice(place * [1, 1.5, 1] + warp, 10, 71)) ** 2.2 + 0.0042 * ridge(lattice(place * [1, 1.6, 1] + warp * 0.7, 21, 72)) ** 2 + 0.0016 * ridge(lattice(place + warp * 0.5, 47, 73)) ** 2
    fold = up(fold.astype(np.float32), size)
    bumps = fold / texel * cloth
    p.color *= 1 - np.clip((0.0052 - fold) / 0.0052, 0, 1)[..., None] * 0.16 * cloth[..., None]
    weave = project(load(get('Fabric030')['diff'], 1024, True).mean(2), maps, 0.14, 1); weave = weave / weave.mean()
    cord = project(load(get('Fabric061')['diff'], 1024, True).mean(2), maps, 0.055, 1); cord = cord / cord.mean()
    p.color *= (1 + (weave - 1) * 0.35 * cloth + (cord - 1) * 0.55 * web)[..., None]
    bumps += (weave - 1) * 0.5 * cloth + (cord - 1) * 0.45 * web
    skin = is_(SKIN)
    if skin.any():
        red = up(layered(place, 60, 81).astype(np.float32), size); pore = np.random.default_rng(4).normal(0, 1, (size, size)).astype(np.float32); pore = ndimage.gaussian_filter(pore, 1.1); pore /= pore.std()
        p.color = p.color * (1 + skin[..., None] * (np.stack([0.20 * (red - 0.5), -0.25 * (red - 0.5), -0.30 * (red - 0.5)], -1) + 0.06 * pore[..., None]))
        bumps += pore * 0.05 * skin
    # Dust from the street, on boots and knees.
    low = np.clip((0.42 - maps['place'][..., 1]) / 0.42, 0, 1) ** 1.6 * (0.35 + 0.65 * up(layered(place, 18, 91).astype(np.float32), size))
    p.color += (np.array([0.20, 0.175, 0.14], np.float32) - p.color) * (low * 0.38)[..., None]
    worn(p, maps, get, polymer=is_(POLYMER, RUBBER), soft=is_(CLOTH, WEBBING, SKIN, LENS, GLASS, GLOW), seed=61, wear=0.25, dust=0.35, bumps=bumps)
    glow = is_(GLOW)
    p.alpha = 1 - glow
    p.color = p.color * (1 - glow[..., None]) + color * glow[..., None]
    return p


def write(path, layer, pack):
    """The mesh, for the picture called `layer`: three sections in three versions, every corner with its bones."""
    f = made
    s, verts, idx, ranges, nv, ni = f['mesh'], [], [], [], 0, 0
    from scipy.spatial import cKDTree
    for section in SECTIONS:
        a, b = f['spans'][section]
        one = Soup(s.pos[a:b], s.nor[a:b], s.uv[a:b])
        share = {'Body': (0.26, 0.055), 'Hands': (0.25, 0.05), 'Head': (0.25, 0.06)}[section]
        tree = cKDTree(np.hstack([one.pos, one.uv * 0.5]))
        for v, i in mesh.versions(one, [(1, 0), (share[0], 0.006), (share[1], 0.028)], 0.35, False):
            who = tree.query(np.hstack([v[:, :3], v[:, 6:8] * 0.5]))[1]
            bw = f['bones'][a + who]
            g = pack(v); g['t'][:, 3] += layer
            out = np.zeros(len(v), np.dtype(g.dtype.descr + [('b', 'u1', 4), ('w', 'u1', 4)]))
            for n in g.dtype.names: out[n] = g[n]
            w = np.round(bw[:, 4:] * 255).astype(int); w[:, 0] += 255 - w.sum(1)
            out['b'], out['w'] = bw[:, :4], w
            ranges.append((ni, len(i), nv, len(v))); verts.append(out.tobytes()); idx.append(np.asarray(i, '<u4').tobytes())
            nv += len(v); ni += len(i)
        print('    %-20s' % section, ' '.join('%6d' % (r[1] // 3) for r in ranges[-3:]), 'triangles')
    with open(path, 'wb') as o:
        o.write(struct.pack('<3I', 0x444C4F53, nv, ni))
        for r in ranges: o.write(struct.pack('<IIiI', *r))
        o.write(b''.join(verts)); o.write(b''.join(idx))
