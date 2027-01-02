"""The pictures of a textured model: colour, slope, and occlusion / roughness / metal."""
import os, sys
import numpy as np
from PIL import Image
from scipy import ndimage

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'textures'))
import vtex


def load(path, size, linear=False):
    """linear: numbers, not a colour. Returns (size, size, 3)."""
    im = Image.open(path)
    a = np.asarray(im.convert('RGB'), np.float32) / 255 if im.mode != 'I;16' else np.dstack([np.asarray(im, np.float32) / 65535] * 3)
    if not linear: a = vtex.to_linear(a)
    while a.shape[0] >= size * 2: a = vtex.half(a)
    if a.shape[0] != size: a = ndimage.zoom(a, (size / a.shape[0], size / a.shape[1], 1), order=1)
    return a


def grow(a, there, steps=12):
    """Spreads the edge of each island outward, so that blurring does not pull in the gap between them."""
    a, there = a.copy(), there.copy()
    i = ndimage.distance_transform_edt(~there, return_distances=False, return_indices=True)
    near = ndimage.binary_dilation(there, iterations=steps)
    out = a[i[0], i[1]]
    fill = a[there].mean(0) if there.any() else 0
    out[~near] = fill
    return out


def up(a, size):
    while a.shape[0] < size: a = ndimage.zoom(a, (2, 2) + (1,) * (a.ndim - 2), order=1)
    return a


def step(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


class Pictures:
    def __init__(self, size):
        self.size = size
        self.color = np.full((size, size, 3), 0.2, np.float32)
        self.alpha = np.ones((size, size), np.float32)
        self.normal = np.dstack([np.zeros((size, size)), np.zeros((size, size)), np.ones((size, size))]).astype(np.float32)
        self.rough = np.full((size, size), 0.6, np.float32)
        self.metal = np.zeros((size, size), np.float32)
        self.ao = np.ones((size, size), np.float32)
        self.cutout = False

    def levels(self):
        n = self.normal / np.maximum(np.linalg.norm(self.normal, axis=2, keepdims=True), 1e-6)
        normal, extra = vtex.normal_levels(n)
        color = vtex.color_levels(self.color, self.alpha, self.cutout)
        arm, out = np.dstack([self.ao, self.rough, self.metal]).astype(np.float32), []
        for k in range(len(normal)):
            r = np.sqrt(np.clip(arm[..., 1] ** 2 + extra[k] * 0.5, 0.003, 1))
            out.append(np.dstack([vtex.byte(arm[..., 0]), vtex.byte(r), vtex.byte(arm[..., 2]), np.full(r.shape, 255, np.uint8)]))
            if k + 1 < len(normal): arm = vtex.half(arm)
        return color, normal, out


def noise(size, name, get, repeat=1, seed=0):
    """A photographed smear or scratch picture as numbers 0..1, tiled."""
    a = load(get(name)['diff'], size, True)[..., 0]
    a = a if repeat == 1 else np.tile(a[::repeat, ::repeat], (repeat, repeat))[:size, :size]
    r = np.random.default_rng(seed)
    a = np.roll(a, tuple(r.integers(0, size, 2)), (0, 1))
    lo, hi = np.quantile(a, 0.02), np.quantile(a, 0.98)
    return np.clip((a - lo) / max(hi - lo, 1e-4), 0, 1)
