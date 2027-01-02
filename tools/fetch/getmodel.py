"""Fetches Poly Haven models (the .gltf, its .bin and pictures) out of local copies of the CC0 libraries: see gettex.py.

    python3 getmodel.py name ...        into $CC0/get/ph/<name>
"""
import os, sys
from gettex import COPIES, ROOT, git

KEEP = ROOT + '/get/ph/'
_lists = {}


def files(library):
    if library not in _lists: _lists[library] = git(library, 'ls-tree', '-r', 'HEAD', '--name-only').decode().split('\n')
    return _lists[library]


def get(name, res='1k'):
    for library in sorted(os.listdir(COPIES)):
        if not library.startswith('polyhaven-models'): continue
        there = [f for f in files(library) if f.startswith(name + '/')]
        shapes = [f for f in there if f.endswith('.gltf')]
        pick = [f for f in shapes if '_' + res in f] or shapes
        if not pick: continue
        base = os.path.dirname(pick[0])
        bins = [f for f in there if f.endswith('.bin') and os.path.dirname(f) == base] or [f for f in there if f.endswith('.bin')]
        pictures = [f for f in there if f.startswith(base + '/') and '_' + res + '.' in f and f.rsplit('.', 1)[-1] in ('jpg', 'png', 'exr')]
        for f in [pick[0]] + bins + pictures:
            to = KEEP + name + '/' + os.path.relpath(f, base)
            os.makedirs(os.path.dirname(to), exist_ok=True)
            if not os.path.exists(to) or not os.path.getsize(to): open(to, 'wb').write(git(library, 'show', 'HEAD:' + f))
        return KEEP + name + '/' + os.path.basename(pick[0])
    return None


if __name__ == '__main__':
    for n in sys.argv[1:]: print(n, get(n))
