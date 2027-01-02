"""Reads Radiance .hdr pictures."""
import numpy as np


def read(path):
    d = open(path, 'rb').read()
    p = d.index(b'\n\n') + 2
    e = d.index(b'\n', p)
    _, h, _, w = d[p:e].split()
    h, w, p = int(h), int(w), e + 1
    out = np.empty((h, w, 4), np.uint8)
    for y in range(h):
        if d[p] != 2 or d[p + 1] != 2: raise ValueError('old style of .hdr')
        p += 4
        for c in range(4):
            x = 0
            while x < w:
                n = d[p]
                if n > 128: out[y, x:x + n - 128, c] = d[p + 1]; x += n - 128; p += 2
                else: out[y, x:x + n, c] = np.frombuffer(d, np.uint8, n, p + 1); x += n; p += 1 + n
    f = np.ldexp(1.0, out[..., 3].astype(int) - 136)
    return (out[..., :3] * f[..., None]).astype(np.float32)
