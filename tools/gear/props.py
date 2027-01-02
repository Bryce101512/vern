"""Street furniture: Poly Haven's photographed objects (CC0), a few to a picture."""
import glob, os
import numpy as np
from scipy import ndimage

import read_gltf
from mesh import Soup, soup
from paint import Pictures, load

GET = os.environ.get('GEAR_SOURCES', '/home/claude/cc0/get') + '/ph/'


def photo(name, size, parts=None, leave=('glass',), turn=0.0, flat=False, tint=(1, 1, 1), clean=0.0):
    """One object, standing on the ground with its middle at the origin; and its three pictures."""
    m, image, j = read_gltf.load(glob.glob(GET + name + '/*.gltf')[0])
    m = [x for x in m if (parts is None or x['name'] in parts) and not any(l in x['mat'].get('name', '') for l in leave)]
    s = sum((soup(x) for x in m[1:]), soup(m[0]))
    lo, hi = s.pos.min(0), s.pos.max(0)
    s = s.moved([-(lo[0] + hi[0]) / 2, 0 if not flat else -(lo[1] + hi[1]) / 2, -(lo[2] + hi[2]) / 2])
    if turn:
        c, k = np.cos(turn), np.sin(turn)
        s = s.turned([[c, 0, k], [0, 1, 0], [-k, 0, c]])
    mat = m[0]['mat']
    pbr = mat['pbrMetallicRoughness']
    p = Pictures(size)
    p.color = load(image(pbr['baseColorTexture']), size) * np.asarray(tint, np.float32)
    if 'metallicRoughnessTexture' in pbr:
        arm = load(image(pbr['metallicRoughnessTexture']), size, True)
        p.ao, p.rough, p.metal = arm[..., 0], arm[..., 1], arm[..., 2]
    if 'normalTexture' in mat: p.normal = load(image(mat['normalTexture']), size, True) * 2 - 1
    if clean:  # years off its age: stains and rust give way to the colour around them
        wide = ndimage.median_filter(p.color[::8, ::8], size=(size // 64 + 1, size // 64 + 1, 1))
        wide = ndimage.zoom(wide, (8, 8, 1), order=1)[:size, :size]
        grey = lambda a: a @ np.array([0.21, 0.72, 0.07], np.float32)
        odd = np.abs(p.color - wide).sum(2) / (grey(wide) * 2 + 0.03)
        k = np.clip(odd * 1.6, 0, 1)[..., None] * clean
        light = np.clip(grey(p.color) / np.maximum(grey(wide), 0.01), 0, 1.5)[..., None]
        p.color = p.color * (1 - k) + wide * (0.82 + 0.18 * light) * k
        p.rough = p.rough * (1 - k[..., 0] * 0.5) + np.median(p.rough) * k[..., 0] * 0.5
    return p, s


def together(size, things):
    """things: up to four (name, arguments of photo()), each in a quarter of the picture."""
    if len(things) == 1:
        n, a = things[0]
        p, s = photo(a.pop('of', n), size, **a)
        return p, {n: s}
    half, whole, out = size // 2, Pictures(size), {}
    for k, (n, a) in enumerate(things):
        p, s = photo(a.pop('of', n), half, **a)
        x, y = (k % 2) * half, (k // 2) * half
        for what in ('color', 'normal', 'rough', 'metal', 'ao'): getattr(whole, what)[y:y + half, x:x + half] = getattr(p, what)
        uv = np.clip(s.uv, 0.004, 0.996)
        s.uv = np.stack([(uv[:, 0] + k % 2) / 2, 1 - ((1 - uv[:, 1]) + k // 2) / 2], 1)
        out[n] = s
    return whole, out
