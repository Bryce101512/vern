#!/usr/bin/env python3
"""Makes every detailed model in VERN. Run it after changing anything in this folder:

    python3 tools/models/build.py            # needs numpy and g++

It writes render/models.bin (meshes, in three versions each) and render/model_names.h.
"""
import ctypes, importlib, os, struct, subprocess, sys, tempfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'app', 'src', 'main', 'cpp', 'render')
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import kit

MAKERS = ['tank', 'parts']
# The guns, grenades and what fits on guns are painted and written by tools/gear; here only their lenses.
ELSEWHERE = lambda name: name.startswith('Part') and not name.endswith('Glass')


def baker():
    lib = os.path.join(tempfile.gettempdir(), 'vern_bake.so')
    src = os.path.join(HERE, 'bake.cpp')
    if not os.path.exists(lib) or os.path.getmtime(lib) < os.path.getmtime(src):
        subprocess.check_call(['g++', '-O3', '-march=native', '-ffast-math', '-std=c++20', '-shared', '-fPIC', '-pthread', src, '-o', lib])
    dll = ctypes.CDLL(lib); b = dll.bake
    f = np.ctypeslib.ndpointer(np.float32, flags='C')
    b.argtypes = [f, f, ctypes.c_int, f, ctypes.c_int, ctypes.c_float, ctypes.c_int, f]
    c = dll.coarsen; c.restype = ctypes.c_int
    c.argtypes = [f, ctypes.c_int, np.ctypeslib.ndpointer(np.int32, flags='C'), ctypes.c_int, np.ctypeslib.ndpointer(np.uint8, flags='C'), ctypes.c_int]
    return b, c


def main():
    bake, coarsen = baker()
    makers = [importlib.import_module(m) for m in MAKERS]
    names, lods = [], []
    for lod in range(3):
        kit.LOD = lod
        made = {}
        for m in makers:
            parts = [p for p in m.make() if not ELSEWHERE(p.name)]
            for p in parts: made[p.name] = p
            if lod < 2:
                for group in [[n for n in g if n in made] for g in getattr(m, 'TOGETHER', [[p.name] for p in parts])]:
                    if not group: continue  # these darken each other
                    solid = {n: made[n].arrays() for n in group if made[n].n}
                    tri = np.concatenate([P[T].reshape(-1, 9) for P, N, C, S, T in solid.values()]).astype(np.float32)
                    for n, (P, N, C, S, T) in solid.items():
                        out = np.zeros(len(P), np.float32)
                        bake(P.astype(np.float32).ravel(), N[:, :3].astype(np.float32).ravel(), len(P), tri.ravel(), len(tri), made[n].ao, 64 if lod == 0 else 32, out)
                        made[n].shade = out
        names = list(made)
        lods.append(made)
    verts, idx, ranges, info = [], [], [], []
    nv = ni = 0
    dtype = np.dtype([('p', '<f4', 3), ('n', 'i1', 4), ('c', 'u1', 4), ('s', 'u1', 4)])
    def pack(P, N, C, S, more=None):
        v = np.zeros(len(P), dtype if more is None else np.dtype(dtype.descr + [('b', 'u1', 4), ('w', 'u1', 4)]))
        v['p'] = P; v['n'] = np.clip(np.round(N * 127), -127, 127)
        v['c'] = np.round(np.c_[np.sqrt(np.clip(C[:, :3], 0, 1)), np.clip(C[:, 3], 0, 1)] * 255)
        v['s'] = np.round(np.c_[np.clip(S[:, 0], 0, 1) * 255, S[:, 1], np.clip(S[:, 2], 0, 1) * 255, np.zeros(len(P))])
        if more is not None:
            w = np.round(more[1] * 255).astype(int); w[:, 0] += 255 - w.sum(1); v['b'] = more[0]; v['w'] = w
        return v
    def tidy(v, T):
        u, back = np.unique(v, return_inverse=True); T = back.ravel()[T]; T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 2] != T[:, 0])]
        return u, T[np.lexsort((T.max(1) // 64, T.min(1) // 32))]
    for n in names:
        for lod in range(3):
            p = lods[lod].get(n)
            if p is None or not p.n: ranges.append((0, 0, 0, 0)); continue
            P, N, C, S, T = p.arrays()
            shade = getattr(p, 'shade', np.ones(len(P)))
            ao = S[:, 0] * (0.12 + 0.88 * np.clip(shade * 1.08, 0, 1) ** 1.15)
            u, T = tidy(pack(P, N, C, np.c_[ao, S[:, 1:]]), T)
            ranges.append((ni, T.size, nv, len(u))); verts.append(u.tobytes()); idx.append(T.astype('<u4').tobytes())
            nv += len(u); ni += T.size
            if lod == 0: lo, hi = P.min(0), P.max(0); c = (lo + hi) / 2; info.append((c, float(np.linalg.norm(P - c, axis=1).max())))
        r = ranges[-3:]
        print('%-18s %6d %6d %6d triangles' % (n, r[0][1] // 3, r[1][1] // 3, r[2][1] // 3))
    import person  # the soldier himself is painted and written by tools/gear
    with open(os.path.join(OUT, 'person_rig.h'), 'w') as f: f.write(person.rig_header())
    with open(os.path.join(OUT, 'models.bin'), 'wb') as f:
        f.write(struct.pack('<4I', 0x4C444D56, len(names), nv, ni))
        for r in ranges: f.write(struct.pack('<IIiI', *r))
        f.write(b''.join(verts)); f.write(b''.join(idx))
    with open(os.path.join(OUT, 'model_names.h'), 'w') as f:
        f.write('// Written by tools/models/build.py. Do not edit.\n#pragma once\n\n#include "../core/math.h"\n\nnamespace vern {\n\nenum class Model : unsigned char {\n')
        f.write(''.join('    %s,\n' % n for n in names) + '};\n')
        f.write('inline constexpr int kModels = %d;\n' % len(names))
        f.write('// See-through ones, drawn after everything solid.\ninline constexpr bool kModelGlass[kModels] = {' + ', '.join('true' if n.endswith('Glass') else 'false' for n in names) + '};\n')
        f.write('// A ball around each.\ninline constexpr Vec3 kModelCentre[kModels] = {\n' + ''.join('    {%.3ff, %.3ff, %.3ff},\n' % tuple(c) for c, r in info) + '};\n')
        f.write('inline constexpr float kModelRadius[kModels] = {' + ', '.join('%.3ff' % r for c, r in info) + '};\n\n}  // namespace vern\n')
    print('%d models, %d corners, %d triangles, %.1f MB' % (len(names), nv, ni // 3, (nv * 24 + ni * 4) / 1e6))


if __name__ == '__main__': main()
