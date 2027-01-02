#!/usr/bin/env python3
"""Makes VERN's textured models: guns, trees, street furniture, people's kit.

    python3 -I tools/gear/build.py [names of groups to make again]

Needs the sources listed in README.md, and the programs simplify, texbake and squeeze.
Writes render/gear.bin (meshes in three versions each), render/gear_names.h and the
pictures render/gear_*.vtex. What was made before is kept in GEAR_CACHE.
"""
import importlib.util, os, pickle, struct, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'app', 'src', 'main', 'cpp', 'render')
CACHE = os.environ.get('GEAR_CACHE', '/home/claude/work/gearcache')
PLAIN = os.environ.get('GEAR_PLAIN', '/home/claude/work/plain')
sys.dont_write_bytecode = True
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'textures'), os.path.join(HERE, '..', 'models'), os.path.join(HERE, '..', 'fetch')]
import mesh, vtex
import gettex

FINE, PROPS = 0, 1
SIZES = (2048, 1024)
BENDS = ['Jeep', 'Hatch', 'Helicopter']  # as Vehicle in render/gear.h


def get(name): return gettex.get(name, '1k')


def groups():
    """Every picture, in order: name, which size, and what makes it: () -> (pictures, {name: Soup}, {name: how})."""
    import sets
    return sets.groups(get)


def pack(v):
    """(n, 13) floats to the 24 bytes of GearVertex in render/models.h."""
    out = np.zeros(len(v), np.dtype([('p', '<f4', 3), ('n', 'i1', 4), ('t', 'i1', 4), ('uv', '<i2', 2)]))
    snorm = lambda a: np.clip(np.round(a * 127), -127, 127)
    unit = lambda a: a / np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-9)
    out['p'] = v[:, :3]
    out['n'][:, :3] = snorm(unit(v[:, 3:6]))
    out['n'][:, 3] = np.where(v[:, 11] < 0, -127, 127)
    out['t'][:, :3] = snorm(unit(v[:, 8:11]))
    out['t'][:, 3] = np.round(v[:, 12])
    assert not len(v) or np.abs(v[:, 6:8]).max() <= 2, 'picture coordinates out of range: %g' % np.abs(v[:, 6:8]).max()
    out['uv'] = np.stack([np.round(v[:, 6] * 16383), np.round((1 - v[:, 7]) * 16383)], 1).clip(-32767, 32767)
    return out


def by_part(v, i):
    """Bodywork that bends: corners without their part, and the triangles of one part after the other."""
    i = np.asarray(i).reshape(-1, 3)
    part = np.round(v[i[:, 0], 12]).astype(int)
    order = np.argsort(part, kind='stable')
    v = v.copy(); v[:, 12] = 0
    ranges = [(int(np.searchsorted(part[order], k)) * 3, int((part == k).sum()) * 3) for k in range(13)]
    return pack(v), i[order].reshape(-1).astype('<u4'), ranges


def make(name, size, maker, again):
    path = os.path.join(CACHE, name + '.pickle')
    if not again and os.path.exists(path):
        with open(path, 'rb') as f: return pickle.load(f)
    t = time.time()
    print('%s:' % name)
    p, parts, how = maker(SIZES[size])
    color, normal, mask = p.levels()
    done = dict(parts={}, how={})
    for n, s in parts.items():  # a maker that has its versions ready hands over no mesh
        h = dict(steps=None, leaves=False, car=False)
        h.update(how.get(n, {}))
        lods = h.pop('lods', None)
        if not lods:
            size_ = float(np.linalg.norm(np.ptp(s.pos, axis=0)))
            if h['steps']: lods = mesh.versions(s, h['steps'])
            elif 'counts' in h:  # photographed objects: their bumps are in the pictures, so the shape may be simple
                lods = mesh.versions(s, [(min(0.999, c * 3 / len(s.pos)), size_ * e) for c, e in zip(h['counts'], (0.006, 0.020, 0.060))], 0.3, False)
            else: lods = mesh.versions(s, [(1, 0), (0.28, size_ * 0.004), (0.06, size_ * 0.018)], 0.3, False)
        done['parts'][n] = [(pack(v), i) for v, i in lods]
        done['how'][n] = h
        print('    %-20s' % n, ' '.join('%6d' % (len(i) // 3) for v, i in done['parts'][n]), 'triangles')
    squeezed = {}
    for kind, what, levels in (('color', vtex.COLOR, color), ('normal', vtex.NORMAL, normal), ('mask', vtex.NUMBERS, mask[1:])):
        squeezed[kind] = (levels[0].shape[0], what, vtex.squeeze([(l, what, 6) for l in levels]))
    done['pictures'] = squeezed
    done['bend'] = {n: [by_part(*lod) for lod in lods] for n, lods in how.get('bend', {}).items()}
    os.makedirs(CACHE, exist_ok=True)
    with open(path, 'wb') as f: pickle.dump(done, f)
    print('    %.0f s' % (time.time() - t))
    return done


def together(pieces):
    """One vehicle out of pieces that use different pictures: [(picture, versions)]."""
    out = []
    for k in range(3):
        verts, parts, n = [], [[] for _ in range(13)], 0
        for layer, lods in pieces:
            v, i, ranges = lods[k]
            v = v.copy(); v['t'][:, 3] += layer
            verts.append(v)
            for p, (first, count) in enumerate(ranges): parts[p].append(i[first:first + count] + n)
            n += len(v)
        parts = [np.concatenate(p).astype('<u4') if p else np.zeros(0, '<u4') for p in parts]
        first = np.r_[0, np.cumsum([len(p) for p in parts])]
        out.append((np.concatenate(verts) if verts else pack(np.zeros((0, 13))), np.concatenate(parts), [(int(first[p]), len(parts[p])) for p in range(13)]))
    return out


def main():
    again = sys.argv[1:]
    layers = ([], [])
    names, verts, idx, ranges, info = [], [], [], [], []
    nv = ni = 0
    soldier = 0
    bends = {}
    for name, size, maker in groups():
        d = make(name, size, maker, name in again or 'all' in again or name.split('_')[0] in again)
        layer = len(layers[size])
        if name == 'soldier_west': soldier = layer
        layers[size].append(d['pictures'])
        for n, lods in d.get('bend', {}).items(): bends.setdefault(n, []).append((layer, lods))
        for n, lods in d['parts'].items():
            names.append(n)
            for v, i in lods:
                v = v.copy()
                v['t'][:, 3] += layer
                ranges.append((ni, len(i), nv, len(v)))
                verts.append(v.tobytes()); idx.append(np.asarray(i, '<u4').tobytes())
                nv += len(v); ni += len(i)
            p = lods[0][0]['p']
            lo, hi = p.min(0), p.max(0)
            c = (lo + hi) / 2
            info.append((c, float(np.linalg.norm(p - c, axis=1).max()), size, d['how'][n]))
    import soldier as people
    if people.made: people.write(os.path.join(OUT, 'soldier.bin'), soldier, pack)
    with open(os.path.join(OUT, 'gear.bin'), 'wb') as f:
        f.write(struct.pack('<4I', 0x52414547, len(names), nv, ni))
        for r in ranges: f.write(struct.pack('<IIiI', *r))
        f.write(b''.join(verts)); f.write(b''.join(idx))
    for size, tag in ((FINE, 'fine'), (PROPS, 'props')):
        for kind in ('color', 'normal', 'mask'):
            pics = [l[kind] for l in layers[size]]
            if not pics: continue
            w, what, _ = pics[0]
            for folder, which, block in ((OUT, 0, 6), (PLAIN, 1, 1)):
                with open('%s/gear_%s_%s.vtex' % (folder, tag, kind), 'wb') as f:
                    f.write(struct.pack('<4s7i', b'VTEX', 1, 1 if what == vtex.COLOR else 0, block, w, w, len(pics), len(pics[0][2])))
                    for _, _, levels in pics:
                        for l in levels: f.write(l[which])
            print('gear_%s_%s.vtex: %d pictures of %d, %.1f MB' % (tag, kind, len(pics), w, os.path.getsize('%s/gear_%s_%s.vtex' % (OUT, tag, kind)) / 1e6))
    whole = [together(bends.get(n, [])) for n in BENDS]  # in the order of BENDS: for each version its size and the triangles of each part
    with open(os.path.join(OUT, 'vehicles.bin'), 'wb') as f:
        f.write(struct.pack('<2I', 0x49484556, len(BENDS)))
        for lods in whole:
            for v, i, ranges in lods: f.write(struct.pack('<2I', len(v), len(i)) + b''.join(struct.pack('<2I', *r) for r in ranges))
        for what in (0, 1):  # all corners, then all triangles
            for lods in whole:
                for lod in lods: f.write(lod[what].tobytes())
    print('vehicles.bin:', {n: [len(i) // 3 for v, i, r in lods] for n, lods in zip(BENDS, whole)})
    with open(os.path.join(OUT, 'gear_names.h'), 'w') as f:
        f.write('// Written by tools/gear/build.py. Do not edit.\n#pragma once\n\n#include "../core/math.h"\n\nnamespace vern {\n\nenum class Gear : unsigned char {\n')
        f.write(''.join('    %s,\n' % n for n in names) + '};\ninline constexpr int kGears = %d;\n' % len(names))
        f.write('// Which pictures it uses: 0 the fine ones, 1 those for props, 2 props with holes in them, seen from both sides, 3 and 4 cars with either picture.\ninline constexpr unsigned char kGearKind[kGears] = {' + ', '.join(str(2 if h['leaves'] else s + 3 if h.get('car') else s) for _, _, s, h in info) + '};\n')
        f.write('// A ball around each.\ninline constexpr Vec3 kGearCentre[kGears] = {\n' + ''.join('    {%.3ff, %.3ff, %.3ff},\n' % tuple(c) for c, _, _, _ in info) + '};\n')
        f.write('inline constexpr float kGearRadius[kGears] = {' + ', '.join('%.3ff' % r for _, r, _, _ in info) + '};\n')
        f.write('inline constexpr int kGearPictures[2] = {%d, %d};\n\n}  // namespace vern\n' % (len(layers[0]), len(layers[1])))
        assert soldier == 5, 'render/soldier.bin was made for another order'
    print('%d models, %d corners, %d triangles, %.1f MB' % (len(names), nv, ni // 3, (nv * 24 + ni * 4) / 1e6))


if __name__ == '__main__': main()
