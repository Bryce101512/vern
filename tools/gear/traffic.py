"""Cars for the streets: parked ones that are scenery, and one that crumples (physics/car_model.cpp has the cage it follows)."""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

import cars, flow, mesh, solid
from mesh import Soup

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf'
# CarPart in physics/car_model.h
BODY, DARK, BLACK, STEEL, FRONT_BUMPER, REAR_BUMPER, LAMP_LEFT, LAMP_RIGHT, TAIL_LIGHTS, GLASS_FRONT, GLASS_REAR, GLASS_LEFT, GLASS_RIGHT = range(13)
PARTS = 13
# What cars.Hatch.regions tells apart, on the right side of the car; and what it is called on the left.
OF_REGION = np.array([BODY, GLASS_RIGHT, GLASS_FRONT, GLASS_REAR, LAMP_RIGHT, TAIL_LIGHTS, FRONT_BUMPER, REAR_BUMPER])
MIRRORED = {GLASS_RIGHT: GLASS_LEFT, LAMP_RIGHT: LAMP_LEFT}
# Plain colours for what is hardly ever seen: colour, roughness, metal.
PALETTE = [((0.016, 0.016, 0.017), 0.75, 0), ((0.045, 0.044, 0.043), 0.9, 0), ((0.20, 0.20, 0.20), 0.45, 0.8), ((0.006, 0.006, 0.006), 0.95, 0), ((0.09, 0.09, 0.095), 0.5, 0.3), ((0.03, 0.05, 0.06), 0.15, 0), ((0.30, 0.10, 0.02), 0.5, 0), ((0.5, 0.5, 0.48), 0.4, 0)]
PALETTE_ROOM, PLATE_ROOM = (0.40, 0.05), (0.52, 0.11)


def patch(rect, k):
    """The middle of a plain colour on the picture."""
    x, y, w, h = rect
    return x + w * (k + 0.5) / len(PALETTE), y + h * 0.5


def fill(p, rect, rgb, rough, metal, tint=0.0):
    """Paints a rectangle of the picture with a small image (h, w, 3)."""
    n = p.size
    x0, x1 = int(round(rect[0] * n)), int(round((rect[0] + rect[2]) * n))
    y0, y1 = int(round((1 - rect[1] - rect[3]) * n)), int(round((1 - rect[1]) * n))
    im = np.asarray(rgb, np.float32)
    ys, xs = (np.arange(y1 - y0) * im.shape[0] // max(y1 - y0, 1)), (np.arange(x1 - x0) * im.shape[1] // max(x1 - x0, 1))
    at = (slice(y0, y1), slice(x0, x1))
    p.color[at] = im[ys][:, xs]
    pick = lambda a: (np.asarray(a, np.float32)[xs * np.shape(a)[0] // im.shape[1]][None].repeat(y1 - y0, 0) if np.ndim(a) else a)
    p.rough[at], p.metal[at], p.alpha[at], p.ao[at] = pick(rough), pick(metal), tint, 1
    p.normal[at] = (0, 0, 1)


def palette(p, rect):
    fill(p, rect, np.array([[c for c, _, _ in PALETTE]], np.float32), np.array([r for _, r, _ in PALETTE]), np.array([m for _, _, m in PALETTE]))


def plate(p, rect, text):
    w, h = 1040, 220
    im = Image.new('RGB', (w, h), (232, 234, 236))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((8, 8, w - 9, h - 9), 22, outline=(24, 40, 84), width=6)
    big, small = ImageFont.truetype(FONT, 150), ImageFont.truetype(FONT, 30)
    d.text((w / 2, 124), text, font=big, fill=(22, 36, 78), anchor='mm')
    d.text((w / 2, 30), 'RAVEN CITY', font=small, fill=(22, 36, 78), anchor='mm')
    a = (np.asarray(im, np.float32) / 255) ** 2.2
    fill(p, rect, a * 0.85, 0.35, 0.0)


def plain_soup(part, rect, label):
    """A model made with tools/models/kit.py in the plain colours: `look.rgb` holds the number of one."""
    P, N, C, S, T = part.arrays()
    good = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1) > 1e-12
    i = T[good].reshape(-1)
    k = np.round(C[i, 0] * 255).astype(int).clip(0, len(PALETTE) - 1)
    uv = np.array([patch(rect, j) for j in range(len(PALETTE))])[k]
    s = Soup(P[i], N[i, :3], uv, label)
    return s


def plates(shape, rect, label):
    """Number plates: one on the bumper in front, one in the recess at the back."""
    out = None
    x, y, w, h = rect
    half = (0.26, 0.055)
    for z, up, way in ((shape.nose, 0.452 + shape.intake, -1), (shape.stern, shape.plate_y, 1)):
        q = np.array([[0, up, z]], np.float32)
        for _ in range(6): q[:, 2] -= way * shape(q)
        z = float(q[0, 2]) + way * 0.006
        c = np.array([[-half[0], -half[1]], [half[0], -half[1]], [half[0], half[1]], [-half[0], half[1]]])
        pos = np.stack([c[:, 0] * way, c[:, 1] + up, np.full(4, z)], 1)
        uv = np.stack([x + w * (c[:, 0] / half[0] * 0.5 + 0.5), y + h * (c[:, 1] / half[1] * 0.5 + 0.5)], 1)
        i = [0, 1, 2, 0, 2, 3]
        s = Soup(pos[i], np.tile([0, 0, way], (6, 1)), uv[i], label)
        out = s if out is None else out + s
    return out


def look(k):
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models'))
    import kit
    return kit.Look((k / 255.0,) * 3, kit.POLYMER)


def inside(shape):
    """Seats, dashboard and what is under the metal, for when it is gone."""
    import importlib
    look(0)
    kit = importlib.import_module('kit')
    kit.LOD = 0
    p = kit.Part('Inside')
    trim, cloth, steel, black, grey, screen, orange, pale = (look(k) for k in range(8))
    belt = shape.belt[0]
    low = shape.sill + 0.05
    p.box((-0.70, low, -0.92), (0.70, low + 0.03, 1.30), black, bevel=0)
    for s in (-1, 1):
        x = 0.37 * s
        p.box((x - 0.23, low + 0.08, -0.36), (x + 0.23, low + 0.25, 0.16), cloth, bevel=0.05)
        with p.at((x, low + 0.20, 0.12), ((1, 0, 0), 0.22)):
            p.box((-0.22, 0.0, -0.02), (0.22, 0.56, 0.10), cloth, bevel=0.045)
            p.box((-0.12, 0.60, 0.00), (0.12, 0.76, 0.08), cloth, bevel=0.03)
        p.box((min(s * 0.715, s * 0.745), low, -0.86), (max(s * 0.715, s * 0.745), belt - 0.02, 1.15), trim, bevel=0)
    p.box((-0.62, low + 0.08, 0.72), (0.62, low + 0.26, 1.18), cloth, bevel=0.05)
    with p.at((0, low + 0.20, 1.14), ((1, 0, 0), 0.25)): p.box((-0.62, 0, -0.02), (0.62, 0.55, 0.10), cloth, bevel=0.05)
    p.box((-0.71, belt - 0.30, -0.92), (0.71, belt - 0.03, -0.60), trim, bevel=0.05)
    p.box((-0.14, belt - 0.14, -0.605), (0.14, belt + 0.02, -0.585), screen, bevel=0.008)
    p.box((-0.10, low, -0.60), (0.10, low + 0.22, 0.20), trim, bevel=0.02)
    with p.at((-0.37, belt - 0.10, -0.50), ((1, 0, 0), 0.42)):
        ring = [(0.18 * np.cos(a), 0.18 * np.sin(a), 0) for a in np.linspace(0, 2 * np.pi, 21)[:-1]]
        p.tube(ring, 0.015, black, n=6, closed=True)
        p.box((-0.17, -0.02, -0.01), (0.17, 0.02, 0.01), black, bevel=0.004); p.box((-0.05, -0.05, -0.012), (0.05, 0.05, 0.016), trim, bevel=0.01)
    a, b = shape.nose + 0.10, -1.02
    floor = 0.30 + shape.intake
    p.box((-0.52, floor, a + 0.12), (0.52, floor + 0.34, b), black, bevel=0.01)
    p.box((-0.30, floor + 0.30, a + 0.45), (0.30, floor + 0.44, b - 0.12), grey, bevel=0.02)
    p.box((0.32, floor + 0.30, a + 0.40), (0.50, floor + 0.42, a + 0.68), trim, bevel=0.01)
    p.box((-0.50, floor + 0.30, a + 0.36), (-0.36, floor + 0.40, a + 0.58), pale, bevel=0.015)
    p.tube([(-0.30, floor + 0.44, a + 0.60), (-0.38, floor + 0.46, a + 0.50), (-0.42, floor + 0.38, a + 0.42)], 0.016, orange, n=6)
    p.box((-0.50, floor + 0.02, a + 0.06), (0.50, floor + 0.34, a + 0.11), grey, bevel=0)
    p.box((-0.60, floor + 0.10, a), (0.60, floor + 0.21, a + 0.05), steel, bevel=0.01)
    c = shape.stern - 0.10
    p.box((-0.55, floor, 1.36), (0.55, floor + 0.20, c - 0.05), black, bevel=0)
    p.box((-0.60, floor + 0.10, c - 0.05), (0.60, floor + 0.22, c), steel, bevel=0.01)
    return p


def weight(face, middle):
    """The underside and the wheel wells need little of the picture."""
    w = np.ones(len(face))
    w[(face[:, 1] < -0.5)] = 0.42
    w[(face[:, 0] < -0.5)] = 0.55                                                   # the inner side of the mirror
    w[(face[:, 0] > 0.5) & (middle[:, 0] < 0.60)] = 0.42                            # the walls of the wheel wells
    w[(np.abs(face[:, 2]) > 0.5) & (np.abs(middle[:, 2]) < 1.72) & (middle[:, 1] < 0.8)] = 0.42
    return w


def car(name, cls, size, number, counts, bends=False, cell=0.016):
    """(pictures, {name: nothing}, {name: how}) as build.py wants it."""
    shape = cls()
    v, t = solid.half_mesh(shape, shape.lo, shape.hi, cell)
    v, t, piece, uv, how = flow.lay_out(shape, v, t, size, weight, extra=(PLATE_ROOM, PALETTE_ROOM))
    p = flow.bake(shape, v, t, piece, uv, how, size)
    plate(p, how['free'][0], number); palette(p, how['free'][1])
    more = plates(shape, how['free'][0], 0)
    whole = flow.corners(shape, v, t, uv, np.zeros(len(t)))
    n = len(t)
    lods = []
    near = flow.both_halves(mesh.versions(whole, [(min(0.999, counts[0] / 2 / n), 0.0045)], 0.6, False)[0])
    lods.append(join(near, more))
    for c, e in zip(counts[1:], (0.014, 0.060)):
        lods.append(join(flow.both_halves(mesh.versions(flow.coarse(shape, v, t, how, c / 2, e), [(1, 0)])[0]), more))
    print('    %-20s' % name, [len(i) // 3 for _, i in lods])
    out = {name: {'lods': lods, 'car': True}}
    if bends:
        v2, t2, region, source = flow.split_regions(shape, v, t, shape.regions)
        uv2 = flow.on_picture(how, piece[source], v2[t2])
        label = OF_REGION[region]
        s = flow.corners(shape, v2, t2, uv2, label)
        fine = flow.finer(shape, mesh.versions(s, [(min(0.999, counts[0] / 2 / len(t2)), 0.0060)], 0.6, False)[0], 0.16)
        where = lambda c: OF_REGION[np.where((shape.regions(c) < 0).any(1), (shape.regions(c) < 0).argmax(1) + 1, 0)]
        within = plain_soup(inside(shape), how['free'][1], DARK)
        numbers = plates(shape, how['free'][0], STEEL)
        made = []
        for k, s in enumerate([fine] + [flow.coarse(shape, v, t, how, c / 2, e, where) for c, e in zip(counts[1:], (0.014, 0.060))]):
            a = flow.both_halves(mesh.versions(s, [(1, 0)])[0])
            left = np.arange(len(a[0])) >= len(a[0]) // 2
            for r, l in MIRRORED.items(): a[0][left & (a[0][:, 12] == r), 12] = l
            a = join(a, numbers)
            if k < 2: a = join(a, within)
            made.append(a)
        out['bend'] = {name: made}
        print('    %-20s' % (name + ', bends'), [len(i) // 3 for _, i in made])
    return p, {name: None}, out


def join(lod, s):
    v, i = mesh.versions(s, [(1, 0)])[0]
    return np.vstack([lod[0], v]), np.concatenate([lod[1], i + len(lod[0])])


def wheels(size, cls, name, counts=(2400, 600, 80), errors=(0.0040, 0.012, 0.060)):
    """A wheel: round, so it is not mirrored."""
    shape = cls()
    v, t = whole_mesh(shape, shape.lo, shape.hi, 0.0045)
    w = lambda face, middle: np.where(face[:, 0] > 0.5, 1.0, np.where(face[:, 0] < -0.5, 0.45, 0.62))
    v, t, piece, uv, how = flow.lay_out(shape, v, t, size, w, soft=0.02, lean=1.0, mirrored=False)
    p = flow.bake(shape, v, t, piece, uv, how, size, dirt=0.0)
    n = len(t)
    whole = flow.corners(shape, v, t, uv, np.zeros(n), False)
    lods = [mesh.versions(whole, [(counts[0] / n, errors[0])], 0.5, False)[0]]
    for c, e in zip(counts[1:], errors[1:]): lods.append(mesh.versions(flow.coarse(shape, v, t, how, c, e), [(1, 0)])[0])
    return p, {name: None}, {name: {'lods': lods, 'car': True}}


def whole_mesh(f, lo, hi, cell):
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
    v = solid.onto(f, (v + np.asarray(lo)).astype(np.float32), 2, cell * 0.5)
    v, t = solid.weld(v, t)
    return v, solid.face_out(f, v, t)


# ------------------------------------------------------------------ the squad vehicle

def squad_body(size):
    import squad
    shape = squad.Squad()
    v, t = solid.half_mesh(shape, shape.lo, shape.hi, 0.014)

    def room(face, middle):
        w = np.ones(len(face))
        w[face[:, 1] < -0.5] = 0.35
        w[(face[:, 0] > 0.5) & (middle[:, 0] < 0.64)] = 0.4
        w[(np.abs(face[:, 2]) > 0.5) & (middle[:, 0] > 0.6) & (middle[:, 1] < 0.75) & (np.abs(middle[:, 2]) < 1.8)] = 0.4
        return w
    v, t, piece, uv, how = flow.lay_out(shape, v, t, size, room, soft=0.03)
    p = flow.bake(shape, v, t, piece, uv, how, size, dirt=0.35)
    v2, t2, region, source = flow.split_regions(shape, v, t, shape.regions)
    label = np.array([BODY, 0, 0, 0, LAMP_RIGHT, TAIL_LIGHTS])[region]
    s = flow.corners(shape, v2, t2, flow.on_picture(how, piece[source], v2[t2]), label)
    where = lambda c: np.array([BODY, 0, 0, 0, LAMP_RIGHT, TAIL_LIGHTS])[np.where((shape.regions(c) < 0).any(1), (shape.regions(c) < 0).argmax(1) + 1, 0)]
    fine = mesh.versions(s, [(4200 / len(t2), 0.0050)], 0.6, False)[0]
    print('    ', len(fine[1]) // 3, end=' -> ')
    fine = flow.finer(shape, fine, 0.24)
    made = []
    for s in [fine] + [flow.coarse(shape, v, t, how, c, e, where) for c, e in ((1100, 0.010), (260, 0.045))]:
        a = flow.both_halves(mesh.versions(s, [(1, 0)])[0])
        left = np.arange(len(a[0])) >= len(a[0]) // 2
        for r, l in MIRRORED.items(): a[0][left & (a[0][:, 12] == r), 12] = l
        made.append(a)
    print('    Jeep, body', [len(i) // 3 for _, i in made])
    return p, {}, {'bend': {'Jeep': made}}


def occluder(shape, cell=0.03):
    """The whole of a mirrored shape, roughly, to keep light away from what is bolted to it."""
    v, t = solid.half_mesh(shape, shape.lo, shape.hi, cell)
    s = flow.corners(shape, v, t, np.zeros((len(t), 3, 2)), np.zeros(len(t)))
    return [s, s.turned(np.diag([-1, 1, 1]))]


def bolted(name, makers, size, get, others, labels, weight=None, loose=(), seed=61, counts=(0.30, 0.06), light=0.22, shown=()):
    """Kit-made pieces as parts of a vehicle that bends. labels: {piece: CarPart}; loose: pieces that are models of their own; shown: what the displays show, as in tank.SCREENS."""
    import guns, screens

    def extra(p, maps, spans):
        for piece, what, middle, right, up_, w, h in shown:
            a, b = spans[piece]
            guns.picture(p, dict(maps, there=maps['there'] & (maps['which'] * 3 >= a) & (maps['which'] * 3 < b)), screens.draw(what, w, h), middle, right, up_, w, h)
    p, soups = guns.from_kit(makers, size, get, seed=seed, light=light, edge=0.004, round_=0.0018, wear=0.15, dust=0.35, weight=weight, others=others, lean=0.45, grainy=0.22, patchy=0.7, extra=extra)
    p.alpha = np.zeros_like(p.alpha)  # nothing here takes the car's paint
    whole = None
    for n, k in labels.items():
        s = soups[n].copy(); s.layer[:] = k
        whole = s if whole is None else whole + s
    lods = mesh.versions(whole, [(1, 0), (counts[0], 0.012), (counts[1], 0.050)], 0.3, False)
    print('    %s, fittings' % name, [len(i) // 3 for _, i in lods])
    return p, {n: soups[n] for n in loose}, {'bend': {name: lods}, **{n: {'car': True} for n in loose}}


def squad_kit(size, get):
    import squad
    made = squad.parts()
    of = {p.name: DARK for p in made}
    of.update(FrontBumper=FRONT_BUMPER, RearBumper=REAR_BUMPER, Display=GLASS_REAR)   # the display glows by itself, as no window here does
    makers = [lambda p=p: p for p in made]
    return bolted('Jeep', makers + [squad.steering_wheel, squad.shifter], size, get, occluder(squad.Squad()), of,
                  {'Dash': 2.4, 'SteeringWheel': 2.4, 'Shifter': 2.0, 'Seats': 1.15, 'Cage': 0.55, 'Cargo': 0.7, 'Under': 0.30, 'FrontBumper': 0.75, 'RearBumper': 0.5, 'Display': 5.0}, ('SteeringWheel', 'Shifter'), shown=[('Display', 'map', *squad.TABLET)])


# ------------------------------------------------------------------ the helicopter

def chopper_body(size):
    import chopper
    shape = chopper.Chopper()
    v, t = solid.half_mesh(shape, shape.lo, shape.hi, 0.0120)

    def room(face, middle):
        w = np.ones(len(face))
        w[(face[:, 1] < -0.5) & (middle[:, 2] < 1.5)] = 0.6
        w[(np.abs(middle[:, 0]) < 0.80) & (middle[:, 2] < 1.04) & (middle[:, 2] > -1.2) & (face[:, 0] < -0.5)] = 0.5
        return w
    v, t, piece, uv, how = flow.lay_out(shape, v, t, size, room, soft=0.011)
    p = flow.bake(shape, v, t, piece, uv, how, size, dirt=0.15)
    v2, t2, region, source = flow.split_regions(shape, v, t, shape.regions)
    of = np.array([BODY, 0, 0, 0, LAMP_RIGHT, TAIL_LIGHTS])
    s = flow.corners(shape, v2, t2, flow.on_picture(how, piece[source], v2[t2]), of[region])
    where = lambda c: of[np.where((shape.regions(c) < 0).any(1), (shape.regions(c) < 0).argmax(1) + 1, 0)]
    fine = mesh.versions(s, [(8000 / len(t2), 0.0022)], 0.6, False)[0]
    print('    ', len(fine[1]) // 3, end=' -> ')
    fine = flow.finer(shape, fine, 0.30)
    glass = panes(how)
    made = []
    for k, s in enumerate([fine] + [flow.coarse(shape, v, t, how, c, e, where) for c, e in ((2200, 0.008), (520, 0.040))]):
        a = flow.both_halves(mesh.versions(s, [(1, 0)])[0])
        a[0][a[0][:, 12] == LAMP_RIGHT, 12] = LAMP_LEFT        # one lamp, in the middle
        made.append(join_lods(a, glass[k]))
    print('    Helicopter, body', [len(i) // 3 for _, i in made])
    return p, {}, {'bend': {'Helicopter': made}}


def join_lods(a, b): return np.vstack([a[0], b[0]]), np.concatenate([a[1], b[1] + len(a[0])])


def panes(how):
    """The windows, in three versions."""
    import chopper
    shape = chopper.Panes()
    v, t = solid.half_mesh(shape, (0.0, 0.45, -2.2), (0.9, 2.0, -0.7), 0.02)
    v, t, region, _ = flow.split_regions(shape, v, t, shape.regions)
    t = t[region == 1]
    used, back = np.unique(t, return_inverse=True)
    v, t = v[used], back.reshape(-1, 3)
    k = flow.choose_piece(how, v[t].astype(float))
    s = flow.corners(shape, v, t, flow.on_picture(how, k, v[t]), np.full(len(t), GLASS_FRONT))
    return [flow.both_halves(l) for l in mesh.versions(s, [(min(0.999, 900 / len(t)), 0.0015), (200 / len(t), 0.010), (60 / len(t), 0.05)], 0.6, False)]


def chopper_kit(size, get):
    import chopper
    made = chopper.parts() + [chopper.gearbox()]
    loose = [chopper.rotor_head(), chopper.blade('MainBlade', 4.5, 0.30, 0.225, 0.12), chopper.tail_rotor()]
    return bolted('Helicopter', [lambda p=p: p for p in made + loose], size, get, occluder(chopper.Chopper()), {p.name: GLASS_REAR if p.name == 'Display' else DARK for p in made},
                  {'Panel': 2.6, 'HeliSeats': 1.15, 'Mounts': 0.9, 'Skids': 0.5, 'TailGear': 0.6, 'RotorHead': 1.1, 'MainBlade': 0.45, 'TailRotor': 0.8, 'Display': 5.0}, tuple(p.name for p in loose), seed=71, shown=[('Display', 'map', (-0.315, 1.105, -1.2755), (1, 0, 0), (0, 1, 0), 0.28, 0.194)])
