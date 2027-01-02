"""The guns, rebuilt from real types: public-domain models, and our own shapes from
tools/models with real surfaces. No real names, no makers' marks.

Each function returns (pictures, {name: Soup}). Everything is in metres with the
muzzle toward -Z and +Y up; the places that matter to the game are in game/gun_spec.cpp.
"""
import importlib, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

import mesh, paint, read_fbx, read_gltf
from mesh import Soup, soup
from paint import Pictures, load, noise, step, up

GET = os.environ.get('GEAR_SOURCES', '/home/claude/cc0/get') + '/'
MODELS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models')
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf'


def place_maps(s, size, light, edge, round_, others=None):
    """What texbake finds, spread a little past every piece and as large as the pictures."""
    half = size // 2
    place, normal, open_, rim, there, slope, which = mesh.look_around(s, half, light, edge, round_, others)
    i = ndimage.distance_transform_edt(~there, return_distances=False, return_indices=True)
    fill = lambda a: up(a[i[0], i[1]].astype(np.float32), size)
    return dict(place=fill(place), normal=fill(normal), open=fill(open_), rim=fill(rim), slope=fill(slope),
                which=np.repeat(np.repeat(which[i[0], i[1]], 2, 0), 2, 1), there=np.repeat(np.repeat(ndimage.binary_dilation(there, iterations=8), 2, 0), 2, 1))


def project(a, maps, metres, along=2):
    """A photograph laid on the model from three sides. Its horizontal runs along the given axis."""
    p, n = maps['place'] / metres, np.abs(maps['normal'])
    other = [k for k in range(3) if k != along]
    facing = np.argmax(n, axis=2)
    u = np.where(facing == along, p[..., other[0]], p[..., along])
    v = np.where(facing == other[0], p[..., other[1]], np.where(facing == other[1], p[..., other[0]], p[..., other[1]]))
    h, w = a.shape[:2]
    x, y = (u % 1) * w, (v % 1) * h
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = (x - x0).astype(np.float32), (y - y0).astype(np.float32)
    if a.ndim == 3: fx, fy = fx[..., None], fy[..., None]
    at = lambda i, j: a[j % h, i % w]
    return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy


def worn(p, maps, get, metal_color=(0.50, 0.48, 0.45), wear=1.0, dust=1.0, polymer=None, soft=None, seed=1, bumps=None, grainy=1.0, patchy=1.0):
    """Adds what years of use do: bare metal on the edges, scratches, dust in the corners, finger marks.

    polymer: where there is no metal under the surface. soft: cloth, wood and glass, which do not scratch like that.
    patchy: how uneven the colour is, less for what is kept clean.
    """
    size = p.size
    open_, rim, slope = maps['open'], maps['rim'], maps['slope']
    scratch, smear, grain = noise(size, 'Metal002', get, 2, seed), noise(size, 'Metal055A', get, 2, seed + 1), noise(size, 'SurfaceImperfections015', get, 2, seed + 2)
    fine = np.random.default_rng(seed).normal(0, 1, (size, size)).astype(np.float32)
    fine = ndimage.gaussian_filter(fine, 0.8, mode='wrap'); fine /= fine.std()
    none = np.zeros((size, size), np.float32)
    polymer, soft = none if polymer is None else polymer, none if soft is None else soft
    hard = 1 - soft
    # Edges rubbed bright, unevenly, and thin scratches; the polymer only turns paler.
    thin = scratch - ndimage.gaussian_filter(scratch, 6, mode='wrap')
    line = step(thin, 0.17, 0.42) * step(smear, 0.45, 0.80) * 0.50 * wear * hard
    bare = step(rim + (grain - 0.5) * 0.45 + (smear - 0.5) * 0.45, 0.66, 0.98) * wear * hard
    rub = np.clip(np.maximum(bare * 0.72, line), 0, 1) * (1 - polymer)
    c = np.asarray(metal_color, np.float32)
    p.color = p.color * (1 + patchy * (0.32 * smear[..., None] - 0.16) * (1 - 0.6 * soft[..., None])) * (1 + 0.05 * patchy * fine[..., None] * hard[..., None])
    p.color += (c - p.color) * (rub ** 1.3)[..., None]
    p.color += (0.12 - p.color) * (np.clip(bare * 0.30 + line * 0.5, 0, 1) * polymer)[..., None]
    p.metal = p.metal + (1 - p.metal) * rub
    p.rough = np.clip(p.rough + ((smear - 0.5) * 0.22 + (grain - 0.5) * 0.10 + fine * 0.018) * hard, 0.05, 1)
    p.rough += (0.36 - p.rough) * rub
    # Dust and dried oil where nothing rubs.
    dirt = step(1 - open_ + (grain - 0.5) * 0.35, 0.38, 0.90) * 0.42 * dust
    p.color += (np.array([0.082, 0.072, 0.058], np.float32) - p.color) * dirt[..., None] * 0.55
    p.rough += (0.86 - p.rough) * dirt
    p.metal = p.metal * (1 - dirt * 0.8)
    p.ao = np.clip(0.10 + 0.95 * open_, 0, 1)
    # A cast and blasted skin: bumps far finer than the mesh.
    h = ndimage.gaussian_filter(np.random.default_rng(seed + 7).normal(0, 1, (size, size)), 0.7, mode='wrap').astype(np.float32)
    h = h / h.std() * (0.016 + 0.018 * polymer) * hard * grainy - line * 0.10
    if bumps is not None: h = h + bumps
    slope = slope / np.maximum(slope[..., 2:], 0.15)
    p.normal[..., 0] += slope[..., 0] - (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * (1 - rub * 0.6)
    p.normal[..., 1] += slope[..., 1] + (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * (1 - rub * 0.6)
    return p


def stamp(p, maps, lines, centre, right, up_, height, depth=0.45, fill=None, reach=0.004):
    """Letters cut into the metal. centre: the middle of the first line; right, up_: how you read it; height in metres."""
    font = ImageFont.truetype(FONT, 64)
    w = max(font.getbbox(t)[2] for t in lines) + 16
    im = Image.new('L', (w, 84 * len(lines) + 8), 0)
    d = ImageDraw.Draw(im)
    for k, t in enumerate(lines): d.text((8, 4 + 84 * k), t, font=font, fill=255)
    a = np.asarray(im, np.float32) / 255
    m = height / 64  # metres to a pixel
    right, up_ = np.asarray(right, float), np.asarray(up_, float)
    q = maps['place'] - np.asarray(centre)
    x, y, z = q @ right / m + 8, 46 - q @ up_ / m, q @ np.cross(right, up_)
    hit = (x > 0) & (x < a.shape[1] - 2) & (y > 0) & (y < a.shape[0] - 2) & (np.abs(z) < reach) & (maps['normal'] @ np.cross(right, up_) > 0.6) & maps['there']
    ink = np.zeros(x.shape, np.float32)
    ink[hit] = ndimage.map_coordinates(a, [y[hit], x[hit]], order=1)
    h = -ndimage.gaussian_filter(ink, 0.6) * depth
    p.normal[..., 0] -= np.roll(h, -1, 1) - np.roll(h, 1, 1)
    p.normal[..., 1] += np.roll(h, -1, 0) - np.roll(h, 1, 0)
    if fill is not None: p.color += (np.asarray(fill, np.float32) - p.color) * (ink * 0.85)[..., None]
    else: p.color *= 1 - 0.45 * ink[..., None]
    p.rough += (0.75 - p.rough) * ink * 0.6


def picture(p, maps, image, centre, right, up_, w, h, reach=0.004):
    """Puts a glowing picture on a display. image: (rows, columns, 3), linear; w, h: metres."""
    a, right, up_ = np.asarray(image, np.float32), np.asarray(right, float), np.asarray(up_, float)
    q, n = maps['place'] - np.asarray(centre), np.cross(right, up_)
    x, y = (q @ right / w + 0.5) * a.shape[1] - 0.5, (0.5 - q @ up_ / h) * a.shape[0] - 0.5
    hit = (x > -0.5) & (x < a.shape[1] - 0.5) & (y > -0.5) & (y < a.shape[0] - 0.5) & (np.abs(q @ n) < reach) & (maps['normal'] @ n > 0.6) & maps['there']
    for k in range(3): p.color[..., k][hit] = ndimage.map_coordinates(a[..., k], [y[hit], x[hit]], order=1, mode='nearest')
    p.alpha[hit], p.rough[hit], p.metal[hit] = 0, 0.14, 0


# ------------------------------------------------------------------ the rifle

def rifle(get, size=2048):
    d = GET + 'm4b/'
    m = read_fbx.load(d + 'a.fbx')[0]
    barrel = [x for x in m if x['name'] == 'Barrel'][0]['pos']
    tip = barrel[barrel[:, 2] < -51]
    bore = (tip.min(0) + tip.max(0)) / 2
    s = {}
    for x in m:
        x['pos'] = (x['pos'] - [bore[0], bore[1], 0]) * 0.01 + [0, 0.030, 0.1065]
        s[x['name']] = soup(x)
    take = lambda *names: sum((s[n] for n in names[1:]), s[names[0]])
    sights = [n for n in s if n.startswith('Sight') or n in ('Switch1', 'Switch2')]
    moving = ['Magazine', 'Charging_Handle', 'Ejector_2', 'Trigger']
    body = [n for n in s if n not in sights + moving]
    out = {'Rifle': take(*body), 'RifleSights': take(*sights), 'RifleBolt': s['Ejector_2'], 'RifleHandle': s['Charging_Handle'], 'RifleTrigger': s['Trigger'],
           'RifleMag': s['Magazine'].moved([0, 0.046, -0.0565])}
    p = Pictures(size)
    c, metal, rough = load(d + 'Base_Color.png', size), load(d + 'Metallic.png', size, True)[..., 0], load(d + 'Roughness.png', size, True)[..., 0]
    p.normal = load(d + 'Normal.png', size, True) * 2 - 1
    grey = c.mean(2)
    plastic, steel = (metal < 0.5).astype(np.float32), step(grey, 0.10, 0.25) * (metal >= 0.5)
    dark = 1 - np.clip(plastic + steel, 0, 1)
    p.color = (np.array([0.040, 0.041, 0.043], np.float32) * dark[..., None] + np.array([0.030, 0.030, 0.029], np.float32) * plastic[..., None] + np.array([0.36, 0.35, 0.33], np.float32) * steel[..., None]).astype(np.float32)
    p.metal = (0.45 * dark + 0.95 * steel).astype(np.float32)
    p.rough = (0.50 * dark + 0.64 * plastic + 0.36 * steel + (rough - 0.55) * 0.35).astype(np.float32)
    everything = sum((s[n] for n in list(s)[1:]), s[list(s)[0]])
    maps = place_maps(everything, size, 0.05, 0.0016, 0.0007)
    worn(p, maps, get, polymer=plastic, seed=3, wear=0.28, dust=0.25)
    return p, out


# ------------------------------------------------------------------ our own shapes

# colour strength of the photograph, its size in metres, bumps, roughness, metal; the numbers are those of tools/models/kit.py
PAINT, GUNMETAL, POLYMER, STEEL, RUBBER, CLOTH, SKIN, GLASS, BRASS, GLOW, WEBBING, WOOD, LENS = range(13)


def from_kit(makers, size, get, names=None, rename=None, weight=None, light=0.04, edge=0.0016, round_=0.0006, seed=1, wear=0.28, dust=0.25, extra=None, along=(0, 0, 1), others=None, lean=0.66, grainy=1.0, patchy=1.0):
    """Models made of tools/models parts, laid out and painted. names: which parts; weight: how much of the picture each deserves; others: what else keeps light away; grainy: how much of the fine bumps to show, less where a texel is large."""
    sys.path.insert(0, MODELS)
    kit = importlib.import_module('kit')
    kit.LOD = 0
    made = [m() for m in makers]
    made = [p for p in made if names is None or p.name in names]
    soups, looks, scale, spans, at = [], [], [], {}, 0
    for p in made:
        P, N, C, S, T = p.arrays()
        good = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1) > 1e-12
        T = T[good]
        i = T.reshape(-1)
        soups.append(Soup(P[i], N[i, :3], np.zeros((len(i), 2))))
        looks.append(np.hstack([C[T].mean(1)[:, :3], S[T[:, 0], 1:2], C[T].mean(1)[:, 3:]]))
        scale.append(np.full(len(T), (weight or {}).get(p.name, 1.0)))
        spans[p.name] = (at, at + len(i)); at += len(i)
    s = sum(soups[1:], soups[0])
    looks, scale = np.vstack(looks), np.concatenate(scale)
    s = mesh.unwrap(s, size, weight=scale, along=along, lean=lean)
    # Each model is looked at on its own: they lie on top of each other here.
    maps = None
    for name, (a, b) in spans.items():
        one = Soup(s.pos[a:b], s.nor[a:b], s.uv[a:b])
        m = mesh.look_around(one, size // 2, light, edge, round_, others)
        if maps is None: maps = [np.zeros_like(x) for x in m]
        t = m[4]
        for k, x in enumerate(m): maps[k][t] = x[t] + (a // 3 if k == 6 else 0)
    i = ndimage.distance_transform_edt(~maps[4], return_distances=False, return_indices=True)
    fill = lambda a: up(a[i[0], i[1]].astype(np.float32), size)
    maps = dict(place=fill(maps[0]), normal=fill(maps[1]), open=fill(maps[2]), rim=fill(maps[3]), slope=fill(maps[5]), which=np.repeat(np.repeat(maps[6][i[0], i[1]], 2, 0), 2, 1),
                there=np.repeat(np.repeat(ndimage.binary_dilation(maps[4], iterations=6), 2, 0), 2, 1))
    p = Pictures(size)
    look = looks[maps['which']]
    color, finish = look[..., :3].astype(np.float32), look[..., 3].round().astype(int)
    is_ = lambda *f: np.isin(finish, f).astype(np.float32)
    p.color = color.copy()
    table = {PAINT: (0.62, 0.0), GUNMETAL: (0.47, 0.45), POLYMER: (0.60, 0.0), STEEL: (0.38, 0.95), RUBBER: (0.84, 0.0), CLOTH: (0.92, 0.0), GLASS: (0.08, 0.0), BRASS: (0.30, 1.0), GLOW: (0.6, 0.0), WEBBING: (0.90, 0.0), WOOD: (0.50, 0.0), LENS: (0.07, 0.0)}
    for f, (r, m) in table.items():
        w = finish == f
        p.rough[w], p.metal[w] = r, m
    bumps = np.zeros((size, size), np.float32)
    wood = is_(WOOD)
    if wood.any():
        g = get('american_walnut_veneer')
        grain = project(load(g['diff'], 1024), maps, 0.42)
        tone = grain / grain[wood > 0].mean(0)
        p.color = p.color * (1 - wood[..., None]) + p.color * np.clip(tone, 0.25, 2.6) ** 1.25 * wood[..., None]
        bumps += (tone.mean(2) - 1) * 0.22 * wood
        p.rough += wood * np.clip((1 - tone.mean(2)) * 0.25, -0.1, 0.2)
        handled = step(maps['rim'], 0.45, 0.85) * wood      # varnish gone where hands go
        p.color *= 1 + handled[..., None] * 0.35; p.rough += handled * 0.18
    web = is_(WEBBING, CLOTH)
    if web.any():
        g = get('Fabric061')
        weave = project(load(g['diff'], 1024), maps, 0.05)
        tone = weave.mean(2) / weave.mean()
        p.color *= 1 + (np.clip(tone, 0.4, 1.8) - 1)[..., None] * web[..., None] * min(1, grainy * 2)
        bumps += (tone - 1) * 0.35 * web * grainy
    brushed = is_(STEEL, BRASS)
    if brushed.any(): bumps += (project(load(get('Metal009')['rough'], 1024, True)[..., 0], maps, 0.20) - 0.5) * 0.25 * brushed
    coat = is_(PAINT)
    if coat.any():
        chips = project(noise(1024, 'SurfaceImperfections013', get, 1, seed), maps, 0.30)
        gone = step(chips, 0.45, 0.62) * coat * wear
        p.color += (np.array([0.16, 0.15, 0.14], np.float32) - p.color) * gone[..., None] * 0.9
        p.metal += gone * 0.7; p.rough += (0.45 - p.rough) * gone
        bumps -= gone * 0.25
        grime = project(load(get('SurfaceImperfections014')['diff'], 1024, True)[..., 0], maps, 0.9)
        p.color *= (1 + patchy * (0.2025 * np.clip(grime / max(grime.mean(), 1e-3), 0, 2) - 0.20))[..., None] * coat[..., None] + (1 - coat[..., None])
    worn(p, maps, get, polymer=is_(POLYMER, RUBBER), soft=is_(WOOD, WEBBING, CLOTH, LENS, GLASS, GLOW), seed=seed, wear=wear, dust=dust, bumps=bumps, grainy=grainy, patchy=patchy)
    glow = is_(GLOW)
    p.alpha = 1 - glow
    p.color = p.color * (1 - glow[..., None]) + color * glow[..., None]
    if extra: extra(p, maps, spans)
    out = {}
    for name, (a, b) in spans.items():
        out[(rename or {}).get(name, name)] = Soup(s.pos[a:b], s.nor[a:b], s.uv[a:b])
    return p, out


def density(s, size):
    """Millimetres to a texel, on average."""
    p, uv = s.pos.reshape(-1, 3, 3), s.uv.reshape(-1, 3, 2)
    a = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum()
    e, f = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
    b = np.abs(e[:, 0] * f[:, 1] - e[:, 1] * f[:, 0]).sum()
    return 1000 * (a / max(b, 1e-9)) ** 0.5 / size
