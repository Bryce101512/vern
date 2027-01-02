#!/usr/bin/env python3
"""The unevenness of smoke and clouds: a block of 64 x 64 x 64 points that repeats in every direction.

    python3 -I tools/textures/noise.py

Writes render/noise.vox: four numbers for each point, then the same at half the size, and so on.
  red    large lumps with smaller ones on them, like a cauliflower
  green  lumps half as large
  blue   lumps a quarter as large
  alpha  soft, without lumps: for wisps and for pushing the others about
Needs numpy and scipy.
"""
import os
import numpy as np
from scipy.spatial import cKDTree

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'app', 'src', 'main', 'cpp', 'render')
N = 64
at = (np.stack(np.meshgrid(*[np.arange(N)] * 3, indexing='ij'), -1).reshape(-1, 3) + 0.5) / N  # z, y, x


def lumps(cells, seed):
    """1 in the middle of each lump, falling to 0 between them."""
    rng = np.random.default_rng(seed)
    g = np.stack(np.meshgrid(*[np.arange(cells)] * 3, indexing='ij'), -1).reshape(-1, 3)
    p = ((g + rng.random(g.shape)) / cells) % 1.0
    d, _ = cKDTree(p, boxsize=1.0).query(at)
    return np.clip(1 - d * cells, 0, 1).reshape(N, N, N)


def soft(cells, seed):
    """Gradient noise, -1 to 1."""
    rng = np.random.default_rng(seed)
    g = rng.normal(size=(cells,) * 3 + (3,)); g /= np.linalg.norm(g, axis=-1, keepdims=True)
    q = at * cells; i = np.floor(q).astype(int); f = q - i
    u = f * f * f * (f * (f * 6 - 15) + 10)
    total = 0
    for c in np.ndindex(2, 2, 2):
        k = (i + c) % cells
        w = np.prod(np.where(np.array(c) == 1, u, 1 - u), axis=1)
        total = total + w * (g[k[:, 0], k[:, 1], k[:, 2]] * (f - c)).sum(1)
    return (total * 1.5).reshape(N, N, N)


def even(a):
    """Spread so that every value is as common as any other: shaders can then count on the range."""
    order = np.argsort(a.reshape(-1), kind='stable'); out = np.empty(a.size); out[order] = (np.arange(a.size) + 0.5) / a.size
    return out.reshape(a.shape)


def main():
    w = {c: lumps(c, 10 + c) for c in (3, 6, 8, 12, 16, 24, 32)}
    p = soft(3, 1) + 0.5 * soft(6, 2) + 0.25 * soft(12, 3)
    red = 0.62 * w[3] + 0.26 * w[6] + 0.12 * w[12] + 0.16 * p
    green = 0.65 * w[6] + 0.25 * w[12] + 0.10 * w[24]
    blue = 0.65 * w[12] + 0.35 * w[24]
    alpha = soft(4, 5) + 0.5 * soft(8, 6) + 0.25 * soft(16, 7)
    a = np.stack([0.35 * even(c) + 0.65 * np.clip((c - c.mean()) / (c.std() * 4.4) + 0.5, 0, 1) for c in (red, green, blue, alpha)], -1)
    with open(os.path.join(OUT, 'noise.vox'), 'wb') as f:
        while True:
            f.write(np.clip(np.rint(a * 255), 0, 255).astype(np.uint8).tobytes())
            if a.shape[0] == 1: break
            a = a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2, a.shape[2] // 2, 2, 4).mean((1, 3, 5))
    print('noise.vox', os.path.getsize(os.path.join(OUT, 'noise.vox')))


if __name__ == '__main__': main()
