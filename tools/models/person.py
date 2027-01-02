"""The soldier: a human body (human/body.npz) dressed in a uniform, boots, gloves, vest, helmet and goggles,
with a skeleton. Writes Skeleton data to render/person_rig.h through build.py.

Metres, standing on the ground at the origin, looking along -Z."""
import math, os
import numpy as np
import kit
from kit import Part, Look, fine, level, rect, circle, rounded, arc, CLOTH, WEBBING, RUBBER, POLYMER, GLASS, LENS, SKIN, PAINT, STEEL, GUNMETAL

HERE = os.path.dirname(os.path.abspath(__file__))
SCALE = 0.1045

SHIRT = Look((1.0, 1.0, 1.0), CLOTH, 1.0)
TROUSERS = Look((0.86, 0.87, 0.88), CLOTH, 1.0)
VEST = Look((0.62, 0.64, 0.66), WEBBING, 1.0)
VEST2 = Look((0.74, 0.75, 0.76), WEBBING, 1.0)
STRAP = Look((0.42, 0.43, 0.44), WEBBING, 1.0)
COVER = Look((0.80, 0.81, 0.82), CLOTH, 1.0)
MASK = Look((0.42, 0.43, 0.45), CLOTH, 1.0)
GLOVE = Look((0.045, 0.045, 0.043), WEBBING)
GLOVE2 = Look((0.120, 0.100, 0.065), WEBBING)
BOOT = Look((0.115, 0.082, 0.052), POLYMER)
SOLE = Look((0.028, 0.027, 0.026), RUBBER)
PAD = Look((0.040, 0.041, 0.040), POLYMER)
DARK = Look((0.022, 0.022, 0.023), POLYMER)
BARE = Look((0.20, 0.20, 0.205), STEEL)
FACE = (0.36, 0.215, 0.145)

# Our own, smaller skeleton. Fingers are numbered from the thumb.
BONES = ['Pelvis', 'Spine', 'Chest', 'Neck', 'Head']
for s in 'LR': BONES += [s + n for n in ('UpperArm', 'Forearm', 'Twist', 'Hand')] + ['%sFinger%d%d' % (s, f, k) for f in range(5) for k in range(3)] + [s + n for n in ('Thigh', 'Shin', 'Foot')]
B = {n: i for i, n in enumerate(BONES)}


def ours(name):
    """Which of our bones does a bone of the original belong to?"""
    side = {'.L': 'L', '.R': 'R'}.get(name[-2:], ''); n = name[:-2] if side else name
    if n in ('root', 'pelvis', 'spine05'): return 'Pelvis'
    if n in ('spine04', 'spine03'): return 'Spine'
    if n in ('spine02', 'spine01', 'breast', 'clavicle'): return 'Chest'
    if n.startswith('neck'): return 'Neck'
    if n.startswith('shoulder') or n.startswith('upperarm'): return side + 'UpperArm'
    if n == 'lowerarm01': return side + 'Forearm'
    if n == 'lowerarm02': return side + 'Twist'
    if n == 'wrist' or n.startswith('metacarpal'): return side + 'Hand'
    if n.startswith('finger'): return '%sFinger%d%d' % (side, int(n[6]) - 1, int(n[8]) - 1)
    if n.startswith('upperleg'): return side + 'Thigh'
    if n.startswith('lowerleg'): return side + 'Shin'
    if n.startswith('foot') or n.startswith('toe'): return side + 'Foot'
    return 'Head'


class Body:
    """Loaded once."""
    def __init__(self):
        d = np.load(os.path.join(HERE, 'human', 'body.npz'))
        turn = lambda P: np.asarray(P, float) * [-SCALE, SCALE, -SCALE]
        self.P = turn(d['verts']); low = self.P[:, 1].min(); self.P[:, 1] -= low
        Q = d['quads'].astype(int); self.T = np.concatenate([Q[:, [0, 1, 2]], Q[:, [0, 2, 3]]]); self.T = self.T[(self.T[:, 0] != self.T[:, 1]) & (self.T[:, 1] != self.T[:, 2]) & (self.T[:, 2] != self.T[:, 0])]
        names = list(d['bones']); h, t = turn(d['heads']) - [0, low, 0], turn(d['tails']) - [0, low, 0]
        self.head = {n: h[i] for i, n in enumerate(names)}; self.tail = {n: t[i] for i, n in enumerate(names)}
        W = np.zeros((len(self.P), len(BONES)))
        np.add.at(W, (d['wv'].astype(int), np.array([B[ours(names[b])] for b in d['wb']])), d['ww'])
        self.W = W / np.maximum(W.sum(1, keepdims=True), 1e-9)
        # Only the outer skin: leave out the inside of the mouth and the nose, and whatever is not joined to the rest.
        n = len(self.P); label = np.arange(n)
        while True:
            l = label.copy(); m = l[self.T].min(1)
            for k in range(3): np.minimum.at(l, self.T[:, k], m)
            if (l == label).all(): break
            label = l
        big = np.bincount(label).argmax(); self.T = self.T[label[self.T[:, 0]] == big]
        self.adj = None

    def joints(self):
        J = {}
        J['Pelvis'] = self.head['spine05'].copy(); J['Spine'] = self.head['spine03']; J['Chest'] = self.head['spine02']; J['Neck'] = self.head['neck01']; J['Head'] = self.head['head']
        for s in 'LR':
            e = '.' + s
            J[s + 'UpperArm'] = self.head['upperarm01' + e]; J[s + 'Forearm'] = self.head['lowerarm01' + e]; J[s + 'Twist'] = self.head['lowerarm02' + e]; J[s + 'Hand'] = self.head['wrist' + e]
            for f in range(5):
                for k in range(3): J['%sFinger%d%d' % (s, f, k)] = self.head['finger%d-%d%s' % (f+1, k+1, e)]
            J[s + 'Thigh'] = self.head['upperleg01' + e]; J[s + 'Shin'] = self.head['lowerleg01' + e]; J[s + 'Foot'] = self.head['foot' + e]
        return J


body = Body()


def normals(P, T):
    N = np.zeros_like(P); n = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    for k in range(3): np.add.at(N, T[:, k], n)
    return kit.unit(N)


def smooth(P, T, amount, times):
    """Evens the surface out; `amount` 0 to 1 for each corner."""
    E = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]); E = np.concatenate([E, E[:, ::-1]])
    cnt = np.bincount(E[:, 0], minlength=len(P)).astype(float)
    for _ in range(times):
        S = np.zeros_like(P); np.add.at(S, E[:, 0], P[E[:, 1]])
        P = P + (S / np.maximum(cnt, 1)[:, None] - P) * amount[:, None]
    return P


def noise(P, f, seed=0):
    """Smooth random values in space, -1 to 1."""
    q = P * f + seed * 17.3; i = np.floor(q).astype(int); t = q - i; t = t*t*(3 - 2*t)
    def h(a): x = (a[:, 0]*374761393 + a[:, 1]*668265263 + a[:, 2]*2147483647 + seed*144665) & 0xffffffff; x = ((x ^ (x >> 13)) * 1274126177) & 0xffffffff; return ((x ^ (x >> 16)) & 0xffff) / 32767.5 - 1
    o = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1): o = o + h(i + [dx, dy, dz]) * np.abs(1 - dx - t[:, 0]) * np.abs(1 - dy - t[:, 1]) * np.abs(1 - dz - t[:, 2])
    return o


def dress():
    """The body with cloth on it. Gives corners, normals, colours, finishes, weights and triangles."""
    P, T, W = body.P.copy(), body.T, body.W; J = body.joints()
    dom = W.argmax(1); names = np.array(BONES)[dom]
    hand = np.array([('Hand' in n or 'Finger' in n) for n in names]); foot = np.array(['Foot' in n for n in names]); shin = np.array(['Shin' in n for n in names])
    head = np.array([n in ('Head',) for n in names]); neck = names == 'Neck'
    arm = np.array([('Arm' in n or 'Forearm' in n or 'Twist' in n) for n in names]); leg = shin | np.array(['Thigh' in n for n in names])
    boot = foot | (shin & (P[:, 1] < 0.215))
    cloth = ~(hand | head | neck | boot)
    N = normals(P, T)
    # Cloth hangs over muscles instead of following them.
    k = np.zeros(len(P)); k[cloth] = 0.6; k[boot] = 0.6; k[neck] = 0.4
    lower = head & (P[:, 1] < body.head['eye.L'][1] - 0.030) & (P[:, 2] < 0.02)
    k[lower] = 0.5
    P = smooth(P, T, k, 14)
    limb = np.zeros(len(P)); limb[cloth & (arm | leg)] = 0.6; P = smooth(P, T, limb, 34)   # no muscles show through loose cloth
    toes = boot & (P[:, 1] < 0.09); k2 = np.zeros(len(P)); k2[toes] = 0.6; P = smooth(P, T, k2, 30)
    N = normals(P, T)
    off = np.zeros(len(P)); off[cloth] = 0.013; off[arm] = 0.021; off[leg & ~boot] = 0.029; off[neck] = 0.004; off[hand] = 0.0013; off[lower] = 0.004; off[head & ~lower] = 0.0005
    off[boot] = 0.016
    for s in 'LR':  # narrow at the wrist, wide above it
        d = np.linalg.norm(P - J[s+'Hand'], axis=1); near = arm & (d < 0.16); off[near] = np.minimum(off, 0.004 + 0.019 * np.clip((d - 0.035) / 0.09, 0, 1))[near]
    # Folds: across the sleeves and trouser legs, most where they bend.
    for s in 'LR':
        for a, b, j, w in (('UpperArm', 'Hand', 'Forearm', 0.0065), ('Thigh', 'Foot', 'Shin', 0.0095)):
            for p0, p1 in ((J[s+a], J[s+j]), (J[s+j], J[s+b])):
                d = p1 - p0; L = np.linalg.norm(d); d = d / L; x = P - p0; along = x @ d; r = np.linalg.norm(x - along[:, None]*d, axis=1)
                near = (along > -0.05) & (along < L + 0.05) & (r < 0.14) & cloth & (arm if a == 'UpperArm' else (leg | (P[:, 1] < J[s+'Thigh'][1])))
                side = np.array([n.startswith(s) for n in names]) | (names == 'Pelvis')
                near &= side
                twist = noise(P, 14, 3) * 0.020 + noise(P, 30, 5) * 0.006
                wave = np.sin((along + twist * 2.2) * 2 * math.pi / 0.075)
                bend = np.exp(-(np.linalg.norm(P - J[s+j], axis=1) / 0.13)**2) + 0.45 * np.exp(-(np.linalg.norm(P - J[s+a], axis=1) / 0.16)**2) + 0.30
                off[near] += (w * np.maximum(wave, -0.4) * bend * (0.6 + 0.6 * noise(P, 9, 8)))[near]
    trunk = cloth & ~arm & ~leg
    off[trunk] += (0.005 * noise(P, 16, 11) + 0.0035 * np.sin((P[:, 1] + 0.03 * noise(P, 8, 2)) * 2 * math.pi / 0.07))[trunk]
    off[leg & ~boot & (P[:, 1] < 0.30)] += 0.014       # bloused over the boots
    P = P + N * off[:, None]
    # Evens out the step from sleeve to glove and from skin to cloth a little.
    edge = np.zeros(len(P), bool); mix = (cloth[T].any(1)) & (~cloth[T].all(1)); edge[T[mix]] = True
    P = smooth(P, T, edge * 0.25, 1)
    N = normals(P, T)
    C = np.zeros((len(P), 4)); F = np.zeros(len(P)); wear = np.zeros(len(P))
    def paint(m, look): C[m, :3] = look.rgb; C[m, 3] = look.paint; F[m] = look.finish
    waist = J['Pelvis'][1] + 0.035
    paint(cloth, SHIRT); paint(cloth & (leg | (~arm & (P[:, 1] < waist))), TROUSERS); paint(boot, BOOT); paint(neck, MASK); paint(hand, GLOVE)
    C[head, :3] = FACE; F[head] = SKIN
    palm = body_palm(P, N, J, names); C[hand & palm, :3] = np.array(GLOVE2.rgb)
    paint(lower, MASK)
    # Each triangle has one finish: split the corners where it changes.
    return P, N, C, F, W, T, dict(hand=hand, head=head | neck, boot=boot, cloth=cloth, leg=leg, arm=arm, lower=lower)


def body_palm(P, N, J, names):
    m = np.zeros(len(P), bool)
    for s in 'LR':
        f = kit.unit(J[s+'Finger20'] - J[s+'Hand']); t = J[s+'Finger10'] - J[s+'Finger40']; t = kit.unit(t - f*(t @ f)); p = np.cross(f, t) * (1 if s == 'R' else -1)
        m |= np.array([n.startswith(s) for n in names]) & (N @ p > 0.15)
    return m


dressed = None


def torso_radius(P, T, part):
    """How far the cloth is from the spine, by direction and height, arms left out."""
    keep = ~(part['arm'] | part['hand'] | part['head'] | part['leg'] | part['boot'])
    hs = np.arange(0.86, 1.56, 0.02); th = np.radians(np.arange(0, 360, 6)); R = np.zeros((len(hs), len(th)))
    axis = lambda y: np.array([0, y, 0.005])
    Q = P[keep]; 
    for i, y in enumerate(hs):
        near = np.abs(Q[:, 1] - y) < 0.022; q = Q[near] - axis(y)
        for j, a in enumerate(th):
            d = np.array([math.sin(a), 0, -math.cos(a)])   # 0 is straight ahead
            if len(q): R[i, j] = (q @ d).max()             # the widest there, so that straps lie over hollows
    return hs, th, R


def cover(tab, a, y, off=0.0):
    """A point over the torso: `a` radians round from the front (to the right), at height y."""
    hs, th, R = tab; i = np.clip((y - hs[0]) / (hs[1] - hs[0]), 0, len(hs) - 1.001); j = (a % (2*math.pi)) / (th[1] - th[0])
    i0, j0 = int(i), int(j); fi, fj = i - i0, j - j0; n = len(th)
    # These are distances to planes; the rounded outline they wrap is their envelope.
    def plane(ii, jj): return R[ii, jj % n]
    def point(ii):
        h = lambda jj: plane(ii, jj) + off; d = th[1] - th[0]
        r, r1 = h(j0), h(j0 + 1); v = r*(1-fj) + r1*fj; dv = (r1 - r) / d; aa = th[0] + (j0 + fj) * d
        return np.array([v*math.sin(aa) + dv*math.cos(aa), 0, -v*math.cos(aa) + dv*math.sin(aa)])
    q = point(i0)*(1-fi) + point(min(i0+1, len(hs)-1))*fi
    return q + np.array([0, y, 0.005])


def sheet_over(p, tab, a0, a1, y0, y1, thick, look, nu=14, nv=10, top=None):
    """A padded panel over the torso between two directions and heights, with its edges rolled down."""
    nu, nv = level(nu, nu // 2, 3), level(nv, nv // 2, 2); G = []
    us = [0, 0.02] + list(np.linspace(0.06, 0.94, max(1, nu - 3))) + [0.98, 1] if kit.LOD < 2 else [0, 0.05, 0.5, 0.95, 1]
    vs = [0, 0.02] + list(np.linspace(0.07, 0.93, max(1, nv - 3))) + [0.98, 1] if kit.LOD < 2 else [0, 0.06, 0.94, 1]
    for v in vs:
        row = []
        for u in us:
            e = min(min(u, 1-u) * abs(a1-a0) * 0.16, min(v, 1-v) * abs(y1-y0)); off = thick * min(1, math.sqrt(max(0, e) / 0.010)) + 0.001
            a = a0 + (a1-a0)*u; y = y0 + (y1-y0)*v
            if top: y = y0 + (top(a) - y0)*v
            row.append(cover(tab, a, y, off))
        G.append(row)
    G = np.array(G); p.grid(G, look, out=[0, G[..., 1].mean(), 0.005])


def on_torso(p, tab, a, y, off=0.0):
    """with on_torso(...): things are placed flat on it, -Z pointing outward."""
    at = cover(tab, a, y, off); return p.at(at, ((0, 1, 0), -a))


def gear():
    """What is worn over the uniform: (part, bone) pairs, each part stiff and fixed to one bone."""
    P, N, C, F, W, T, part = dressed; J = body.joints(); tab = torso_radius(P, T, part); out = []
    def new(bone, section='Body', ao=0.06):
        q = Part(bone, ao); q.bone = bone; q.section = section; out.append(q); return q
    # ---- vest
    v = new('Chest')
    d = math.radians
    sheet_over(v, tab, d(-52), d(52), 1.115, 1.425, 0.030, VEST, 14, 12, top=lambda a: 1.425 - 0.05*abs(math.sin(a))**2)
    sheet_over(v, tab, d(128), d(232), 1.085, 1.455, 0.032, VEST, 14, 12)
    for s in (-1, 1): sheet_over(v, tab, d(90 + s*0 - 46) if s > 0 else d(-90 - 46), d(90 + 46) if s > 0 else d(-90 + 46), 1.115, 1.245, 0.016, VEST, 12, 6)
    if fine():
        for y in (1.140, 1.172, 1.204, 1.236):   # webbing to hang things on
            for a0, a1 in ((-88, -50), (50, 88), (135, 225)): strap_round(v, tab, d(a0), d(a1), y, 0.0125, 0.0345 if a0 == 135 else 0.0185, STRAP)
    for s in (-1, 1):  # over the shoulders
        path = []; n = level(11, 6, 4)
        z0, z1 = cover(tab, 0, 1.40, 0.020)[2], cover(tab, math.pi, 1.43, 0.022)[2]
        up = P[part['cloth'] & ~part['leg']]
        for i in range(n + 1):
            t = i / n; z = z0 + (z1 - z0)*t; x = s*(0.095 - 0.012*math.sin(t*math.pi))
            near = up[(np.abs(up[:, 0] - x) < 0.022) & (np.abs(up[:, 2] - z) < 0.022)]
            y = (near[:, 1].max() if len(near) else 1.40); y = max(y, 1.375 + 0.0*t) + 0.010
            path.append((x, y, z))
        path = np.array(path); path[1:-1] = (path[:-2] + 2*path[1:-1] + path[2:]) / 4
        band(v, path, np.array((1, 0, 0)), 0.027, 0.014, VEST)
        if fine(): band(v, path[2:-3] + [0, 0.008, 0], np.array((1, 0, 0)), 0.014, 0.004, STRAP)
    # Magazines in front.
    for i, a in enumerate((-24, -8, 8, 24)):
        with on_torso(v, tab, d(a), 1.165, 0.030):
            v.box((-0.036, -0.068, -0.030), (0.036, 0.040, 0.004), VEST2, 0.007)
            v.box((-0.0135, -0.060, -0.034), (0.0135, 0.050, -0.028), STRAP, 0.002)
            v.box((-0.030, 0.030, -0.025), (0.030, 0.066, -0.002), PAD, 0.006)
            if fine():
                for k in range(3): v.box((-0.031, 0.046+0.006*k, -0.0262), (0.031, 0.049+0.006*k, -0.0240), DARK, 0.0006)
    # Radio on the left with its aerial, a pouch on the right, a light and a patch on the chest.
    with on_torso(v, tab, d(-78), 1.185, 0.018):
        v.box((-0.034, -0.070, -0.042), (0.034, 0.055, 0.002), VEST2, 0.008); v.box((-0.027, 0.050, -0.036), (0.027, 0.085, -0.006), DARK, 0.005)
        v.rod((0.014, 0.08, -0.020), (0.014, 0.105, -0.020), 0.007, DARK, n=10); v.rod((0.014, 0.10, -0.020), (0.018, 0.30, 0.01), 0.0035, DARK, r2=0.002, n=6)
        v.rod((-0.012, 0.08, -0.020), (-0.012, 0.096, -0.020), 0.008, DARK, n=12, bevel=0.001)
    with on_torso(v, tab, d(76), 1.175, 0.018): v.box((-0.045, -0.058, -0.048), (0.045, 0.050, 0.002), VEST2, 0.010); v.box((-0.047, 0.018, -0.052), (0.047, 0.055, -0.006), VEST, 0.006); v.box((-0.010, -0.005, -0.054), (0.010, 0.030, -0.048), STRAP, 0.002)
    with on_torso(v, tab, d(0), 1.315, 0.030):
        v.box((-0.062, -0.028, -0.006), (0.062, 0.028, 0.002), VEST2, 0.004)
        v.box((-0.058, 0.010, -0.0085), (-0.004, 0.026, -0.005), STRAP, 0.001)
    with on_torso(v, tab, d(22), 1.365, 0.030): v.rod((0, -0.035, -0.014), (0, 0.030, -0.014), 0.011, DARK, n=12, bevel=0.002); v.box((-0.010, -0.010, -0.012), (0.010, 0.012, 0.0), DARK, 0.002)
    if kit.LOD < 2:  # a cable from the radio to the ear
        a = [cover(tab, d(-70), 1.27, 0.03), cover(tab, d(-58), 1.33, 0.040), cover(tab, d(-50), 1.40, 0.036), np.array((-0.075, 1.475, -0.02))]
        v.tube(spline(a, level(5, 2)), 0.0026, DARK, 6)
    # A flat pack on the back.
    with v.at(cover(tab, math.pi, 1.27, 0.030)):
        v.box((-0.115, -0.150, -0.01), (0.115, 0.155, 0.075), VEST2, 0.030); v.box((-0.085, -0.135, 0.06), (0.085, 0.030, 0.105), VEST, 0.022)
        for x in (-0.055, 0.055): v.box((x-0.011, -0.140, 0.070), (x+0.011, 0.157, 0.110), STRAP, 0.003)
        v.box((-0.060, 0.060, 0.074), (0.060, 0.125, 0.080), STRAP, 0.002)
        v.tube([(-0.03, 0.155, 0.02), (-0.03, 0.185, 0.025), (0.03, 0.185, 0.025), (0.03, 0.155, 0.02)], 0.006, STRAP, 6)
    # ---- belt
    b = new('Pelvis')
    y = J['Pelvis'][1] + 0.030
    strap_round(b, tab, -math.pi, math.pi, y, 0.025, 0.008, STRAP, closed=True)
    with on_torso(b, tab, 0, y, 0.008): b.box((-0.026, -0.020, -0.010), (0.026, 0.020, 0.0), DARK, 0.004)
    with on_torso(b, tab, d(-95), y - 0.045, 0.008): b.box((-0.050, -0.055, -0.045), (0.050, 0.050, 0.0), VEST2, 0.014); b.box((-0.052, 0.020, -0.049), (0.052, 0.056, 0.0), VEST, 0.010)
    with on_torso(b, tab, d(140), y - 0.035, 0.008): b.box((-0.045, -0.050, -0.040), (0.045, 0.045, 0.0), VEST2, 0.012)
    with on_torso(b, tab, d(-145), y - 0.030, 0.008): b.rod((0, -0.055, -0.030), (0, 0.055, -0.030), 0.030, VEST2, n=14, bevel=0.006)
    # ---- holster on the right thigh
    h = new('RThigh'); hip, knee = J['RThigh'], J['RShin']; c = hip*0.72 + knee*0.28
    with h.at((c[0] + 0.088, c[1], c[2] + 0.000), ((0, 0, 1), 0.10)):
        h.box((-0.006, -0.085, -0.050), (0.006, 0.060, 0.050), PAD, 0.005)
        h.prism([(-0.032, 0.055), (0.030, 0.055), (0.026, -0.085), (-0.012, -0.095), (-0.030, -0.040)], 0.004, 0.036, DARK, 0.007, axis='x')
        h.box((0.008, 0.045, 0.000), (0.032, 0.085, 0.034), PAD, 0.005)
    for dy in (0.045, -0.055):
        r = 0.100 - 0.008*(dy < 0); q = c + (knee - hip) / np.linalg.norm(knee - hip) * -dy
        h.tube([q + [r*0.98*math.cos(a), 0.0, r*1.02*math.sin(a)] for a in np.linspace(0, 2*math.pi, level(20, 12, 8) + 1)[:-1]], 0.0075, STRAP, 6, closed=True)
    # ---- knee pads
    for s in 'LR':
        k = new(s + 'Shin'); c = J[s + 'Shin'] + [0, 0.005, 0]; x = P[part['leg']]; near = np.linalg.norm(x - c, axis=1) < 0.09
        zf = c[2] - x[near][:, 2].min()
        def cap(u, v): a = (u - 0.5)*2.1; e = (v - 0.5)*2; r = zf + 0.016*math.cos(a*1.3)*max(0, 1 - e**4) + 0.002; return (c[0] + r*0.92*math.sin(a), c[1] + 0.078*e - 0.004, c[2] - r*math.cos(a)*(1 - 0.10*e*e))
        k.sheet(cap, level(12, 6, 3), level(10, 5, 3), PAD, out=c)
        def ridge(u, v): a = (u - 0.5)*1.2; e = (v - 0.5)*2; r = zf + 0.024*max(0.0, 1 - 0.55*abs(e)**3) * math.cos(a); return (c[0] + r*0.92*math.sin(a), c[1] + 0.050*e, c[2] - r*math.cos(a))
        k.sheet(ridge, level(8, 4, 2), level(6, 3, 2), DARK, out=c)
        for e in (-0.040, 0.045):
            k.tube([c + [0.066*math.sin(a), e, -0.060*math.cos(a) + 0.006] for a in np.linspace(math.radians(65), math.radians(295), level(14, 8, 5))], 0.008, STRAP, 5, caps=False)
    # ---- boots, made from scratch: a sole, a stiff toe, a shaft up inside the trousers
    for s in 'LR':
        f = new(s + 'Foot', ao=0.04); ank = J[s + 'Foot']; side = -1 if s == 'L' else 1
        with f.at((ank[0], 0, ank[2]), ((0, 1, 0), -side*0.12)):
            tip, heel = -0.205, 0.072   # along the foot, from the ankle
            keys = [(0.022, tip+0.006, heel, 0.047), (0.034, tip, heel+0.004, 0.0500), (0.050, tip+0.004, heel+0.005, 0.0500), (0.062, tip+0.016, heel+0.004, 0.0485), (0.072, tip+0.040, heel+0.003, 0.0465), (0.080, tip+0.072, heel+0.001, 0.0450),
                    (0.092, tip+0.104, heel-0.003, 0.0435), (0.108, tip+0.128, heel-0.006, 0.0425), (0.130, tip+0.143, heel-0.006, 0.0425), (0.160, tip+0.149, heel-0.002, 0.0445), (0.200, tip+0.150, heel+0.008, 0.0490), (0.238, tip+0.150, heel+0.014, 0.0530)]
            n = level(28, 14, 8); use = keys if kit.LOD == 0 else keys[::2] + [keys[-1]] if kit.LOD == 1 else [keys[i_] for i_ in (0, 2, 5, 8, 11)]
            G = []
            for y, z0, z1, w in use:
                a = 2*np.pi*np.arange(n)/n; c, q = np.cos(a), np.sin(a); pw = 2/2.5
                z = (z0+z1)/2 + (z1-z0)/2*np.sign(q)*np.abs(q)**pw; x = w*np.sign(c)*np.abs(c)**pw
                x = x*np.where(y < 0.09, 1 - 0.20*np.clip((z - (-0.03))/0.10, 0, 1), 1)   # narrower at the heel
                G.append(np.c_[x + 0.010*side*np.clip(-z/0.2, 0, 1)*-0.6, np.full(n, y), z])
            f.grid(np.array(G), BOOT, closeu=True, out=(0, 0.1, -0.02))
            for y0, y1, g, lk in ((0.0, 0.024, 1.07, SOLE), (0.022, 0.036, 1.04, SOLE.but(rgb=(0.045, 0.040, 0.034)))):
                o = [(x*g, -0.066 + (z + 0.066)*g) for x, _, z in G[1 if kit.LOD < 2 else 0]]; f.prism(o, y0, y1, lk, 0.004, axis='y', crease=45)
            if fine():
                front = lambda y: np.interp(y, [k[0] for k in keys], [k[1] for k in keys])
                for i in range(8):
                    y = 0.088 + 0.016*i; z = front(y)
                    for m in (-1, 1): f.tube([(-m*0.020, y-0.004, z + 0.007), (0, y+0.002, z - 0.003), (m*0.020, y+0.008, z + 0.006)], 0.0023, DARK, 5)
                for m in (-1, 1): f.tube([(m*0.023, y, front(y) + 0.006) for y in np.linspace(0.084, 0.21, 8)], 0.0030, BOOT.but(rgb=(0.05, 0.036, 0.024)), 5)
                f.tube([(0.046*math.cos(a), 0.060, 0.030 + 0.050*math.sin(a)) for a in np.linspace(-0.2, math.pi+0.2, 9)], 0.0035, BOOT.but(rgb=(0.05, 0.036, 0.024)), 5)
    # ---- gloves: a guard over the knuckles, a strap round the wrist
    for s in 'LR':
        g = new(s + 'Hand', 'Hands', ao=0.02); w, mid = J[s+'Hand'], J[s+'Finger20']; f = kit.unit(mid - w); t = J[s+'Finger10'] - J[s+'Finger40']; t = kit.unit(t - f*(t @ f)); pn = np.cross(f, t) * (1 if s == 'R' else -1)
        R0 = np.c_[t, f, -pn] if np.linalg.det(np.c_[t, f, -pn]) > 0 else np.c_[-t, f, -pn]
        x = P[part['hand']]
        def back(ft, tt):  # the back of the hand there
            q = w + f*ft + t*tt; r = x - q; near = np.linalg.norm(r - np.outer(r @ pn, pn), axis=1) < 0.010; near &= (r @ pn) > -0.06; near &= (r @ pn) < 0.05
            return (-(r[near] @ pn)).max() if near.any() else 0.012
        g.stack.append((R0, w))
        sg = 1 if np.dot(R0[:, 0], t) > 0 else -1
        if kit.LOD < 2:
            for j, n in enumerate(('1', '2', '3', '4')):
                kn = J[s + 'Finger' + n + '0']; r = kn - w; ft, tt = r @ f, r @ t; h2 = back(ft - 0.004, tt)
                with g.at((sg*tt, ft - 0.004, h2 + 0.0005)): g.box((-0.0085, -0.013, -0.006), (0.0085, 0.011, 0.0045), PAD, 0.003)
            h2 = back(0.055, 0.0)
            with g.at((0, 0.055, h2 - 0.0005)): g.box((-0.026, -0.022, -0.006), (0.026, 0.016, 0.0030), GLOVE2, 0.002)
        g.stack.pop()
        r = P[part['hand'] & (np.abs((P - w) @ f - 0.004) < 0.012)] - w; 
        ring = []
        for a in np.linspace(0, 2*math.pi, level(20, 12, 7) + 1)[:-1]:
            dd = math.cos(a)*t + math.sin(a)*pn; ring.append(w + f*0.002 + dd*((r @ dd).max() + 0.0015))
        band(g, np.array(ring + [ring[0]]), f, 0.011, 0.0030, STRAP.but(rgb=(0.07, 0.07, 0.068), paint=0), closed=True)
    helmet(new, P, part, J)
    return out


def spline(pts, n):
    p = [np.array(q, float) for q in pts]; p = [2*p[0]-p[1]] + p + [2*p[-1]-p[-2]]; out = []
    for i in range(1, len(p)-2):
        for k in range(n):
            t = k/n; a, b, c, d = p[i-1:i+3]; out.append(0.5*((2*b) + (c-a)*t + (2*a-5*b+4*c-d)*t*t + (3*b-a-3*c+d)*t**3))
    return out + [p[-2]]


def hull2d(q):
    q = sorted(map(tuple, q)); 
    def half(pts):
        h = []
        for p in pts:
            while len(h) > 1 and (h[-1][0]-h[-2][0])*(p[1]-h[-2][1]) - (h[-1][1]-h[-2][1])*(p[0]-h[-2][0]) <= 0: h.pop()
            h.append(p)
        return h[:-1]
    return np.array(half(q) + half(q[::-1]))


def resample(h, n):
    c = np.r_[h, h[:1]]; d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))]; t = np.linspace(0, d[-1], n + 1)[:-1]
    return np.c_[np.interp(t, d, c[:, 0]), np.interp(t, d, c[:, 1])]


def band(p, path, across, half, thick, look, closed=False):
    """A flat strap along a path; `across` is its width direction."""
    path = np.asarray(path, float); tan = np.gradient(path, axis=0)
    if closed: tan[0] = tan[-1] = path[1] - path[-2]
    tan = kit.unit(tan); w = np.broadcast_to(across, path.shape); w = kit.unit(w - tan * (w * tan).sum(1, keepdims=True)); up = np.cross(tan, w)
    mid = path.mean(0)
    if ((path - mid) * up).sum() < 0: up = -up
    G = np.array([[q - a*half, q - a*half*0.9 + u*thick, q + a*half*0.9 + u*thick, q + a*half] for q, a, u in zip(path, w, up)])
    n = np.cross(G[0, 2] - G[0, 1], G[1, 1] - G[0, 1]) @ up[0]; p.grid(G, look, flip=n < 0)


def strap_round(p, tab, a0, a1, y, half, off, look, closed=False):
    n = max(3, int(abs(a1 - a0) / math.radians(level(9, 16, 30))))
    path = np.array([cover(tab, a0 + (a1-a0)*i/n, y, off) for i in range(n + 1)]); band(p, path, np.array((0, 1, 0)), half, 0.0035, look, closed)


def helmet(new, P, part, J):
    eye = (body.head['eye.L'] + body.head['eye.R']) / 2
    skull = P[part['head'] & (P[:, 1] > eye[1] - 0.01)]
    top = skull[:, 1].max(); front, back = skull[:, 2].min(), skull[:, 2].max(); wide = np.percentile(np.abs(skull[skull[:, 1] > eye[1] + 0.03][:, 0]), 99)
    c = np.array((0, eye[1] + 0.022, (front + back)/2 + 0.004)); rx, ry, rz = wide + 0.021, top - c[1] + 0.022, (back - front)/2 + 0.020
    h = new('Head', 'Head', ao=0.05)
    # Its edge: high over the face, cut up round the ears, low behind.
    def rim(a):
        f = math.cos(a)  # 1 in front, -1 behind
        return 0.030*max(0, f)**1.5 + 0.022*math.exp(-((abs(a) - 1.62)/0.42)**2) - 0.045*max(0, -f)**1.2 - 0.004
    def shell(a, v, grow=0.0):
        e0 = math.asin(max(-0.95, min(0.95, rim(a)/ry))); e = e0 + (math.pi/2 - e0)*v; k = 1 + 0.02*math.cos(2*a)
        x = math.copysign(abs(math.sin(a))**0.92, math.sin(a)); z = math.copysign(abs(math.cos(a))**0.92, math.cos(a))
        return c + np.array([(rx+grow)*x*math.cos(e)*k, (ry+grow)*math.sin(e), -(rz+grow)*z*math.cos(e)])
    nu, nv = level(36, 18, 10), level(12, 6, 3)
    G = np.array([[shell(2*math.pi*i/nu, (j/nv)**0.9) for i in range(nu)] for j in range(nv + 1)]); h.grid(G, COVER, flip=True, closeu=True)
    lip = np.array([[shell(2*math.pi*i/nu, 0, g) - [0, dy, 0] for i in range(nu)] for g, dy in ((0.0, 0), (0.0018, 0.003), (-0.002, 0.006), (-0.012, 0.003))]); h.grid(lip, DARK, closeu=True)
    if kit.LOD < 2: h.grid(np.array([[shell(2*math.pi*i/nu, v, -0.012) for i in range(nu)] for v in (0, 0.5)]), DARK, closeu=True)
    if fine():   # seams of its cloth cover
        for a in (0.55, -0.55, 2.55, -2.55): h.tube([shell(a*(1 - 0.25*v), v, 0.0006) for v in np.linspace(0.03, 0.97, 12)], 0.0011, STRAP, 5)
    # A mount in front, rails at the sides, a pouch of weights behind, patches on top.
    m = shell(0, 0.27); n = kit.unit(m - c)
    with h.at(m, ((1, 0, 0), 0.42)):
        h.box((-0.021, -0.022, -0.010), (0.021, 0.026, 0.006), DARK, 0.004); h.box((-0.011, -0.014, -0.016), (0.011, 0.016, -0.008), PAD, 0.002)
    for s in (-1, 1):
        rail = [shell(s*a, 0.10, 0.003) for a in np.linspace(1.05, 2.15, level(9, 5, 3))]; band(h, np.array(rail), np.array((0, 1, 0)), 0.011, 0.007, DARK)
        ear = np.array((s*(wide + 0.018), eye[1] - 0.022, c[2] + 0.006))   # ear cups
        with h.at(ear, ((0, 0, 1), -s*math.pi/2), ((0, 1, 0), 0)):
            h.lathe([(0.0, 0.018), (0.016, 0.0175), (0.027, 0.012), (0.031, 0.003), (0.031, -0.008), (0.026, -0.016), (0.0, -0.016)][::-1], PAD, 18, axis='y', crease=50)
        for a, yy in ((s*1.05, 0.0), (s*2.05, 0.0)):   # chin strap
            j = shell(a, 0.0, -0.008); h.tube(spline([j, (s*(wide + 0.004), eye[1] - 0.070, c[2] - 0.030), (s*0.032, eye[1] - 0.118, front + 0.040)], level(5, 3, 1)), 0.0042, STRAP, 5, caps=False)
        h.tube([shell(s*1.9, 0.0, 0.002), ear + [s*0.010, -0.010, 0.012], ear + [s*0.006, -0.028, -0.014], (s*0.052, eye[1] - 0.060, front + 0.012), (s*0.030, eye[1] - 0.066, front - 0.006)], 0.0024, DARK, 5) if s < 0 and kit.LOD < 2 else None
    with h.at(shell(math.pi, 0.18), ((0, 1, 0), math.pi)): h.box((-0.040, -0.020, -0.018), (0.040, 0.024, 0.004), COVER.but(rgb=(0.66, 0.67, 0.68)), 0.008)
    h.ball((-0.030, eye[1] - 0.068, front - 0.008), 0.0065, DARK, 10)  # microphone
    # Goggles: one curved lens in a soft frame, with a strap.
    gy, gz = eye[1] + 0.001, c[2]; gr = (wide + 0.004, (c[2] - front) + 0.016); A = 1.12
    def lens(u, v, grow=0.0):
        a = (u - 0.5)*2*A; nose = 0.016*math.exp(-(a/0.16)**2)*(1 - v); e = (v - 0.5)*2; tall = 0.0270*(1 - 0.25*abs(a/A)**3)
        return np.array((gr[0]*math.sin(a)*1.02, gy + e*tall + nose, gz - (gr[1] + grow - 0.003*e*e)*math.cos(a)))
    h.sheet(lambda u, v: lens(u, v), level(20, 10, 5), level(6, 3, 2), Look((0.020, 0.016, 0.012), LENS), out=(0, gy, gz))
    edge = [lens(u, 0) for u in np.linspace(0, 1, level(22, 11, 6))] + [lens(1, v) for v in np.linspace(0, 1, 5)[1:-1]] + [lens(u, 1) for u in np.linspace(1, 0, level(22, 11, 6))] + [lens(0, v) for v in np.linspace(1, 0, 5)[1:-1]]
    h.tube(edge, 0.0052, DARK, level(7, 5, 4), closed=True)
    hug = []
    for u in np.linspace(0, 1, level(20, 10, 6)): hug.append([lens(u, v) + [0, (v-0.5)*0.006, 0.0] for v in (0.0,)])
    inner = np.array([[q + np.array((0, 0, 0)), np.array((q[0]*0.97, q[1], q[2] + 0.018))] for q in edge]); inner = np.concatenate([inner, inner[:1]]); h.grid(inner, DARK, both=True)
    for s in (-1, 1):
        e = lens(0.5 + 0.5*s, 0.5); band(h, np.array(spline([e, shell(s*1.55, 0.02, 0.004), shell(s*2.2, 0.06, 0.004), shell(s*math.pi, 0.10, 0.004)], level(5, 3, 2))), np.array((0, 1, 0)), 0.0125, 0.0025, STRAP)


SECTIONS = ['Body', 'Hands', 'Head']


def build(coarsen, bake):
    """{(section, lod): arrays}"""
    global dressed
    dressed = dress(); P, N, C, F, W, T, part = dressed; out = {}
    tri = part['hand'][T].all(1); headT = part['head'][T].all(1)
    hidden = (P[:, 1] > body.head['eye.L'][1] + 0.060) & part['head']       # under the helmet
    T = T[~hidden[T].all(1) & ~part['boot'][T].any(1)]; tri = part['hand'][T].all(1); headT = part['head'][T].all(1)
    split = {'Hands': T[tri], 'Head': T[headT], 'Body': T[~tri & ~headT]}
    goal = {'Hands': (4200, 1100, 220), 'Head': (1900, 700, 200), 'Body': (7600, 2300, 620)}
    top4 = np.argsort(-W, axis=1)[:, :4]; w4 = np.take_along_axis(W, top4, 1); w4 /= w4.sum(1, keepdims=True)
    for lod in range(3):
        kit.LOD = lod; worn = gear(); chunks = {s: [] for s in SECTIONS}
        for s in SECTIONS:
            t = split[s].copy(); use = np.unique(t); m = np.full(len(P), -1); m[use] = np.arange(len(use)); t = m[t].astype(np.int32)
            e = np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), 1); u, cnt = np.unique(e, axis=0, return_counts=True); fixed = np.zeros(len(use), np.uint8); rim = np.unique(u[cnt == 1]); fixed[rim] = 1 if lod < 2 else 0
            v32 = np.ascontiguousarray(P[use], np.float32); t = np.ascontiguousarray(t)
            left = coarsen(v32.ravel(), len(use), t.ravel(), len(t), fixed, goal[s][lod]) if len(t) > goal[s][lod] else len(t)
            flat = t.reshape(-1, 3)[:left]
            chunks[s].append((P[use], np.c_[N[use], np.zeros(len(use))], C[use], np.c_[np.ones(len(use)), F[use], np.zeros(len(use))], flat, top4[use], w4[use]))
        for q in worn:
            if not q.n: continue
            a, b, c, d, t = q.arrays(); k = len(a); w = np.tile([1.0, 0, 0, 0], (k, 1)); bo = np.tile([B[q.bone], 0, 0, 0], (k, 1))
            if q.bone.endswith('Foot'): up = np.clip((a[:, 1] - 0.095)/0.06, 0, 1); w[:, 0] = 1 - up; w[:, 1] = up; bo[:, 1] = B[q.bone[0] + 'Shin']
            chunks[q.section].append((a, b, c, d, t, bo, w))
        whole = []
        for s in SECTIONS:
            base = np.cumsum([0] + [len(c[0]) for c in chunks[s]]); cat = [np.concatenate([c[i] for c in chunks[s]]) for i in (0, 1, 2, 3, 5, 6)]; tt = np.concatenate([c[4] + b0 for c, b0 in zip(chunks[s], base)])
            # one finish for each triangle
            cat = list(cat); fin = cat[3][:, 1]; f3 = fin[tt]; f = f3.max(1); bad = (f3 != f[:, None])
            if bad.any():
                extra = {}
                for i, k in zip(*np.nonzero(bad)):
                    key = (tt[i, k], f[i])
                    if key not in extra: extra[key] = len(cat[0]) + len(extra)
                    tt[i, k] = extra[key]
                src = np.array([k[0] for k in extra]); cat = [np.concatenate([x, x[src]]) for x in cat]; cat[3][-len(src):, 1] = [k[1] for k in extra]
                # and the colour that goes with it, or paint would bleed across the edge
                for i, k in zip(*np.nonzero(bad)):
                    j = [q for q in range(3) if not bad[i, q]][0]; cat[2][tt[i, k]] = cat[2][tt[i, j]]
            out[(s, lod)] = cat + [tt]; whole.append(cat[0][tt].reshape(-1, 9))
        if lod < 2:
            whole = np.concatenate(whole).astype(np.float32)
            for s in SECTIONS:
                o = out[(s, lod)]; sh = np.zeros(len(o[0]), np.float32); bake(o[0].astype(np.float32).ravel(), o[1][:, :3].astype(np.float32).ravel(), len(o[0]), whole.ravel(), len(whole), 0.14, 64 if lod == 0 else 32, sh); o[3][:, 0] = 0.15 + 0.85*np.clip(sh*1.10, 0, 1)**1.2
    return out


def rig_header():
    J = body.joints(); parent = {}
    for n in BONES:
        s = n[0] if n[0] in 'LR' and n not in ('Pelvis',) else ''
        if n == 'Pelvis': p = None
        elif n == 'Spine': p = 'Pelvis'
        elif n == 'Chest': p = 'Spine'
        elif n == 'Neck': p = 'Chest'
        elif n == 'Head': p = 'Neck'
        elif 'Finger' in n: p = s + 'Hand' if n[-1] == '0' else n[:-1] + str(int(n[-1]) - 1)
        else: p = {'UpperArm': 'Chest', 'Forearm': s + 'UpperArm', 'Twist': s + 'Forearm', 'Hand': s + 'Twist', 'Thigh': 'Pelvis', 'Shin': s + 'Thigh', 'Foot': s + 'Shin'}[n[1:]]
        parent[n] = -1 if p is None else B[p]
    tips = [[body.tail['finger%d-3.%s' % (f+1, s)] for f in range(5)] for s in 'LR']
    eye = (body.head['eye.L'] + body.head['eye.R'])/2; v = lambda q: '{%.4ff, %.4ff, %.4ff}' % tuple(q)
    t = '// Written by tools/models/build.py. Do not edit.\n#pragma once\n\n#include "../core/math.h"\n\nnamespace vern {\n\n// The soldier\'s skeleton: where each joint is on the model as it was made, standing, looking along -Z.\nenum class Bone : unsigned char {\n' + ''.join('    %s,\n' % n for n in BONES) + '};\n'
    t += 'inline constexpr int kBones = %d;\ninline constexpr signed char kBoneParent[kBones] = {%s};\n' % (len(BONES), ', '.join(str(parent[n]) for n in BONES))
    t += 'inline constexpr Vec3 kBoneAt[kBones] = {\n' + ''.join('    %s,\n' % v(J[n]) for n in BONES) + '};\n'
    t += 'inline constexpr Vec3 kFingertipAt[2][5] = {' + ', '.join('{' + ', '.join(v(q) for q in r) + '}' for r in tips) + '};\ninline constexpr Vec3 kEyesAt = %s;\n\n}  // namespace vern\n' % v(eye)
    return t
