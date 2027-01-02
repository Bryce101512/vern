"""The surfaces the city, its props and everybody's gear are covered with.

Photographed materials from Poly Haven and ambientCG, both public domain
(CC0); see README.md for how to fetch them. Each becomes one layer of
render/surfaces_color.vtex (colour, roughness) and render/surfaces_normal.vtex.
Writes render/skins.h, which tells the map how large each one really is.
"""
import os, sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vtex

SIZE = 1024

# name, source, metres across, colour strength left, average brightness (None: as photographed), bumps, whether the map tints it
SKINS = [
    ('Asphalt', 'Asphalt020L', 3.4, 0.45, 0.105, 1.0, 0),
    ('CrackedAsphalt', 'Asphalt021', 3.1, 0.45, 0.115, 1.0, 0),
    ('Pavement', 'concrete_tiles_02', 1.9, 0.7, 0.19, 1.0, 0),
    ('Concrete', 'Concrete017', 3.2, 0.5, 0.34, 1.0, 1),
    ('ConcretePanels', 'Concrete008', 3.6, 0.45, 0.38, 1.0, 1),
    ('RedBrick', 'Bricks059', 1.25, 0.85, 0.17, 1.0, 1),
    ('DarkBrick', 'Bricks058', 1.25, 0.6, 0.060, 1.0, 1),
    ('Limestone', 'Bricks093', 2.4, 0.55, 0.46, 1.0, 1),
    ('WhiteBrick', 'Bricks060', 1.25, 0.5, 0.58, 1.0, 1),
    ('Plaster', 'PaintedPlaster017', 2.2, 0.4, 0.60, 0.8, 1),
    ('GreyPanels', 'Tiles039', 4.8, 0.4, 0.34, 1.0, 1),
    ('WhitePanels', 'Tiles036', 4.8, 0.4, 0.62, 1.0, 1),
    ('Roofing', 'tarred_gravel', 2.0, 0.8, 0.055, 1.0, 1),
    ('RoofTiles', 'roof_tiles_14', 3.0, 0.8, 0.13, 1.0, 1),
    ('Slates', 'grey_roof_01', 2.9, 0.9, 0.12, 1.0, 1),
    ('Corrugated', 'CorrugatedSteel007A', 2.0, 0.0, 0.42, 1.0, 1),
    ('Container', 'CorrugatedSteel006A', 2.3, 0.0, 0.42, 1.0, 1),
    ('PaintedMetal', 'Metal055A', 0.9, 0.0, 0.42, 1.0, 1),   # made below: clean paint with a few smears
    ('Curtain', 'Metal055A', 1.6, 0.0, 0.42, 1.0, 1),        # dark metal between the panes of an office tower
    ('Grass', 'Grass001', 1.7, 0.72, 0.085, 1.0, 1),
    ('DryGrass', 'Grass004', 1.9, 0.62, 0.15, 1.0, 1),
    ('Dirt', 'brown_mud_02', 2.6, 0.9, 0.11, 1.0, 1),
    ('Gravel', 'gravel_floor_02', 1.5, 0.8, 0.30, 1.0, 1),
    ('WoodFloor', 'wood_floor', 1.7, 0.8, 0.17, 1.0, 1),
    ('Planks', 'ash_veneer', 1.5, 0.7, 0.30, 1.0, 1),
    ('OldPlanks', 'wood_planks_dirt', 1.6, 0.7, 0.15, 1.0, 1),
    ('Burlap', 'hessian_230', 0.30, 0.6, 0.26, 1.0, 1),
    ('Bark', 'pine_bark', 1.0, 0.45, 0.13, 1.0, 1),
    ('Shutter', 'CorrugatedSteel009', 1.4, 0.0, 0.30, 1.0, 1),
    ('Tread', 'metal_plate', 0.8, 0.4, 0.22, 1.0, 1),
    ('Cloth', 'Fabric030', 0.16, 0.0, 0.42, 1.0, 1),
    ('Canvas', 'Fabric061', 0.075, 0.0, 0.42, 1.0, 1),
    ('Leather', 'Leather026', 0.20, 0.0, 0.42, 1.0, 1),
    ('Grime', 'SurfaceImperfections014', 2.3, 0.0, 0.50, 0.0, 1),
    ('Streaks', 'SurfaceImperfections003', 2.6, 0.0, 0.50, 0.0, 1),
    ('Apron', 'hangar_concrete_floor', 4.0, 0.4, 0.30, 1.0, 1),
]


def picture(path):
    im = Image.open(path)
    im = im.convert('RGB') if im.mode != 'L' else im
    if im.width != im.height or im.width % SIZE: im = im.resize((SIZE, SIZE), Image.LANCZOS)
    a = np.asarray(im, np.float32) / 255
    if a.ndim == 2: a = np.dstack([a] * 3)
    while a.shape[0] > SIZE: a = vtex.half(a)
    return a


def spread(m, lo=0.02, hi=0.98):
    a, b = np.quantile(m, lo), np.quantile(m, hi)
    return np.clip((m - a) / max(b - a, 1e-4), 0, 1)


def skin(get, name, source, size, keep, bright, bumps, tinted):
    g = get(source)
    color = vtex.to_linear(picture(g['diff']))
    grey = color @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    color = grey[..., None] + (color - grey[..., None]) * keep
    if name in ('Grime', 'Streaks'):
        color = np.dstack([spread(np.sqrt(grey))] * 3)
    if name == 'Container': color = color ** 1.0
    if 'arm' in g:
        arm = picture(g['arm'])
        ao, rough = arm[..., 0], arm[..., 1]
    else:
        rough = picture(g['rough'])[..., 0] if 'rough' in g else np.full((SIZE, SIZE), 0.7, np.float32)
        ao = picture(g['ao'])[..., 0] if 'ao' in g else np.ones((SIZE, SIZE), np.float32)
    if name in ('Grass', 'DryGrass'): rough = 0.55 + 0.4 * rough
    color = color * (0.35 + 0.65 * ao)[..., None]
    if bright is not None: color *= bright / max(float((color @ np.array([0.2126, 0.7152, 0.0722], np.float32)).mean()), 1e-4)
    if name in ('PaintedMetal', 'Curtain'):
        smear = spread(picture(g['rough'])[..., 0])
        color = np.dstack([bright * (1 + 0.05 * (smear - 0.5))] * 3).astype(np.float32)
        rough = (0.42 if name == 'PaintedMetal' else 0.30) + 0.16 * (smear - 0.5)
        h = np.random.default_rng(5).normal(0, 1, (SIZE, SIZE))
        f = np.fft.fftfreq(SIZE)
        k = np.exp(-((f[:, None] ** 2 + f[None, :] ** 2) * (2 * np.pi * 3.2) ** 2) / 2)
        h = np.real(np.fft.ifft2(np.fft.fft2(h) * k)); h *= 0.022 / h.std()   # paint is never quite flat
        n = np.dstack([np.roll(h, 1, 1) - np.roll(h, -1, 1), np.roll(h, -1, 0) - np.roll(h, 1, 0), np.ones_like(h)]).astype(np.float32)
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        return finish(color, rough, n)
    color = np.clip(color, 0, 1)
    n = picture(g['nor_gl']) * 2 - 1 if 'nor_gl' in g and bumps else np.dstack([np.zeros((SIZE, SIZE)), np.zeros((SIZE, SIZE)), np.ones((SIZE, SIZE))]).astype(np.float32)
    n[..., :2] *= bumps
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return finish(color, rough, n)


def finish(color, rough, n):
    """All the smaller versions, and what the surface is like on average."""
    normal, extra = vtex.normal_levels(n)
    # Far away the bumps blur together: what is left of them makes the surface duller instead.
    c, r, out = color, rough, []
    for k in range(len(normal)):
        out.append(np.dstack([vtex.byte(vtex.to_srgb(c)), vtex.byte(np.sqrt(np.clip(r * r + extra[k] * 0.6, 0.02, 1)))]))
        if k + 1 < len(normal): c, r = vtex.half(c), vtex.half(r)
    return out, normal, color.reshape(-1, 3).mean(0), float(rough.mean())


def main(where, plain, get, notes_only=False):
    colors, normals, notes = [], [], []
    for s in SKINS:
        c, n, mean, rough = skin(get, *s)
        colors.append(c); normals.append(n); notes.append((s, mean, rough))
        print('  %-16s %-26s mean %.3f %.3f %.3f  roughness %.2f' % (s[0], s[1], *mean, rough))
    if not notes_only: vtex.write(where + '/surfaces_color.vtex', plain + '/surfaces_color.vtex', vtex.COLOR, colors)
    if not notes_only: vtex.write(where + '/surfaces_normal.vtex', plain + '/surfaces_normal.vtex', vtex.NORMAL, normals)
    with open(where + '/skins.h', 'w') as f:
        f.write('// Written by tools/textures/surfaces.py. The photographed surfaces, and how many metres each covers.\n#pragma once\n\n#include <cstdint>\n\nnamespace vern {\n\nenum class Skin : uint8_t {\n')
        for (s, mean, rough) in notes: f.write('    %s,\n' % s[0])
        f.write('    Count\n};\n\ninline constexpr float kSkinSize[] = {%s};\n// Their average colour, linear.\ninline constexpr float kSkinMean[][3] = {%s};\n\n}  // namespace vern\n' % (', '.join('%gf' % s[0][2] if '.' in '%g' % s[0][2] else '%g.0f' % s[0][2] for s in notes), ', '.join('{%.4gf, %.4gf, %.4gf}' % tuple(m) for _, m, _ in notes)))


if __name__ == '__main__':
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, here + '/../fetch')
    import gettex
    args = [a for a in sys.argv[1:] if a != '--notes']
    main(here + '/../../app/src/main/cpp/render', args[0] if args else '/home/claude/work/plain', lambda n: gettex.get(n, '1k'), '--notes' in sys.argv)
