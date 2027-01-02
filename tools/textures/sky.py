"""The sky at four hours of the day, and the light it throws on everything.

Photographed skies from Poly Haven (CC0). Writes, into app/src/main/cpp/render:
  sky.vtex     what you see when you look up: one picture per hour, zenith at the top, horizon at the bottom
  around.vtex  what shiny things mirror: six small faces per hour, blurrier on every level
  sky_light.h  direction and colour of the sun or moon, and the soft light from everywhere else
"""
import os, struct, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hdr, vtex

LUM = np.array([0.2126, 0.7152, 0.0722], np.float32)
# picture, toward the sun (x, z), its height in degrees, its light, how bright the sky is on average, tint of the sky, ground, exposure, haze
HOURS = [
    ('Morning', 'rocky_ridge', (0.50, 0.86), 20, (3.3, 2.45, 1.65), 0.60, (1.04, 0.98, 0.93), 0.64, 0.65),
    ('Day', 'kloofendal_43d_clear', (0.60, 0.50), 43, (3.45, 3.15, 2.75), 0.70, (1.0, 1.0, 1.0), 0.60, 0.40),
    ('Evening', 'belfast_sunset', (-0.34, -0.94), 15, (3.2, 1.75, 0.85), 0.48, (1.10, 0.95, 0.92), 0.70, 0.70),
    ('Night', 'kloppenheim_02', (-0.55, -0.62), 40, (0.060, 0.072, 0.095), 0.0165, (0.62, 0.80, 1.25), 0.80, 1.0),
]
RANGE = 4.0  # the brightest a sky picture holds, next to an average of about one


def sun_of(a):
    lum = a[:a.shape[0] // 2] @ LUM
    k = np.unravel_index(lum.argmax(), lum.shape)
    return (k[1] + 0.5) / a.shape[1]


def column(x, z): return (np.arctan2(x, -z) / (2 * np.pi) + 0.5) % 1.0


def look(pano, d):
    """Colour of a whole panorama in directions d (..., 3), between pixels."""
    h, w = pano.shape[:2]
    u = column(d[..., 0], d[..., 2]) * w - 0.5
    v = np.arccos(np.clip(d[..., 1], -1, 1)) / np.pi * h - 0.5
    x, y = np.floor(u).astype(int), np.floor(v).astype(int)
    fx, fy = (u - x)[..., None], (v - y)[..., None]
    at = lambda i, j: pano[np.clip(j, 0, h - 1), i % w]
    return (at(x, y) * (1 - fx) + at(x + 1, y) * fx) * (1 - fy) + (at(x, y + 1) * (1 - fx) + at(x + 1, y + 1) * fx) * fy


def directions(h, w):
    t = (np.arange(h) + 0.5) / h * np.pi
    p = ((np.arange(w) + 0.5) / w - 0.5) * 2 * np.pi
    s = np.sin(t)[:, None]
    return np.stack([s * np.sin(p), np.broadcast_to(np.cos(t)[:, None], (h, w)), -s * np.cos(p)], -1).astype(np.float32)


def face(k, n):
    """Directions through the texels of one side of a cube, in Vulkan's order."""
    c = (np.arange(n) + 0.5) / n * 2 - 1
    s, t = np.meshgrid(c, c)
    o = np.ones_like(s)
    d = [(o, -t, -s), (-o, -t, s), (s, o, t), (s, -o, -t), (s, -t, o), (-s, -t, -o)][k]
    d = np.stack(d, -1)
    return (d / np.linalg.norm(d, axis=-1, keepdims=True)).astype(np.float32)


def town(seed, w, h):
    """Rooftops around the horizon: how high they reach in each direction, and a window here and there."""
    r = np.random.default_rng(seed)
    top, x = np.zeros(w), 0
    shade = np.zeros((w, 3))
    while x < w:
        n = int(r.integers(w // 90, w // 28))
        top[x:x + n] = r.uniform(7, 30) if r.random() < 0.85 else r.uniform(0, 4)
        shade[x:x + n] = np.array([0.26, 0.21, 0.17]) * r.uniform(0.6, 1.5) * (1 + r.uniform(-0.12, 0.12, 3))
        x += n
    return top, shade


def blurred(pano_levels, n, rough, count=192):
    """One level of the mirror cube: what a surface this dull shows."""
    a = rough * rough
    i = np.arange(count)
    u = (i + 0.5) / count
    v = (i * 0.6180339887) % 1.0
    cos = np.sqrt((1 - u) / (1 + (a * a - 1) * u))
    sin = np.sqrt(np.maximum(0, 1 - cos * cos))
    hx, hy = sin * np.cos(2 * np.pi * v), sin * np.sin(2 * np.pi * v)
    lx, ly, lz = 2 * cos * hx, 2 * cos * hy, 2 * cos * cos - 1
    keep = lz > 0.01
    lx, ly, lz = lx[keep], ly[keep], lz[keep]
    level = min(len(pano_levels) - 1, max(0, int(np.log2(max(1.0, pano_levels[0].shape[0] / np.pi * a * 1.3)))))
    pano, out = pano_levels[level], []
    for k in range(6):
        d = face(k, n)
        ref = np.where(np.abs(d[..., 1:2]) < 0.95, np.array([0, 1, 0], np.float32), np.array([1, 0, 0], np.float32))
        t = np.cross(ref, d); t /= np.linalg.norm(t, axis=-1, keepdims=True)
        b = np.cross(d, t)
        total = np.zeros(d.shape, np.float32)
        for x, y, z in zip(lx, ly, lz): total += look(pano, t * x + b * y + d * z) * z
        out.append(total / lz.sum())
    return out


def soft_light(pano):
    """Nine numbers per colour: the light a matt surface collects, whichever way it faces."""
    h, w = pano.shape[:2]
    d = directions(h, w)
    area = np.sin((np.arange(h) + 0.5) / h * np.pi)[:, None] * (np.pi / h) * (2 * np.pi / w)
    x, y, z = d[..., 0], d[..., 1], d[..., 2]
    basis = [0.282095 + 0 * x, 0.488603 * y, 0.488603 * z, 0.488603 * x, 1.092548 * x * y, 1.092548 * y * z, 0.315392 * (3 * y * y - 1), 1.092548 * x * z, 0.546274 * (x * x - z * z)]
    spread = [1, 2 / 3, 2 / 3, 2 / 3, 0.25, 0.25, 0.25, 0.25, 0.25]
    return [(pano * (b * area)[..., None]).sum((0, 1)) * s for b, s in zip(basis, spread)], [(0.282095,)]


def main(source, where, plain):
    skies, around, lines = [], [], []
    for k, (name, file, toward, height, sun, bright, tint, exposure, haze) in enumerate(HOURS):
        a = hdr.read(source + '/' + file + '.hdr') * np.array(tint, np.float32)
        h, w = a.shape[:2]
        x, z = np.array(toward) / np.hypot(*toward)
        a = np.roll(a, int(round((column(x, z) - sun_of(a)) * w)), axis=1)
        sky = a[:h // 2]
        # The sun itself is added by the game, so that it can cast shadows.
        weight = np.cos((np.arange(h // 2) + 0.5) / h * np.pi)[:, None] * np.sin((np.arange(h // 2) + 0.5) / h * np.pi)[:, None]
        lum = sky @ LUM
        cap = np.median(lum) * 9
        calm = sky * np.minimum(1, cap / np.maximum(lum, 1e-9))[..., None]
        gain = bright / float(((calm @ LUM) * weight).sum() / (weight.sum() * w))
        calm = calm * gain
        blur = vtex.half(vtex.half(calm))
        blur = np.repeat(np.repeat(blur, 4, 0), 4, 1)
        for _ in range(2): blur = (blur + np.roll(blur, 2, 1) + np.roll(blur, -2, 1) + np.vstack([blur[2:], blur[-2:]]) + np.vstack([blur[:2], blur[:-2]])) / 5
        crisp = np.clip(calm + (calm - blur) * 0.55, calm * 0.6, calm * 1.6)
        scale = RANGE * max(bright, 0.05)
        skies.append([np.dstack([vtex.byte(vtex.to_srgb(crisp / scale)), np.full(crisp.shape[:2], 255, np.uint8)])])
        # Everything else that shines back: ground in half shadow, and the houses around.
        light = np.array([x * np.cos(np.radians(height)), np.sin(np.radians(height)), z * np.cos(np.radians(height))])
        small = vtex.half(vtex.half(calm))  # 512 across
        sh, sw = small.shape[:2]
        above = small[:int(sh * 0.9)].mean((0, 1))
        ground = np.array([0.155, 0.15, 0.14]) * (np.array(sun) * light[1] * 0.55 + above)
        pano = np.vstack([small, np.broadcast_to(ground, small.shape)]).astype(np.float32)
        pano[sh:] *= (0.55 + 0.45 * np.linspace(0, 1, sh) ** 0.5)[:, None, None]  # darker at the foot of the walls
        top, shade = town(11, sw, sh)
        d = directions(2 * sh, sw)
        up = np.degrees(np.arcsin(np.clip(d[..., 1], -1, 1)))
        wall = (up < top) & (up > -12)
        out = np.stack([-d[sh, :, 0], np.zeros(sw), -d[sh, :, 2]], -1)  # walls face us
        facing = np.maximum(out @ light, 0)
        glow = shade * (np.array(sun) * facing[:, None] * 0.7 + above * 0.55)
        pane = ((np.arange(sw) % 5 < 3) & True)[None, :] & ((up * 1.0) % 3.2 < 1.9)
        mirror = above * 0.5
        pano = np.where(wall[..., None], np.where(pane[..., None], glow * 0.35 + mirror * 0.25, glow), pano).astype(np.float32)
        levels = [pano]
        while levels[-1].shape[0] > 4: levels.append(vtex.half(levels[-1]))
        coefficients, _ = soft_light(levels[1])
        n, faces = 128, [[] for _ in range(6)]
        for level in range(6):
            r = level / 5
            pictures = [look(levels[0] if n >= 128 else levels[1], face(f, n)) for f in range(6)] if level == 0 else blurred(levels, n, r, 96 if n > 32 else 256)
            for f in range(6): faces[f].append(np.dstack([vtex.byte(vtex.to_srgb(pictures[f] / scale)), np.full((n, n), 255, np.uint8)]))
            n //= 2
        around += faces
        horizon = small[int(sh * 0.93):].mean((0, 1))
        num = lambda v: '{%s}' % ', '.join('%.5gf' % q if ('.' in '%.5g' % q or 'e' in '%.5g' % q) else '%.5g.0f' % q for q in v)
        lines.append('    {"%s", %s, %s, %s, %s, %s,\n     {%s}},\n' % (name, num(light), num(sun), num([scale])[1:-1], num(horizon), num([haze])[1:-1] + ', ' + num([exposure])[1:-1], ', '.join(num(c) for c in coefficients)))
        print(name, 'sky average %.3f' % bright, 'horizon', horizon.round(3), 'ground', ground.round(3), 'up', (coefficients[0] * 0.282095 + coefficients[1] * 0.488603 + coefficients[6] * 0.630784).round(3), 'down', (coefficients[0] * 0.282095 - coefficients[1] * 0.488603 + coefficients[6] * 0.630784).round(3))
    vtex.write(where + '/sky.vtex', plain + '/sky.vtex', vtex.COLOR, skies, 6, 90)
    # The mirrored surroundings are small and smooth, so they stay as plain pixels.
    with open(where + '/around.vtex', 'wb') as f, open(plain + '/around.vtex', 'wb') as g:
        for t in (f, g):
            t.write(struct.pack('<4s7i', b'VTEX', 1, 1, 1, 128, 128, len(around), 6))
            for l in around:
                for p in l: t.write(p.tobytes())
    with open(where + '/sky_light.h', 'w') as f:
        f.write('// Written by tools/textures/sky.py: the light at each hour, measured from photographs of the sky.\n#pragma once\n\n#include "../core/math.h"\n\nnamespace vern {\n\n'
                'struct SkyLight {\n    const char* name;\n    Vec3 toward;     // the sun, or the moon\n    Vec3 sun;        // its colour and strength\n    float range;     // what a full white in the sky pictures stands for\n    Vec3 horizon;\n    float haze;\n    float exposure;  // of the camera\n    Vec3 soft[9];    // light from everywhere else, for a surface facing any way (spherical harmonics)\n};\n\n'
                'inline constexpr SkyLight kSkyLight[] = {\n' + ''.join(lines) + '};\n\n}  // namespace vern\n')


if __name__ == '__main__':
    here = os.path.dirname(os.path.abspath(__file__))
    main(os.environ.get('SKIES', '/home/claude/cc0/hdr'), here + '/../../app/src/main/cpp/render', sys.argv[1] if len(sys.argv) > 1 else '/home/claude/work/plain')
