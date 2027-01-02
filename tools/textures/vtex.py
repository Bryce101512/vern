"""Packs pictures into the texture files the game embeds (render/*.vtex).

A file holds one array of equally large pictures with all their smaller
versions: `VTEX`, version, format, block, width, height, layers, levels, then
the levels of every layer, largest first. The same call also writes a second
file with plain pixels, for computers whose graphics driver cannot read ASTC.
"""
import os, struct, subprocess, tempfile
import numpy as np

COLOR, NORMAL, NUMBERS = 0, 1, 2
SQUEEZE = os.environ.get('SQUEEZE', '/home/claude/work/imp/squeeze')


def to_linear(c):
    c = np.asarray(c, np.float32)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(np.asarray(c, np.float32), 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.maximum(c, 1e-9) ** (1 / 2.4) - 0.055)


def half(a):
    h, w = a.shape[:2]
    if w > 1: a = (a[:, 0::2] + a[:, 1::2]) * 0.5
    if h > 1: a = (a[0::2] + a[1::2]) * 0.5
    return a


def byte(a):
    return np.clip(np.rint(np.asarray(a) * 255), 0, 255).astype(np.uint8)


def color_levels(rgb, alpha, cutout=False, levels=None):
    """rgb linear 0..1, alpha = roughness or coverage. Returns RGBA8 pictures."""
    out, a = [], np.asarray(alpha, np.float32)
    c = np.asarray(rgb, np.float32)
    cover = (a > 0.5).mean() if cutout else None
    if cutout:  # average only what is really there
        w = np.maximum(a, 1e-4)[..., None]
        p = c * w
    n = levels or int(np.log2(max(c.shape[:2]))) + 1
    for k in range(n):
        show = p / np.maximum(a, 1e-4)[..., None] if cutout else c
        t = a
        if cutout and k and cover > 0:  # leaves must not thin out with distance
            lo, hi = 0.25, 4.0
            for _ in range(16):
                m = (lo * hi) ** 0.5
                if (a * m > 0.5).mean() > cover: hi = m
                else: lo = m
            t = np.clip(a * hi, 0, 1)
        out.append(np.dstack([byte(to_srgb(show)), byte(t)]))
        if k + 1 < n:
            if cutout: p = half(p)
            else: c = half(c)
            a = half(a)
    return out


def normal_levels(n, rough=None, levels=None):
    """n: unit vectors (h, w, 3). Returns RGBA8 pictures with x, y; and how much each level's roughness must grow."""
    out, c = [], np.asarray(n, np.float32)
    extra = []
    for k in range(levels or int(np.log2(max(c.shape[:2]))) + 1):
        l = np.linalg.norm(c, axis=2, keepdims=True)
        u = c / np.maximum(l, 1e-6)
        out.append(np.dstack([byte(u[..., 0] * 0.5 + 0.5), byte(u[..., 1] * 0.5 + 0.5), np.zeros(u.shape[:2], np.uint8), np.full(u.shape[:2], 255, np.uint8)]))
        extra.append(np.clip((1 - l[..., 0]) / np.maximum(l[..., 0], 0.2), 0, 1))
        c = half(c)
    return out, extra


def number_levels(a, levels=None):
    out, c = [], np.asarray(a, np.float32)
    for k in range(levels or int(np.log2(max(c.shape[:2]))) + 1):
        out.append(byte(c))
        c = half(c)
    return out


def squeeze(jobs, quality=60):
    with tempfile.TemporaryDirectory() as d:
        with open(d + '/j', 'wb') as f:
            f.write(struct.pack('<i', len(jobs)))
            for p, kind, block in jobs: f.write(struct.pack('<4i', p.shape[1], p.shape[0], kind, block))
            for p, kind, block in jobs: f.write(p.tobytes())
        subprocess.run([SQUEEZE, d + '/j', d + '/b', d + '/p', str(quality)], check=True)
        blocks, pixels, out, a, b = open(d + '/b', 'rb').read(), open(d + '/p', 'rb').read(), [], 0, 0
        for p, kind, block in jobs:
            n = ((p.shape[1] + block - 1) // block) * ((p.shape[0] + block - 1) // block) * 16
            m = p.shape[0] * p.shape[1] * 4
            out.append((blocks[a:a + n], pixels[b:b + m]))
            a += n; b += m
        return out


def write(path, plain, kind, layers, block=6, quality=60):
    """layers: list of lists of RGBA8 levels."""
    h, w = layers[0][0].shape[:2]
    n = len(layers[0])
    assert all(len(l) == n and l[0].shape == (h, w, 4) for l in layers)
    done = squeeze([(p, kind, block) for l in layers for p in l], quality)
    head = lambda form, b: struct.pack('<4s7i', b'VTEX', 1, form, b, w, h, len(layers), n)
    with open(path, 'wb') as f:
        f.write(head(1 if kind == COLOR else 0, block))
        for blocks, _ in done: f.write(blocks)
    with open(plain, 'wb') as f:
        f.write(head(1 if kind == COLOR else 0, 1))
        for _, pixels in done: f.write(pixels)
    print('%s: %d x %d, %d layers, %d levels, %.1f MB' % (os.path.basename(path), w, h, len(layers), n, os.path.getsize(path) / 1e6))
