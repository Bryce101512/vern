"""Fetches one photographed material (colour, slope, roughness and so on) out of local copies of the CC0 libraries.

    git clone --filter=blob:none --no-checkout https://github.com/zuujis-cc0/<library> $CC0/z/<library>

Only the pictures asked for are downloaded. CC0 is the folder that holds them (default /home/claude/cc0).
"""
import os, subprocess, sys

ROOT = os.environ.get('CC0', '/home/claude/cc0')
COPIES, KEEP = ROOT + '/z/', ROOT + '/tex/'
NAMES = {'diff': 'Color', 'nor_gl': 'NormalGL', 'rough': 'Roughness', 'ao': 'AmbientOcclusion', 'metal': 'Metalness', 'opacity': 'Opacity'}
_polyhaven, _ambient = {}, {}


def git(library, *a): return subprocess.run(['git', *a], cwd=COPIES + library, capture_output=True, timeout=280).stdout


def _read_lists():
    for library in sorted(os.listdir(COPIES)):
        if not library.startswith(('polyhaven-textures', 'ambientcg-materials', 'ambientcg-decals', 'ambientcg-atlases')): continue
        for p in git(library, 'ls-tree', '-r', 'HEAD', '--name-only').decode().split('\n'):
            q = p.split('/')
            if not p.lower().endswith(('.jpg', '.png')) or len(q) < 3: continue
            if library.startswith('polyhaven'): _polyhaven.setdefault((q[0], q[1]), []).append((library, p))
            else: _ambient[(q[0], q[1][:2].lower(), q[-1].split('_')[-1].split('.')[0])] = (library, p)


def _take(library, p, to):
    if not os.path.exists(to) or os.path.getsize(to) == 0:
        b = git(library, 'show', 'HEAD:' + p)
        if b:
            os.makedirs(os.path.dirname(to), exist_ok=True)
            open(to, 'wb').write(b)
    return os.path.exists(to)


def get(name, res='1k', kinds=('diff', 'nor_gl', 'arm')):
    """{kind: path}. ambientCG names look like Concrete017, Poly Haven names like ash_veneer."""
    if not _polyhaven and not _ambient: _read_lists()
    out = {}
    if name[0].isupper() and (name[-1].isdigit() or name[-1] in 'ABCLS'):
        for k in (('diff', 'nor_gl', 'rough', 'ao', 'metal') if 'arm' in kinds else kinds):
            h = _ambient.get((name, res, NAMES.get(k, '')))
            to = KEEP + name + '_' + k + '_' + res + '.jpg'
            if h and _take(*h, to): out[k] = to
        return out
    for library, p in _polyhaven.get((name, res), []):
        f = os.path.basename(p)
        for k in kinds:
            colour = k == 'diff' and any(t + res in f for t in ('_col_', '_col_01_', '_col_1_', '_coll1_', '_diffuse_', '_diff_'))
            if k in out or not ('_' + k + '_' + res in f or colour): continue
            to = KEEP + name + '_' + k + '_' + res + os.path.splitext(f)[1]
            if _take(library, p, to): out[k] = to
    return out


if __name__ == '__main__':
    for n in sys.argv[1:]: print(n, get(n))
