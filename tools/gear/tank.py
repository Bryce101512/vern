"""The tank: a light one of today, closed in, whose crew looks out through armoured glass.
Flat armour modules over a plain box, a smooth gun, a remote machine gun, cameras and sensors on the roof.
Its measurements repeat physics/tank_spec.h; tests/test_game.cpp compares a few of them.

Hull parts are in the tank's space, turret parts in the turret's, gun parts from the trunnion (-Z along the barrel).
"""
import math, os, sys
import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models'))
import kit
from kit import Part, Look, rect, circle, rounded, unit, PAINT, STEEL, RUBBER, GLASS, LENS, GLOW, GUNMETAL, POLYMER, WEBBING, CLOTH, BRASS

BELLY, DECK, HALF_WIDE, HALF_LONG = 0.44, 1.50, 1.43, 2.62
WALL, RING_Z = 0.82, 0.20
BARREL, BREECH = 3.30, 0.62
SLOT = (-0.95, -0.07, 1.13, 1.34)          # the driver's window: x from, to, heights
CUPOLA = (0.50, 0.25, 0.30)                # x, z, radius inside
GUNNER_EYE = np.array((-0.58, 0.42, -0.52))

COAT = Look((0.215, 0.175, 0.115), PAINT)                # the same tan as the squad vehicle
COAT2 = Look((0.185, 0.151, 0.100), PAINT)
GRIT = Look((0.135, 0.112, 0.078), RUBBER)               # rough paint to walk on
DARK = Look((0.030, 0.030, 0.031), PAINT)
IRON = Look((0.11, 0.108, 0.105), STEEL)
BARE = Look((0.40, 0.39, 0.38), STEEL)
TRACK = Look((0.095, 0.088, 0.080), STEEL)
TYRE = Look((0.022, 0.022, 0.022), RUBBER)
BLACK = Look((0.018, 0.018, 0.019), POLYMER)
PANE = Look((0.006, 0.008, 0.009), GLASS)                # armoured glass seen from outside; from inside there is nothing in the way
EYE = Look((0.030, 0.016, 0.055), LENS)
LED = Look((0.78, 0.80, 0.82), LENS)
GREEN = Look((0.060, 0.066, 0.040), PAINT)
GUN = Look((0.040, 0.042, 0.045), GUNMETAL)
WHITE = Look((0.56, 0.565, 0.55), PAINT)                 # inside
GREY = Look((0.27, 0.28, 0.285), PAINT)
BOX = Look((0.070, 0.073, 0.076), PAINT)
PAD = Look((0.022, 0.022, 0.023), RUBBER)
CLOTH_ = Look((0.060, 0.062, 0.060), CLOTH)
RED = Look((0.42, 0.025, 0.018), PAINT)
LAMP = Look((0.95, 0.97, 1.0), GLOW)
TAN_BAG = Look((0.20, 0.17, 0.12), WEBBING)


def v3(*a): return np.array(a, float)
def on(a, b, c, d, u, v): return (a*(1-u) + b*u)*(1-v) + (d*(1-u) + c*u)*v      # a point in the face a b c d


def outward(q, mid):
    """A loop of corners, turned so that it faces away from `mid`."""
    q = [np.array(c, float) for c in q]
    m = sum(np.cross(q[i-1] - q[0], q[i] - q[0]) for i in range(len(q)))
    return q if m @ (np.mean(q, 0) - mid) > 0 else q[::-1]


def normal(q): return unit(sum(np.cross(q[i-1] - q[0], q[i] - q[0]) for i in range(len(q))))


def sheet(p, q, mid, look):
    """A single face that is seen from one side only: the one away from `mid`."""
    p.solid(outward(q, mid), [list(range(len(q)))], look, 0)


def lining(p, a, b, look):
    """The inside of a hole from loop a to loop b."""
    c = (np.mean(a, 0) + np.mean(b, 0)) / 2
    for i in range(len(a)):
        q = [a[i-1], a[i], b[i], b[i-1]]
        m = np.mean(q, 0); q = outward(q, m + (m - c)); p.solid(q, [[0, 1, 2, 3]], look, 0)


def frame(p, hole, n, wide, high, look, bevel=0.006):
    """A raised border round a window, standing `high` out of its face along n."""
    c = np.mean(hole, 0)
    out = []
    k = len(hole)
    for i in range(k):
        e0, e1 = unit(hole[i] - hole[i-1]), unit(hole[(i+1) % k] - hole[i])
        o0, o1 = np.cross(e0, n), np.cross(e1, n)
        if o0 @ (hole[i] - c) < 0: o0, o1 = -o0, -o1
        out.append(hole[i] + (o0 + o1) * wide / max(1 + o0 @ o1, 0.3))
    q = [v + n*high for v in out]; h = [v + n*high for v in hole]
    if normal(q) @ n < 0: q = q[::-1]
    p.plate(q, high + 0.012, look, [h], bevel=bevel)


def screws(p, q, n, look=COAT2, r=0.010, inset=0.035):
    c = np.mean(q, 0)
    for v in q: p.bolt(v + unit(c - v)*inset, n, r, look)


def eyelet(p, at, along, up, look=COAT2, r=0.030):
    """An eye to lift it by."""
    at, a, u = np.array(at, float), unit(along), unit(up)
    p.tube([at - a*r, at - a*r + u*r*1.0, at - a*r*0.6 + u*r*1.7, at + a*r*0.6 + u*r*1.7, at + a*r + u*r*1.0, at + a*r], 0.010, look, 7)


def camera(p, at, toward, r=0.030):
    """A small camera in a hooded case."""
    z = unit(toward); x = unit(np.cross([0, 1, 0], z)); y = np.cross(z, x)
    p.stack.append((p.stack[-1][0] @ np.c_[x, y, z], p.stack[-1][0] @ np.array(at, float) + p.stack[-1][1]))
    p.box((-r*1.25, -r*1.25, -r*2.6), (r*1.25, r*1.25, 0), BLACK, r*0.25); p.box((-r*1.35, r*1.2, -r*2.2), (r*1.35, r*1.45, r*0.8), BLACK, r*0.1)
    p.lathe([(r, 0), (r, 0.006), (r*0.85, 0.008), (r*0.8, 0.002)], BLACK, 16); p.lathe([(r*0.8, 0.002), (r*0.4, 0.007), (0, 0.009)], EYE, 16, crease=80)
    p.stack.pop()


# ------------------------------------------------------------------ the hull

def front(x, y): k = (y - 1.09) / (DECK - 1.09); return v3(x, y, -1.80 + 0.22*k)


def hull():
    p = Part('TankHull', ao=0.45)
    w = HALF_WIDE
    # A box between the tracks, and a wide one above them with the driver's window in front.
    p.prism([(-2.02, BELLY), (2.40, BELLY), (2.60, 0.98), (-2.52, 0.98), (-2.64, 0.84)], -0.94, 0.94, COAT, 0.012, axis='x', drop=lambda n, c: n[1] > 0.9)
    prof = [(-2.52, 0.97), (-1.80, 1.09), (-1.58, DECK), (1.45, DECK), (2.52, 1.43), (2.61, 0.97)]
    n = len(prof); V = [v3(-w, y, z) for z, y in prof] + [v3(w, y, z) for z, y in prof]
    F = [[[i, i+n, (i+1) % n + n, (i+1) % n]] for i in range(n)] + [[list(range(n))], [list(range(n, 2*n))[::-1]]]
    x0, x1, y0, y1 = SLOT
    hole = [front(x0, y0), front(x1, y0), front(x1, y1), front(x0, y1)]
    k = len(V); V += hole; F[1].append([k, k+1, k+2, k+3])
    k = len(V); V += [v3(0.93*math.cos(t), DECK, RING_Z + 0.93*math.sin(t)) for t in np.linspace(0, 2*math.pi, 33)[:-1]]; F[2].append(list(range(k, k+32)))
    closed_box(p, V, F, 2*n, COAT, 0.014, skip=[n-1, n, n+1])
    fn = unit(np.cross(front(0, DECK) - front(0, 1.09), (1, 0, 0))); fn = fn if fn[2] < 0 else -fn
    inner = [v - fn*0.10 for v in hole]
    lining(p, [v + fn*0.02 for v in hole], inner, DARK)
    # One dark band of armoured glass across the front. Its right half is a cover with the same look.
    for a, b in ((x0, x1), (-x1, -x0)):
        q = [front(a, y0), front(b, y0), front(b, y1), front(a, y1)]
        frame(p, q, fn, 0.045, 0.034, DARK, 0.008)
        sheet(p, [v + fn*0.016 for v in q], v3(0, 1, 0), PANE)
        for t in (0.25, 0.75):
            for e in (0, 1): p.bolt(on(*q, t, e) + fn*0.034 + v3(0, 0.022 if e else -0.022, 0), fn, 0.008, IRON)
    p.plate(outward([front(-0.030, y0-0.02) + fn*0.05, front(0.030, y0-0.02) + fn*0.05, front(0.030, y1+0.02) + fn*0.05, front(-0.030, y1+0.02) + fn*0.05], v3(0, 1, 0)), 0.05, COAT, bevel=0.008)
    # A brow over it, with lamps and cameras underneath.
    p.prism([(-1.700, 1.398), (-1.655, 1.498), (-1.600, 1.530), (-1.40, 1.530), (-1.40, 1.49), (-1.58, 1.47)], -1.10, 1.10, COAT, 0.008, axis='x')
    for x in (-1.02, 0.0, 1.02): camera(p, front(x, 1.245) + fn*0.085 if x else front(0, 1.28) + fn*0.11, fn + v3(0, -0.15, 0), 0.026)
    for x in (-0.55, 0.55): p.box((x-0.14, 1.462, -1.688), (x+0.14, 1.486, -1.672), LED, 0.003); p.box((x-0.15, 1.455, -1.680), (x+0.15, 1.494, -1.655), BLACK, 0.004)
    # Glacis: two slabs with a walkway between them.
    ga, gb = v3(0, 0.97, -2.52), v3(0, 1.09, -1.80); gn = unit(np.cross(gb - ga, (1, 0, 0))); gn = gn if gn[1] > 0 else -gn
    at = lambda x, t: ga + (gb - ga)*t + v3(x, 0, 0)
    for s in (-1, 1):
        q = [at(s*0.12, 0.10), at(s*0.90, 0.10), at(s*0.90, 0.70), at(s*0.72, 0.86), at(s*0.12, 0.86)]
        q = [v + gn*0.055 for v in q]; q = q if normal(q) @ gn > 0 else q[::-1]
        p.plate(q, 0.055, COAT, bevel=0.012); screws(p, q, gn, COAT2, 0.012, 0.055)
        eyelet(p, at(s*0.50, 0.90) + gn*0.005, (1, 0, 0), gn)
        g = [at(s*0.20, 0.20), at(s*0.66, 0.20), at(s*0.66, 0.76), at(s*0.20, 0.76)]; g = [v + gn*0.0562 for v in g]; g = g if normal(g) @ gn > 0 else g[::-1]
        p.solid(g, [[0, 1, 2, 3]], GRIT, 0)
    # Nose: a thick lower plate, hooks, shackles.
    p.prism([(-2.66, 0.845), (-2.60, 0.960), (-2.50, 0.965), (-2.50, 0.84)], -0.96, 0.96, COAT, 0.010, axis='x')
    lo = [v3(-0.80, 0.50, -2.13), v3(0.80, 0.50, -2.13), v3(0.80, 0.80, -2.575), v3(-0.80, 0.80, -2.575)]
    ln = unit(v3(0, -0.83, -0.56)); q = [v + ln*0.045 for v in lo]; q = q if normal(q) @ ln > 0 else q[::-1]; p.plate(q, 0.05, COAT, bevel=0.012)

    def nose():
        with p.at((0.70, 0.745, -2.58)):
            for a, b in ((-0.045, -0.018), (0.018, 0.045)): p.prism([(-0.13, -0.05), (0.06, -0.085), (0.06, 0.085), (-0.13, 0.05)], a, b, IRON, 0.005, axis='x', holes=[circle(0.026, 12, (-0.080, 0))])
            p.rod((-0.07, 0, -0.080), (0.07, 0, -0.080), 0.021, BARE, n=12, bevel=0.003)
            p.tube([(-0.065, 0, -0.080), (-0.065, -0.03, -0.15), (-0.03, -0.05, -0.205), (0.03, -0.05, -0.205), (0.065, -0.03, -0.15), (0.065, 0, -0.080)], 0.016, IRON, 9)
        # Mudguards, with lamps let into their fronts.
        p.prism([(-2.50, 0.960), (-2.60, 0.955), (-2.66, 0.925), (-2.66, 1.015), (-2.58, 1.105), (-2.40, 1.130), (-1.78, 1.150), (-1.78, 1.05)], 0.97, w + 0.020, COAT, 0.012, axis='x')
        p.box((1.010, 0.945, -2.672), (1.400, 1.005, -2.640), BLACK, 0.006)
        for x in (1.055, 1.125, 1.195): p.box((x-0.028, 0.953, -2.676), (x+0.028, 0.997, -2.668), LED, 0.004)
        p.box((1.245, 0.953, -2.676), (1.310, 0.997, -2.668), EYE, 0.004); p.box((1.330, 0.953, -2.676), (1.388, 0.997, -2.668), Look((0.55, 0.22, 0.02), LENS), 0.004)
        p.tube([(0.995, 0.93, -2.66), (0.995, 0.93, -2.715), (0.995, 1.03, -2.700), (1.415, 1.03, -2.700), (1.415, 0.93, -2.715), (1.415, 0.93, -2.66)], 0.008, COAT2, 7)
        p.box((0.985, 0.60, -2.632), (1.425, 0.955, -2.618), TYRE, 0.004)
        p.plate([v3(1.02, 1.1455, -1.95), v3(1.40, 1.1455, -1.95), v3(1.40, 1.131, -2.36), v3(1.02, 1.131, -2.36)], 0.004, GRIT, bevel=0)
    p.both_sides(nose)

    # ---- sides
    def side():
        x = w
        # Armour modules, each a slab with slanting edges; the skirt under them covers the track.
        cells = [(-2.34, -1.55), (-1.535, -0.745), (-0.73, 0.06), (0.075, 0.865), (0.88, 1.67), (1.685, 2.46)]
        for i, (a, b) in enumerate(cells):
            low, high, t = 1.005, 1.455, 0.050
            if i == 0:  # follows the slope of the front
                p.prism([(a, low), (b, low), (b, high), (-1.615, high), (-1.795, 1.135), (a, 1.085)], x - 0.02, x + t, COAT, 0.012, axis='x')
                for zz, yy in ((a + 0.07, 1.045), (b - 0.09, 1.08), (b - 0.07, 1.36), (-1.90, 1.07)): p.bolt((x + t, yy, zz), (1, 0, 0), 0.013, COAT2)
            else:
                V = [(x, low, a), (x, low, b), (x, high, b), (x, high, a), (x + t, low + 0.030, a + 0.030), (x + t, low + 0.030, b - 0.030), (x + t, high - 0.050, b - 0.030), (x + t, high - 0.050, a + 0.030)]
                p.solid(V, [[4, 7, 6, 5], [0, 4, 5, 1], [1, 5, 6, 2], [2, 6, 7, 3], [3, 7, 4, 0]], COAT, 0.009, crease=12)
                for zz in (a + 0.10, b - 0.09):
                    for yy in (low + 0.075, high - 0.11): p.bolt((x + t, yy, zz), (1, 0, 0), 0.013, COAT2)
            k = 0.040 if i < 3 else 0.018
            p.prism([(a, 0.995), (b, 0.995), (b, 0.66), (b - 0.05, 0.62), (a + 0.05, 0.62), (a, 0.66)], x - 0.012, x + k, COAT, 0.008, axis='x')
            for zz in (a + 0.10, b - 0.10):
                for yy in (0.93, 0.70): p.bolt((x + k, yy, zz), (1, 0, 0), 0.012, COAT2)
            p.prism([(a + 0.015, 0.64), (b - 0.015, 0.64), (b - 0.015, 0.50), (a + 0.015, 0.50)], x - 0.008, x + 0.004, TYRE, 0.002, axis='x')
            if i in (1, 3): p.box((x + k, 0.655, (a+b)/2 - 0.13), (x + k + 0.055, 0.672, (a+b)/2 + 0.13), IRON, 0.004); p.tube([(x + k, 0.60, (a+b)/2 - 0.10), (x + k + 0.045, 0.60, (a+b)/2 - 0.10), (x + k + 0.045, 0.60, (a+b)/2 + 0.10), (x + k, 0.60, (a+b)/2 + 0.10)], 0.009, IRON, 7)   # steps
        # Floor of the mudguard, seen from below.
        p.box((0.94, 0.955, -2.50), (x, 0.975, 2.58), COAT2, 0, skip='-x +x -z +z +y')
        for z in (-1.35, 0.0, 1.35): p.rod((0.94, 0.90, z), (1.34, 0.90, z), 0.085, TYRE, n=14, bevel=0.01)
        for i in range(6): z = -1.75 + 0.70*i; p.rod((0.93, 0.56, z + 0.24), (1.02, 0.56, z + 0.24), 0.075, IRON, n=14, bevel=0.01)
        # Lockers on the edge of the deck, out of the turret's way.
        for a, b in ((-1.02, -0.42), (-0.40, 0.44), (0.46, 1.34)):
            p.box((1.135, DECK - 0.01, a), (1.420, DECK + 0.085, b), COAT, 0.012); p.box((1.130, DECK + 0.085, a - 0.005), (1.425, DECK + 0.100, b + 0.005), COAT, 0.006)
            for zz in (a + 0.13, b - 0.13): p.box((1.418, DECK + 0.030, zz - 0.028), (1.432, DECK + 0.095, zz + 0.028), IRON, 0.004)
        p.box((1.03, DECK - 0.05, 1.50), (1.42, DECK + 0.12, 2.28), COAT, 0.014); p.box((1.02, DECK + 0.12, 1.49), (1.43, DECK + 0.136, 2.29), COAT, 0.006)
        for z in (1.66, 2.10): p.box((1.42, DECK + 0.03, z - 0.03), (1.436, DECK + 0.14, z + 0.03), IRON, 0.004)
        # Back: lamps, hooks, a mud flap.
        p.box((1.10, 1.245, 2.545), (1.40, 1.345, 2.605), BLACK, 0.010)
        for a, b, c in ((1.115, 1.205, (0.42, 0.010, 0.008)), (1.215, 1.295, (0.52, 0.20, 0.015)), (1.305, 1.385, (0.60, 0.60, 0.58))): p.box((a, 1.262, 2.602), (b, 1.328, 2.612), Look(c, LENS), 0.004)
        p.tube([(1.085, 1.21, 2.56), (1.085, 1.21, 2.655), (1.085, 1.38, 2.645), (1.415, 1.38, 2.645), (1.415, 1.21, 2.655), (1.415, 1.21, 2.56)], 0.008, COAT2, 7)
        with p.at((0.66, 0.72, 2.50)):
            for a, b in ((-0.045, -0.018), (0.018, 0.045)): p.prism([(-0.06, -0.085), (0.15, -0.05), (0.15, 0.05), (-0.06, 0.085)], a, b, IRON, 0.005, axis='x', holes=[circle(0.026, 12, (0.10, 0))])
            p.rod((-0.07, 0, 0.10), (0.07, 0, 0.10), 0.021, BARE, n=12, bevel=0.003)
            p.tube([(-0.065, 0, 0.10), (-0.065, -0.03, 0.17), (-0.03, -0.05, 0.225), (0.03, -0.05, 0.225), (0.065, -0.03, 0.17), (0.065, 0, 0.10)], 0.016, IRON, 9)
        p.box((0.985, 0.58, 2.605), (1.425, 0.975, 2.620), TYRE, 0.004)
        # Louvres where the exhaust leaves.
        p.box((0.30, 1.03, 2.545), (0.98, 1.385, 2.640), COAT, 0.014); p.box((0.335, 1.060, 2.636), (0.945, 1.355, 2.642), BLACK, 0)
        for i in range(7):
            with p.at((0.64, 1.082 + 0.0425*i, 2.640), ((1, 0, 0), 0.7)): p.box((-0.305, -0.020, -0.003), (0.305, 0.020, 0.003), COAT2, 0)
        eyelet(p, (1.0, DECK + 0.0, -1.50), (0, 0, 1), (0, 1, 0)); eyelet(p, (0.96, 1.43, 2.40), (0, 0, 1), (0, 1, 0))
    p.both_sides(side)
    # A telephone for the infantry, a jack, tow cables along the back.
    p.box((-0.24, 1.08, 2.56), (-0.02, 1.34, 2.665), COAT, 0.010); p.box((-0.225, 1.10, 2.663), (-0.035, 1.325, 2.672), COAT2, 0.006); p.box((-0.07, 1.19, 2.668), (-0.045, 1.24, 2.690), IRON, 0.004)
    p.box((0.02, 1.08, 2.56), (0.24, 1.34, 2.650), GREEN, 0.010); p.rod((0.06, 1.21, 2.67), (0.20, 1.21, 2.67), 0.030, IRON, n=12, bevel=0.004)
    for s in (-1, 1):
        q = [(s*0.70, 0.82, 2.60), (s*0.55, 0.92, 2.63), (s*0.20, 0.965, 2.645), (s*-0.10, 0.955 - 0.03*s, 2.645), (s*-0.40, 0.90 - 0.03*s, 2.64)]
        p.tube([np.array(a)*(1-t) + np.array(b)*t for a, b in zip(q, q[1:]) for t in (0, 0.33, 0.66)] + [q[-1]], 0.017, IRON, 8)
    for x in (-0.45, 0.0, 0.45): p.box((x-0.03, 0.90, 2.595), (x+0.03, 1.00, 2.670), COAT2, 0.005)

    # ---- the top
    p.prism(rounded(-0.77, -1.40, -0.23, -0.98, 0.07, 4), DECK - 0.01, DECK + 0.034, COAT, 0.012, axis='y')          # the driver's hatch
    p.tube([(-0.60, DECK + 0.03, -1.06), (-0.60, DECK + 0.075, -1.06), (-0.40, DECK + 0.075, -1.06), (-0.40, DECK + 0.03, -1.06)], 0.010, IRON, 7)
    for x in (-0.66, -0.34): p.box((x-0.045, DECK + 0.01, -1.02), (x+0.045, DECK + 0.050, -0.94), COAT2, 0.008)
    for x in (-0.68, -0.50, -0.32):
        p.box((x-0.075, DECK, -1.535), (x+0.075, DECK + 0.075, -1.435), COAT, 0.010); p.box((x-0.060, DECK + 0.018, -1.5395), (x+0.060, DECK + 0.064, -1.534), PANE, 0.002)
    p.prism([(0.24, -1.42), (0.96, -1.42), (0.96, -0.96), (0.24, -0.96)], DECK - 0.01, DECK + 0.020, COAT, 0.008, axis='y')
    for c in ((0.29, -1.37), (0.91, -1.37), (0.29, -1.01), (0.91, -1.01), (0.60, -1.37), (0.60, -1.01)): p.bolt((c[0], DECK + 0.020, c[1]), (0, 1, 0), 0.012, COAT2)
    p.prism([(0.33, -1.33), (0.87, -1.33), (0.87, -1.05), (0.33, -1.05)], DECK + 0.019, DECK + 0.0215, GRIT, 0, axis='y')
    with p.at((0, DECK, RING_Z)): p.lathe([(1.00, 0.018), (1.10, 0.018), (1.12, 0.006), (1.12, -0.01)][::-1], COAT2, 48, axis='y', wear=0.5)
    # Two fans over the engine.
    slope = math.atan2(0.07, 1.07)
    with p.at((0, DECK, 1.45), ((1, 0, 0), slope)):
        for s in (-1, 1):
            c = (s*0.50, 0.60)
            p.prism(rect(c[0] - 0.44, 0.13, c[0] + 0.44, 1.03), -0.012, 0.020, COAT, 0.008, axis='y', holes=[circle(0.345, 40, c)])
            with p.at((c[0], 0, c[1])):
                p.lathe([(0.385, 0.018), (0.385, 0.040), (0.372, 0.050), (0.345, 0.050), (0.345, -0.05)][::-1], COAT, 44, axis='y', wear=0.4)
                p.lathe([(0.345, -0.045), (0, -0.045)][::-1], BLACK, 24, axis='y')
                for r in (0.07, 0.125, 0.18, 0.235, 0.29): p.lathe([(r + 0.004, 0.012), (r + 0.004, 0.030), (r - 0.004, 0.030), (r - 0.004, 0.012)], COAT2, 30, axis='y')
                for k in range(16):
                    a = 2*math.pi*k/16
                    with p.at((0, 0, 0), ((0, 1, 0), a)): p.box((0.055, 0.010, -0.005), (0.350, 0.036, 0.005), COAT2, 0.001)
                p.lathe([(0.058, 0.0), (0.058, 0.036), (0.045, 0.044), (0, 0.044)], COAT2, 20, axis='y', wear=0.4)
            for e in ((c[0] - 0.40, 0.17), (c[0] + 0.40, 0.17), (c[0] - 0.40, 0.99), (c[0] + 0.40, 0.99)): p.bolt((e[0], 0.020, e[1]), (0, 1, 0), 0.013, COAT2)
        for x in (-0.985, 0.985): 
            with p.at((x, 0, 0.02)): p.lathe([(0.050, -0.01), (0.050, 0.022), (0.042, 0.028), (0.0, 0.028)], RED, 18, axis='y', wear=0.4)
    for s in (-1, 1): p.prism([(s*0.15, 1.32), (s*0.90, 1.32), (s*0.90, 1.43), (s*0.15, 1.43)], DECK - 0.005, DECK + 0.016, COAT2, 0.004, axis='y')
    # Rails to climb in by. The game paints the one you may take.
    for s, z in ((-1, -1.30), (-1, 0.40), (1, 0.40)): p.tube([(s*1.47, 1.22, z - 0.17), (s*1.50, 1.22, z - 0.155), (s*1.51, 1.22, z - 0.13), (s*1.51, 1.22, z + 0.13), (s*1.50, 1.22, z + 0.155), (s*1.47, 1.22, z + 0.17)], 0.014, IRON, 8)
    return p


def closed_box(p, V, F, solid_corners, look, bevel, skip=(), crease=20):
    """Faces with holes, whichever way round they were given: turned to look outward."""
    VV = np.array(V, float); mid = VV[:solid_corners].mean(0)
    for f in F:
        l = VV[f[0]]; m = sum(np.cross(l[i-1] - l[0], l[i] - l[0]) for i in range(len(l)))
        if m @ (l.mean(0) - mid) < 0: f[0] = f[0][::-1]; m = -m
        for h in range(1, len(f)):
            q = VV[f[h]]
            if sum(np.cross(q[i-1] - q[0], q[i] - q[0]) for i in range(len(q))) @ m > 0: f[h] = f[h][::-1]
    p.solid(V, F, look, bevel, crease=crease, skip=skip)


# ------------------------------------------------------------------ running gear

def link():
    p = Part('TankLink', ao=0.10); w, h = 0.215, 0.09
    for s in (-1, 1):
        p.box((s*0.110 - 0.097, -0.016, -h*0.80), (s*0.110 + 0.097, 0.014, h*0.80), TRACK, 0.005, skip='+y')
        p.prism([(-h*0.62, -0.016), (-h*0.50, -0.042), (h*0.50, -0.042), (h*0.62, -0.016)], s*0.110 - 0.080, s*0.110 + 0.080, TYRE, 0.005, axis='x', drop=lambda n, c: n[1] > 0.9)
        p.box((s*(w - 0.004) - 0.014, -0.020, -h*0.35), (s*(w - 0.004) + 0.014, 0.020, h*1.10), TRACK, 0.005)
    p.box((-0.205, 0.0135, -h*0.78), (0.215, 0.0145, h*0.78), TRACK, 0, skip='-x +x -z +z -y')
    p.rod((-w, 0, h), (w, 0, h), 0.014, IRON, n=6, caps=False)
    p.prism([(-0.045, 0.01), (0.045, 0.01), (0.020, 0.085), (-0.020, 0.085)], -0.014, 0.014, TRACK, 0.004, axis='x')
    return p


def wheel():
    """Two discs with rubber rims. The axle points along X; the outside is +X."""
    p = Part('TankWheel', ao=0.15); r, n = 0.288, 36
    for x0, x1 in ((-0.17, -0.03), (0.03, 0.17)):
        p.lathe([(r-0.045, x0), (r-0.010, x0), (r, x0+0.012), (r, x1-0.012), (r-0.010, x1), (r-0.045, x1)], TYRE, n, axis='x')
    p.lathe([(0.243, 0.170), (0.236, 0.176), (0.228, 0.168), (0.222, 0.132), (0.205, 0.112), (0.165, 0.100), (0.118, 0.104), (0.108, 0.118), (0.104, 0.150)], COAT, n, axis='x', wear=0.4)
    p.lathe([(0.243, -0.17), (0.230, -0.155), (0.20, -0.10), (0.05, -0.10)][::-1], COAT2, n, axis='x')
    p.lathe([(0.243, 0.03), (0.10, 0.02)], COAT2, 20, axis='x'); p.lathe([(0.243, -0.03), (0.10, -0.02)][::-1], COAT2, 20, axis='x')
    p.lathe([(0.104, 0.150), (0.104, 0.186), (0.094, 0.196), (0.040, 0.200), (0.036, 0.210), (0, 0.211)], COAT2, 24, axis='x', wear=0.5)
    for i in range(10):
        a = 2*math.pi*i/10; p.bolt((0.104, 0.140*math.cos(a), 0.140*math.sin(a)), (1, 0, 0), 0.013, IRON, h=0.016)
    for i in range(6): a = 2*math.pi*(i+.5)/6; p.bolt((0.197, 0.068*math.cos(a), 0.068*math.sin(a)), (1, 0, 0), 0.008, IRON)
    return p


def sprocket():
    p = Part('TankSprocket', ao=0.15); n = 11
    for x in (-0.13, 0.13):
        o = []
        for i in range(n):
            for da, r in ((-0.30, 0.225), (-0.14, 0.292), (0.14, 0.292), (0.30, 0.225)): a = 2*math.pi*(i + da)/n; o.append((r*math.sin(a), r*math.cos(a)))
        p.prism(o, x-0.016, x+0.016, BARE.but(rgb=(0.20, 0.195, 0.19)), 0.004, axis='x')
    p.lathe([(0.20, -0.13), (0.20, 0.13)], IRON, 24, axis='x')
    p.lathe([(0.205, 0.145), (0.17, 0.15), (0.14, 0.19), (0.07, 0.205), (0, 0.205)], COAT, 24, axis='x', wear=0.4)
    for i in range(8): a = 2*math.pi*i/8; p.bolt((0.168, 0.155*math.cos(a), 0.155*math.sin(a)), (1, 0.3*math.cos(a), 0.3*math.sin(a)), 0.012, IRON, h=0.014)
    return p


# ------------------------------------------------------------------ the turret

# The box the crew sits in: corners at the ring and at the roof, going round from the right of the gun.
LOW = [(0.30, -1.26), (0.98, -1.08), (1.13, -0.50), (1.10, 0.82), (0.82, 1.30), (-0.82, 1.30), (-1.10, 0.82), (-1.13, -0.50), (-0.98, -1.08), (-0.30, -1.26)]
HIGH = [(0.27, -0.90), (0.84, -0.78), (0.95, -0.38), (0.93, 0.74), (0.70, 1.20), (-0.70, 1.20), (-0.93, 0.74), (-0.95, -0.38), (-0.84, -0.78), (-0.27, -0.90)]
GUNNER = (0.10, 0.88, 0.33, 0.66)   # the gunner's window in the plate left of the gun: along it from, to; up it from, to
# What stands round it: heights of the lower edge, the sharp rim and the roof, and the outline at each.
RIM = (0.245, 0.300)
BOTTOM = [(0.310, -1.250), (0.935, -1.100), (1.110, -0.560), (1.090, 1.060), (0.930, 1.980)]
EDGE = [(0.325, -1.620), (1.010, -1.420), (1.270, -0.740), (1.265, 1.100), (1.120, 2.060)]
TOP = [(0.280, -0.900), (0.835, -0.785), (0.955, -0.385), (0.935, 1.040), (0.850, 1.930)]


def turret_shape(inset=0.0, y0=0.05, y1=WALL):
    lo, hi = [], []
    for (x, z), (X, Z) in zip(LOW, HIGH):
        k = 1 - inset / math.hypot(x, z); K = 1 - inset / math.hypot(X, Z)
        lo.append(v3(x*k, y0, z*k)); hi.append(v3(X*K, y1, Z*K))
    return lo, hi


def window(lo, hi):
    """Corners of the gunner's window. lo[9]-lo[8] is the plate left of the gun."""
    a, b, c, d = lo[9], lo[8], hi[8], hi[9]; u0, u1, v0, v1 = GUNNER
    return [on(a, b, c, d, u0, v0), on(a, b, c, d, u1, v0), on(a, b, c, d, u1, v1), on(a, b, c, d, u0, v1)]


def ring(i, y):
    """Corner i of the modules' outline at height y: on the roof, on the rim or at the bottom."""
    x, z = (TOP if y >= WALL - 1e-6 else EDGE if y >= RIM[0] - 1e-6 else BOTTOM)[i]
    return v3(x, y, z)


def module(p, i, j, u0, u1, look=COAT, hole=None, bevel=0.014, y0=0.055):
    """One block of armour between corners i and j of the outline, from u0 to u1 along it."""
    at = lambda u, y: ring(i, y)*(1-u) + ring(j, y)*u
    V = [at(u, y) for u in (u0, u1) for y in (y0, RIM[0], RIM[1], WALL)]
    F = [[[0, 1, 5, 4]], [[1, 2, 6, 5]], [[2, 3, 7, 6]], [[0, 1, 2, 3]], [[4, 5, 6, 7]], [[3, 7, 4, 0]]]
    V = V + (hole or [])
    if hole: F[2].append([8, 9, 10, 11])
    closed_box(p, V, F, 8, look, bevel, skip=[5], crease=10)
    up = [at(u0, RIM[1]), at(u1, RIM[1]), at(u1, WALL), at(u0, WALL)]
    return outward(up, v3(0, 0.3, 0.2))


def turret():
    p = Part('TankTurret', ao=0.45); lo, hi = turret_shape(); n = len(lo)
    inner = window(lo, hi)
    V = lo + hi + inner
    F = [[[i, i+n, (i+1) % n + n, (i+1) % n]] for i in range(n)]; F[8].append([2*n, 2*n+1, 2*n+2, 2*n+3])
    cx, cz, cr = CUPOLA; k = len(V); V += [v3(cx + (cr+0.02)*math.cos(t), WALL, cz + (cr+0.02)*math.sin(t)) for t in np.linspace(0, 2*math.pi, 21)[:-1]]
    F.append([list(range(n, 2*n))[::-1], list(range(k, k+20))]); F.append([list(range(n))])
    closed_box(p, V, F, 2*n, COAT, 0.012, skip=[n+1], crease=12)
    # The window goes on through the cheek in front of it, wider toward the outside.
    a, b, c, d = (v*[-1, 1, 1] for v in (ring(0, RIM[1]), ring(1, RIM[1]), ring(1, WALL), ring(0, WALL)))
    fn = normal(outward([a, b, c, d], v3(0, 0.3, 0.2)))
    through = [GUNNER_EYE + (v - GUNNER_EYE) * ((a - GUNNER_EYE) @ fn) / ((v - GUNNER_EYE) @ fn) for v in inner]
    m = np.mean(through, 0); through = [m + (v - m)*1.12 for v in through]
    # Kept within the plate.
    def inside(v):
        t = np.clip((v[1] - RIM[1]) / (WALL - RIM[1]), 0.06, 0.80); l, r = a*(1-t) + d*t, b*(1-t) + c*t
        s = np.clip((v[0] - l[0]) / (r[0] - l[0]), 0.07, 0.93); return l*(1-s) + r*s
    through = [inside(v) for v in through]
    lining(p, through, inner, DARK)
    for s in (-1, 1):
        flip = v3(s*-1, 1, 1)
        with (p.mirrored() if s < 0 else p.at()):
            hole = [v*[-1, 1, 1] for v in through]
            cheek = module(p, 0, 1, 0.0, 0.994, hole=hole if s < 0 else None)
            g = normal(cheek)
            frame(p, hole, g, 0.030, 0.016, DARK, 0.006); sheet(p, [v + g*0.006 for v in hole], v3(0, 0.3, 0.2), PANE)
            corner = module(p, 1, 2, 0.008, 0.992)
            sides = [module(p, 2, 3, e0 + 0.004, e1 - 0.004) for e0, e1 in ((0, 0.34), (0.34, 0.67), (0.67, 1.0))]
            back = module(p, 3, 4, 0.008, 1.0, y0=0.150)
            for q in [corner] + sides + [back]:
                g = normal(q); screws(p, q, g, COAT2, 0.012, 0.075)
            for q in (cheek, sides[1], back): e = (q[2] + q[3])/2 if q[2][1] > 0.7 else (q[0] + q[1])/2; eyelet(p, e + v3(-0.03, -0.006, 0), q[1] - q[0], (0, 1, 0))
            # Smoke launchers, leaning out over the corner.
            g = normal(corner); mid = np.mean(corner, 0); along = unit(corner[1] - corner[0]); along = along if along[2] < 0 else -along; top = np.cross(g, along); top = top if top[1] > 0 else -top
            p.stack.append((p.stack[-1][0] @ np.c_[along, top, np.cross(along, top)], p.stack[-1][0] @ (mid + g*0.02) + p.stack[-1][1]))
            sgn = 1 if np.cross(along, top) @ g > 0 else -1
            p.box((-0.19, -0.085, -0.03*sgn if sgn > 0 else -0.05), (0.19, 0.085, 0.05 if sgn > 0 else 0.03), COAT2, 0.010)
            for kx in range(4):
                for ky in range(2):
                    with p.at((-0.135 + 0.09*kx, -0.040 + 0.080*ky, 0.045*sgn), ((0, 1, 0), 0.0 if sgn > 0 else math.pi), ((1, 0, 0), -0.55)): smoke_pot(p)
            p.stack.pop()
            # A flat radar that watches for rockets, and the launcher that stops them.
            q = sides[0]; g = normal(q); c0 = on(*order(q), 0.5, 0.60)
            panel(p, c0, g, 0.155, 0.110)
            q = back; g = normal(q); panel(p, on(*order(q), 0.30, 0.56), g, 0.140, 0.110)
            q = sides[2]; g = normal(q); c0 = on(*order(q), 0.5, 0.62)
            with lie(p, c0, g): p.box((-0.17, -0.095, -0.01), (0.17, 0.095, 0.085), COAT, 0.016); [(p.rod((x, 0, 0.08), (x, 0, 0.100), 0.050, DARK, n=20, bevel=0.004), p.rod((x, 0, 0.0995), (x, 0, 0.101), 0.038, TYRE, n=20)) for x in (-0.085, 0.085)]
            # Aerials on the back corners.
            with p.at((0.74, WALL, 1.72)):
                p.lathe([(0.050, -0.01), (0.050, 0.020), (0.034, 0.040), (0.030, 0.13), (0.014, 0.16)], BLACK, 14, axis='y'); p.rod((0, 0.15, 0), (0, 1.35, 0.08), 0.006, BLACK, r2=0.003, n=6)
    # The space between the modules and the box: roof over it at the back, a floor under it.
    p.prism([(-0.82, 1.18), (0.82, 1.18), (0.845, 1.925), (-0.845, 1.925)], WALL - 0.06, WALL - 0.002, COAT, 0.010, axis='y')
    p.prism([(-1.00, 1.22), (1.00, 1.22), (0.93, 1.97), (-0.93, 1.97)], 0.150, 0.170, COAT2, 0.006, axis='y')
    q = [v3(-0.93, 0.155, 1.98), v3(0.93, 0.155, 1.98), v3(1.115, RIM[0], 2.06), v3(1.115, RIM[1], 2.06), v3(0.845, WALL - 0.004, 1.93), v3(-0.845, WALL - 0.004, 1.93), v3(-1.115, RIM[1], 2.06), v3(-1.115, RIM[0], 2.06)]
    p.solid([v + v3(0, 0, -0.004) for v in q], [[0, 1, 2, 7], [7, 2, 3, 6], [6, 3, 4, 5]], COAT, 0, crease=10)
    # Two lids in the roof behind, made to blow off; a cooler; the crew's things in a basket.
    for x in (-0.41, 0.41):
        p.prism(rounded(x - 0.37, 1.30, x + 0.37, 1.86, 0.03, 2), WALL - 0.01, WALL + 0.020, COAT, 0.008, axis='y')
        for dx in (-0.33, 0, 0.33):
            for z in (1.335, 1.825): p.bolt((x + dx, WALL + 0.020, z), (0, 1, 0), 0.012, COAT2)
    basket(p)
    # The commander's cupola: a low ring of periscopes and a lid.
    with p.at((cx, WALL, cz)):
        p.lathe([(0.405, -0.01), (0.405, 0.050), (0.380, 0.085), (0.30, 0.085)], COAT, 36, axis='y', wear=0.5)
        p.lathe([(0.30, 0.245), (0.380, 0.245), (0.392, 0.255), (0.392, 0.278), (0.365, 0.305), (0.18, 0.326), (0, 0.330)], COAT, 36, axis='y', wear=0.5)
        p.lathe([(0.30, 0.262), (0.30, 0.245)], COAT2, 36, axis='y')
        for i in range(8):
            a, e = 2*math.pi*(i + 0.5)/8, math.pi/8
            with p.at((0, 0, 0), ((0, 1, 0), a)): p.box((0.305, 0.08, -0.030), (0.372, 0.25, 0.030), COAT, 0.008)
            b = 2*math.pi*i/8; r0, r1 = 0.370/math.cos(e*0.86), 0.355/math.cos(e*0.86)
            sheet(p, [v3(r0*math.cos(b-e*0.86), 0.083, r0*math.sin(b-e*0.86)), v3(r0*math.cos(b+e*0.86), 0.083, r0*math.sin(b+e*0.86)), v3(r1*math.cos(b+e*0.86), 0.247, r1*math.sin(b+e*0.86)), v3(r1*math.cos(b-e*0.86), 0.247, r1*math.sin(b-e*0.86))], v3(0, 0.1, 0), PANE)
        p.tube([(-0.10, 0.325, 0.05), (-0.10, 0.365, 0.05), (0.10, 0.365, 0.05), (0.10, 0.325, 0.05)], 0.010, IRON, 7)
        p.box((-0.07, 0.275, 0.31), (0.07, 0.330, 0.43), COAT2, 0.008)
    # Roof: a rough coat to stand on, the gunner's sight, a camera that looks all round, a hatch, the machine gun.
    p.prism([(-0.78, -0.62), (0.10, -0.74), (0.72, -0.60), (0.80, -0.36), (0.45, -0.20), (-0.15, -0.16), (-0.84, -0.20)], WALL, WALL + 0.0018, GRIT, 0, axis='y')
    with p.at((-0.60, WALL, -0.44)):
        p.prism([(-0.20, 0.0), (-0.16, 0.185), (-0.12, 0.205), (0.17, 0.205), (0.22, 0.13), (0.22, 0.0)], -0.155, 0.155, COAT, 0.014, axis='x')
        p.box((-0.125, 0.035, -0.205), (0.020, 0.160, -0.155), BLACK, 0.006); p.box((-0.112, 0.048, -0.2085), (0.008, 0.147, -0.2035), EYE, 0.002)
        p.box((0.045, 0.050, -0.200), (0.125, 0.145, -0.155), BLACK, 0.006); p.box((0.055, 0.060, -0.2035), (0.115, 0.135, -0.1985), Look((0.02, 0.05, 0.055), LENS), 0.002)
        p.box((-0.165, 0.195, -0.235), (0.165, 0.214, 0.10), COAT, 0.006)
    with p.at((-0.16, WALL, -0.18)):
        p.lathe([(0.135, -0.01), (0.135, 0.030), (0.105, 0.045), (0.100, 0.085)], COAT, 28, axis='y', wear=0.5)
        p.lathe([(0.100, 0.085), (0.118, 0.095), (0.118, 0.265), (0.108, 0.285), (0.0, 0.290)], COAT, 28, axis='y', wear=0.5)
        p.box((-0.085, 0.108, -0.128), (0.085, 0.250, -0.080), BLACK, 0.008); p.box((-0.070, 0.118, -0.1315), (0.020, 0.240, -0.126), EYE, 0.002); p.box((0.032, 0.150, -0.1315), (0.070, 0.210, -0.126), Look((0.02, 0.05, 0.055), LENS), 0.002)
    with p.at((-0.50, WALL, 0.27)):
        p.prism(rounded(-0.30, -0.28, 0.30, 0.28, 0.09, 4), -0.01, 0.036, COAT, 0.012, axis='y')
        p.tube([(-0.10, 0.03, -0.16), (-0.10, 0.075, -0.16), (0.10, 0.075, -0.16), (0.10, 0.03, -0.16)], 0.010, IRON, 7)
        for x in (-0.16, 0.16): p.box((x-0.04, 0.01, 0.24), (x+0.04, 0.055, 0.35), COAT2, 0.008)
        for x in (-0.17, 0.17): p.box((x-0.085, -0.005, -0.385), (x+0.085, 0.070, -0.295), COAT, 0.010); p.box((x-0.068, 0.014, -0.3895), (x+0.068, 0.058, -0.384), PANE, 0.002)
    with p.at((0.02, WALL, 0.80)): machine_gun(p)
    with p.at((0.40, WALL, 1.10)): p.lathe([(0.060, 0), (0.060, 0.030), (0.050, 0.055), (0.025, 0.068), (0, 0.070)], Look((0.45, 0.45, 0.43), POLYMER), 20, axis='y')      # satellite aerial
    with p.at((-0.34, WALL, 1.10)): p.rod((0, 0, 0), (0, 0.42, 0), 0.012, COAT2, n=10); p.lathe([(0.030, 0.42), (0.034, 0.44), (0.034, 0.50), (0.020, 0.515), (0, 0.515)], BLACK, 14, axis='y')     # wind gauge
    return p


def order(q):
    """The corners of an upper face as: low front, low back, high back, high front."""
    low = sorted([v for v in q if v[1] < 0.5], key=lambda v: v[2]); high = sorted([v for v in q if v[1] >= 0.5], key=lambda v: v[2])
    return low[0], low[1], high[1], high[0]


def lie(p, at, n):
    """A frame on a slanting face: X along it, Y up it, Z out of it."""
    z = unit(n); x = unit(np.cross([0, 1, 0], z)); y = np.cross(z, x)
    class Frame:
        def __enter__(s): p.stack.append((p.stack[-1][0] @ np.c_[x, y, z], p.stack[-1][0] @ np.array(at, float) + p.stack[-1][1]))
        def __exit__(s, *a): p.stack.pop()
    return Frame()


def panel(p, at, n, w, h):
    with lie(p, at, n):
        p.box((-w, -h, -0.01), (w, h, 0.035), COAT2, 0.008); p.box((-w + 0.018, -h + 0.018, 0.033), (w - 0.018, h - 0.018, 0.040), Look((0.060, 0.058, 0.052), POLYMER), 0.003)
        for a in (-1, 1):
            for b in (-1, 1): p.bolt((a*(w - 0.010), b*(h - 0.010), 0.035), (0, 0, 1), 0.005, IRON)


def smoke_pot(p):
    """Points along +Z."""
    p.lathe([(0, -0.04), (0.034, -0.04), (0.034, 0.105), (0.029, 0.108), (0.027, 0.105), (0.027, 0.090), (0, 0.090)], [COAT2, COAT2, COAT2, COAT2, TYRE, TYRE], 14, wear=0.5)


def basket(p):
    z0, z1 = 2.05, 2.40
    for y in (0.24, 0.42, 0.60): p.tube([(-1.04, y, z0), (-1.04, y, z1 - 0.06), (-0.98, y, z1), (0.98, y, z1), (1.04, y, z1 - 0.06), (1.04, y, z0)], 0.011, COAT2, 7)
    for x, z in ((-1.04, 2.20), (1.04, 2.20), (-0.66, z1), (-0.33, z1), (0.0, z1), (0.33, z1), (0.66, z1), (-1.02, z1 - 0.03), (1.02, z1 - 0.03)): p.rod((x, 0.24, z), (x, 0.60, z), 0.010, COAT2, n=7)
    p.box((-1.04, 0.228, z0), (1.04, 0.240, z1), COAT2, 0.002)
    # Cases, rolled bags, water.
    p.box((-0.98, 0.24, 2.09), (-0.46, 0.50, 2.36), BLACK, 0.020); p.box((-0.985, 0.415, 2.085), (-0.455, 0.430, 2.365), BLACK, 0.004)
    for x in (-0.86, -0.58): p.box((x-0.03, 0.39, 2.355), (x+0.03, 0.455, 2.372), BLACK.but(rgb=(0.04, 0.04, 0.04)), 0.004)
    p.box((-0.40, 0.24, 2.10), (0.02, 0.44, 2.36), Look((0.155, 0.130, 0.090), POLYMER), 0.018); p.box((-0.405, 0.375, 2.095), (0.025, 0.388, 2.365), BLACK, 0.003)
    p.rod((-0.36, 0.545, 2.22), (0.14, 0.545, 2.22), 0.095, TAN_BAG, n=18, bevel=0.035)
    for x in (-0.22, 0.0): p.rod((x - 0.014, 0.545, 2.22), (x + 0.014, 0.545, 2.22), 0.099, BLACK, n=18)
    p.rod((0.16, 0.36, 2.23), (0.66, 0.36, 2.23), 0.115, Look((0.115, 0.105, 0.072), CLOTH), n=18, bevel=0.040)
    for x in (0.28, 0.54): p.rod((x - 0.014, 0.36, 2.23), (x + 0.014, 0.36, 2.23), 0.119, BLACK, n=18)
    for k in range(2):
        with p.at((0.77 + 0.17*k, 0.24, 2.10)): p.prism(rounded(-0.075, 0.0, 0.075, 0.34, 0.022, 3), 0.0, 0.17, Look((0.17, 0.145, 0.10), POLYMER), 0.010); p.box((-0.05, 0.335, 0.05), (0.05, 0.375, 0.12), Look((0.17, 0.145, 0.10), POLYMER), 0.008)


def machine_gun(p):
    """On a mount that is aimed from inside, with its own camera."""
    p.lathe([(0.150, -0.01), (0.150, 0.030), (0.120, 0.045), (0.090, 0.090), (0.075, 0.095), (0, 0.095)], COAT, 28, axis='y', wear=0.5)
    p.box((-0.115, 0.085, -0.10), (0.115, 0.120, 0.13), COAT, 0.010)
    for s in (-1, 1): p.prism([(-0.09, 0.10), (0.11, 0.10), (0.06, 0.305), (-0.04, 0.305)], s*0.105 - 0.014, s*0.105 + 0.014, COAT, 0.007, axis='x')
    with p.at((0, 0.265, 0)):
        p.box((-0.045, -0.060, -0.26), (0.045, 0.050, 0.27), GUN, 0.008); p.box((-0.040, 0.050, -0.18), (0.040, 0.066, 0.14), GUN, 0.005)
        p.rod((0, 0.0, -0.26), (0, 0.0, -0.60), 0.030, GUN, n=16)
        for k in range(6): p.rod((0, 0, -0.30 - 0.05*k), (0, 0, -0.318 - 0.05*k), 0.0315, BLACK, n=16)
        p.rod((0, 0.0, -0.60), (0, 0.0, -1.02), 0.0165, GUN, n=12); p.rod((0, 0.0, -0.99), (0, 0.0, -1.09), 0.026, GUN, n=14, bevel=0.003); p.rod((0, 0, -1.085), (0, 0, -1.0915), 0.010, BLACK, n=10)
        p.box((0.125, -0.085, -0.135), (0.285, 0.085, 0.135), COAT, 0.012); p.box((0.120, 0.085, -0.140), (0.290, 0.098, 0.140), COAT2, 0.005)          # ammunition
        p.tube([(0.16, 0.06, -0.06), (0.10, 0.085, -0.06), (0.05, 0.03, -0.06)], 0.020, IRON, 8)
        p.box((-0.275, -0.050, -0.150), (-0.125, 0.085, 0.060), COAT, 0.012); p.box((-0.262, -0.030, -0.158), (-0.140, 0.072, -0.145), BLACK, 0.005)
        p.rod((-0.225, 0.020, -0.155), (-0.225, 0.020, -0.163), 0.030, EYE, n=18); p.rod((-0.165, 0.020, -0.155), (-0.165, 0.020, -0.163), 0.018, Look((0.02, 0.05, 0.055), LENS), n=14)


# ------------------------------------------------------------------ the gun

def mantlet():
    """Everything that tips with the gun but does not recoil."""
    p = Part('TankMantlet', ao=0.35); w = 0.262
    p.prism([(-0.215, 0.262), (-0.33, 0.268), (-0.72, 0.140), (-0.76, 0.115), (-0.76, -0.115), (-0.72, -0.135), (-0.50, -0.235), (-0.43, -0.262)], -w, w, COAT, 0.016, axis='x', drop=lambda n, c: n[2] > 0.9)   # its back stays inside the wall
    for s in (-1, 1):
        for y in (-0.075, 0.075): p.bolt((s*0.185, y, -0.76), (0, 0, -1), 0.015, COAT2)
    with p.at((0, 0, -0.755), ((0, 1, 0), math.pi)): p.lathe([(0.145, 0), (0.145, 0.035), (0.130, 0.055), (0.112, 0.060), (0.108, 0.155), (0.100, 0.165), (0.088, 0.165)], COAT, 36, wear=0.4)
    a, b = v3(0, 0.268, -0.33), v3(0, 0.140, -0.72); g = unit(np.cross(b - a, (1, 0, 0))); g = g if g[1] > 0 else -g
    q = [a + (b - a)*0.12 + v3(-0.20, 0, 0), a + (b - a)*0.12 + v3(0.20, 0, 0), a + (b - a)*0.86 + v3(0.20, 0, 0), a + (b - a)*0.86 + v3(-0.20, 0, 0)]; q = [v + g*0.022 for v in q]; q = q if normal(q) @ g > 0 else q[::-1]
    p.plate(q, 0.030, COAT, bevel=0.009); screws(p, q, g, COAT2, 0.010, 0.035)
    p.rod((0.195, 0.030, -0.74), (0.195, 0.030, -0.785), 0.026, BLACK, n=16, bevel=0.003); p.rod((0.195, 0.030, -0.785), (0.195, 0.030, -0.86), 0.0125, GUN, n=12)      # the gun beside the gun
    p.box((-0.235, -0.010, -0.772), (-0.150, 0.070, -0.755), BLACK, 0.005); p.box((-0.225, 0.0, -0.776), (-0.160, 0.060, -0.770), EYE, 0.002)
    return p


def barrel():
    """The part that jumps back when fired: a smooth tube in a sleeve that keeps its warmth even."""
    p = Part('TankBarrel', ao=0.20); B = BARREL
    with p.at((0, 0, 0), ((0, 1, 0), math.pi)):  # +Z is now along the barrel
        prof = [(0.090, 0.62), (0.088, 1.10), (0.093, 1.104), (0.093, 1.134), (0.088, 1.138), (0.086, 1.58), (0.091, 1.60), (0.116, 1.665), (0.120, 1.69), (0.120, 2.10), (0.116, 2.125), (0.088, 2.19), (0.082, 2.20),
                (0.080, 2.62), (0.085, 2.624), (0.085, 2.654), (0.080, 2.658), (0.077, B-0.20), (0.084, B-0.195), (0.084, B-0.02), (0.078, B), (0.056, B), (0.054, B-0.01), (0.054, B-0.35), (0, B-0.35)]
        p.lathe(prof, [COAT]*17 + [IRON]*4 + [BLACK]*3, 36, wear=0.5)
        for z in (1.119, 2.639): p.box((-0.014, 0.088, z-0.022), (0.014, 0.104, z+0.022), IRON, 0.003)
        p.box((-0.030, 0.080, B-0.165), (0.030, 0.120, B-0.055), COAT2, 0.006); p.box((-0.018, 0.088, B-0.170), (0.018, 0.112, B-0.160), EYE, 0.002)
    return p


def breech():
    """The back end of the barrel, inside the turret: a machined block with its recoil cylinders."""
    p = Part('TankBreech', ao=0.20); b = BREECH
    p.lathe([(0.105, -0.25), (0.105, b-0.16)], BARE, 28)
    p.prism(rounded(-0.15, -0.16, 0.15, 0.15, 0.04, 3), b-0.17, b+0.09, BARE.but(rgb=(0.33, 0.325, 0.32)), 0.010, holes=[circle(0.056, 24)], wear=0.8)
    with p.at((0, 0, b+0.09), ((0, 1, 0), math.pi)): p.lathe([(0.0, 0.34), (0.054, 0.34), (0.054, 0.0)], [BLACK, BARE], 24)
    for x in (-0.085, 0.085): p.rod((x, 0.175, -0.10), (x, 0.175, b-0.02), 0.030, GREY, n=16, bevel=0.005); p.rod((x, 0.175, b-0.02), (x, 0.175, b+0.06), 0.014, BARE, n=12)
    p.box((0.15, -0.03, b-0.06), (0.175, 0.03, b+0.02), IRON, 0.005); p.rod((0.172, 0.0, b-0.02), (0.172, -0.16, b+0.03), 0.011, BARE, n=8); p.ball((0.172, -0.165, b+0.032), 0.020, RED)
    for s in (-1, 1): p.box((s*0.165 - 0.012, -0.10, b-0.16), (s*0.165 + 0.012, 0.10, b-0.075), Look((0.42, 0.28, 0.02), PAINT), 0.004)
    return p


def block():
    """The breech block: slides down to open."""
    p = Part('TankBlock', ao=0.1); b = BREECH
    p.box((-0.085, -0.085, b+0.030), (0.085, 0.080, b+0.085), BARE.but(rgb=(0.45, 0.44, 0.43)), 0.006, wear=0.8)
    p.lathe([(0.018, b+0.085), (0.015, b+0.088), (0, b+0.088)], IRON, 12)
    return p


SHELL = [(0, 0.004), (0.014, 0.004), (0.014, 0), (0.053, 0), (0.055, 0.003), (0.055, 0.010), (0.049, 0.014), (0.050, 0.024), (0.0485, 0.37), (0.046, 0.395), (0.046, 0.415)]


def shell():
    """Stands on its base at the origin, pointing up."""
    p = Part('TankShell', ao=0.05)
    brass, dark = Look((0.66, 0.47, 0.20), BRASS), Look((0.045, 0.050, 0.042), PAINT)
    p.lathe(SHELL, brass, 24, axis='y')
    p.lathe([(0.0455, 0.415), (0.046, 0.42), (0.046, 0.452)], dark, 24, axis='y'); p.lathe([(0.047, 0.452), (0.047, 0.470)], Look((0.55, 0.28, 0.10), BRASS), 24, axis='y')
    p.lathe([(0.046, 0.470), (0.0455, 0.50), (0.041, 0.54), (0.032, 0.58), (0.021, 0.61)], dark, 24, axis='y', crease=80)
    p.lathe([(0.0465, 0.478), (0.0462, 0.492)], Look((0.62, 0.45, 0.05), PAINT), 24, axis='y')
    p.lathe([(0.021, 0.61), (0.019, 0.625), (0.008, 0.645), (0, 0.647)], Look((0.55, 0.54, 0.52), STEEL), 16, axis='y', crease=80)
    return p


def shell_case():
    p = Part('TankCase', ao=0.05); brass = Look((0.66, 0.47, 0.20), BRASS)
    p.lathe(SHELL + [(0.044, 0.415), (0.044, 0.03), (0, 0.03)], [brass]*11 + [brass.but(rgb=(0.20, 0.14, 0.07))]*2, 24, axis='y')
    return p


# ------------------------------------------------------------------ inside

SCREENS = []     # (part, picture, middle, right, up, width, height): drawn onto the glass by room_pictures
GLASS_OF = {}    # the glass of the displays in a part: a part of its own, which gets more of the picture


def screen(p, at, w, h, what, look=BOX):
    """A flat display in a case, facing +Z. `what` names its picture."""
    with p.at(at):
        p.box((-w/2 - 0.016, -h/2 - 0.016, -0.030), (w/2 + 0.016, h/2 + 0.016, 0.004), look, 0.005)
        q = GLASS_OF.setdefault(p.name, Part(p.name + 'Glass')); q.stack.append(p.stack[-1]); q.box((-w/2, -h/2, 0.0), (w/2, h/2, 0.006), PANE, 0, skip='-x +x -y +y -z'); q.stack.pop()
        R, t = p.stack[-1]; SCREENS.append((q.name, what, R @ v3(0, 0, 0.006) + t, R @ v3(1, 0, 0), R @ v3(0, 1, 0), w, h))
        for k in range(5): p.box((-w*0.36 + k*w*0.18 - 0.007, -h/2 - 0.012, 0.003), (-w*0.36 + k*w*0.18 + 0.007, -h/2 - 0.005, 0.0065), BLACK, 0.001)


def switches(p, at, n, look=BOX):
    """A panel of switches facing +Z."""
    with p.at(at):
        p.box((-0.03*n - 0.02, -0.05, 0), (0.03*n + 0.02, 0.05, 0.015), look, 0.004)
        for i in range(n):
            x = -0.03*(n-1) + 0.06*i
            p.rod((x, -0.01, 0.015), (x, -0.004 + 0.012*((i*5) % 3 - 1), 0.035), 0.0045, BARE, n=6)
            p.box((x-0.006, 0.025, 0.015), (x+0.006, 0.033, 0.0185), LAMP.but(rgb=[(0.05, 0.9, 0.15), (1.0, 0.45, 0.05), (0.9, 0.05, 0.03)][(i*7) % 3]), 0)


def wheel_(p, at, r, axis):
    z = unit(axis); x = unit(np.cross([0, 1, 0] if abs(z[1]) < 0.9 else [1, 0, 0], z)); y = np.cross(z, x); at = np.array(at, float)
    p.tube([at + r*(math.cos(t)*x + math.sin(t)*y) for t in np.linspace(0, 2*math.pi, 21)[:-1]], 0.011, BLACK, 7, closed=True)
    for k in range(3): t = 2*math.pi*k/3; p.rod(at, at + r*(math.cos(t)*x + math.sin(t)*y), 0.007, BARE, n=6)
    p.rod(at - z*0.06, at + z*0.015, 0.018, BARE, n=10)


def room(p, faces, look):
    """Walls seen from inside: each face a list of corners (or outline and holes), whichever way round."""
    first = lambda f: f[0] if isinstance(f[0], (list, tuple)) and np.ndim(f[0][0]) else f
    mid = np.mean([q for f in faces for q in first(f)], 0)
    for f in faces:
        loops = [np.array(l, float) for l in f] if first(f) is not f else [np.array(f, float)]
        V, F = [], [[]]
        m = sum(np.cross(loops[0][i-1]-loops[0][0], loops[0][i]-loops[0][0]) for i in range(len(loops[0])))
        if m @ (mid - loops[0].mean(0)) < 0: loops[0] = loops[0][::-1]; m = -m
        for j, l in enumerate(loops):
            if j and sum(np.cross(l[i-1]-l[0], l[i]-l[0]) for i in range(len(l))) @ m > 0: l = l[::-1]
            F[0].append(list(range(len(V), len(V)+len(l)))); V += list(l)
        p.solid(V, F, look, 0)


def padding(p, a, b, look=PAD, bevel=0.020, gap=0.010, n=1, axis=2):
    """Quilted pads that keep splinters off the crew: a row of soft blocks between corners a and b."""
    a, b = np.array(a, float), np.array(b, float)
    for k in range(n):
        lo, hi = a.copy(), b.copy(); step = (b[axis] - a[axis]) / n
        lo[axis], hi[axis] = a[axis] + step*k + gap/2, a[axis] + step*(k+1) - gap/2
        p.box(lo, hi, look, bevel)


DRIVER_LAMPS, TURRET_LAMPS = [((-0.22, 1.37, -1.10), 0.11), ((-0.80, 1.37, -1.10), 0.07)], [((-0.30, 0.66, 0.05), 0.12), ((0.05, 0.66, 0.78), 0.12), ((0.75, 0.66, -0.35), 0.07)]


def driver_room():
    """What the driver sits in. Hull space."""
    p = Part('TankDriverRoom', ao=0.30)
    x0, x1, f, r, back = -1.02, 0.02, 0.475, DECK-0.03, -0.88
    X0, X1, y0, y1 = SLOT
    def face(x, y): k = (y - 1.09)/(DECK - 1.09); return v3(x, y, -1.72 + 0.22*k)
    w = [face(X0, y0), face(X1, y0), face(X1, y1), face(X0, y1)]
    V = v3
    room(p, [
        [V(x0, r, back), V(x1, r, back), face(x1, r), face(x0, r)],
        [V(x0, f, back), V(x1, f, back), V(x1, r, back), V(x0, r, back)],
        [[face(x0, 1.06), face(x1, 1.06), face(x1, r), face(x0, r)], w],
        [V(x0, 0.98, -2.42), V(x1, 0.98, -2.42), face(x1, 1.06), face(x0, 1.06)],
        [V(x0, f, -2.00), V(x1, f, -2.00), V(x1, 0.98, -2.42), V(x0, 0.98, -2.42)],
        [V(x0, f, back), V(x0, f, -2.00), V(x0, 0.98, -2.42), face(x0, 1.06), face(x0, r), V(x0, r, back)],
        [V(x1, f, back), V(x1, f, -2.00), V(x1, 0.98, -2.42), face(x1, 1.06), face(x1, r), V(x1, r, back)]], WHITE)
    mid = v3(-0.5, 1.0, -1.4)
    p.solid(outward([V(x0, f, back), V(x1, f, back), V(x1, f, -2.00), V(x0, f, -2.00)], mid)[::-1], [[0, 1, 2, 3]], Look((0.060, 0.061, 0.062), RUBBER), 0)
    # A padded frame round the window, where foreheads go.
    o = [face(X0-0.040, y0-0.035), face(X1+0.040, y0-0.035), face(X1+0.040, y1+0.040), face(X0-0.040, y1+0.040)]; back_ = v3(0, 0, 0.03)
    p.plate([v + back_ for v in o], 0.035, PAD, [[v + back_ for v in w]], bevel=0.012)
    # One wide display straight ahead, the map beside it.
    with p.at((-0.50, 0.975, -1.725), ((1, 0, 0), -0.50)):
        p.box((-0.190, -0.115, -0.025), (0.190, 0.095, -0.005), BOX, 0.008); screen(p, (0, 0.010, 0), 0.32, 0.145, 'drive'); switches(p, (0, -0.120, -0.010), 5)
    with p.at((-0.135, 0.985, -1.725), ((0, 1, 0), -0.22), ((1, 0, 0), -0.5)): p.box((-0.13, -0.095, -0.035), (0.13, 0.095, -0.020), BOX, 0.008); screen(p, (0, 0.005, 0), 0.22, 0.15, 'map')
    # Cables, a fire extinguisher, boxes on the walls.
    for y, rr, c in ((1.405, 0.013, GREY), (1.372, 0.010, BLACK), (1.348, 0.008, Look((0.50, 0.26, 0.02), PAINT))): p.tube([(x0+0.022, y, -0.90), (x0+0.022, y, -1.40), (x0+0.03, y-0.02, -1.50)], rr, c, 8)
    for z in (-1.00, -1.30): p.box((x0, 1.335, z-0.012), (x0+0.045, 1.425, z+0.012), BOX, 0.003)
    p.box((x0, 0.85, -1.18), (x0+0.10, 1.14, -0.94), BOX, 0.010)
    with p.at((x0+0.10, 1.00, -1.06), ((0, 1, 0), math.pi/2)): screen(p, (0, 0.04, 0.002), 0.15, 0.055, 'radio'); switches(p, (0, -0.07, 0), 3)
    p.rod((x0+0.10, 0.70, -1.34), (x0+0.10, 0.70, -1.00), 0.055, RED, n=20, bevel=0.018); p.rod((x0+0.10, 0.70, -1.34), (x0+0.10, 0.70, -1.40), 0.016, BARE, n=10); p.box((x0, 0.62, -1.28), (x0+0.05, 0.78, -1.24), BOX, 0.004); p.box((x0, 0.62, -1.10), (x0+0.05, 0.78, -1.06), BOX, 0.004)
    p.box((x1-0.11, 0.62, -1.56), (x1, 1.05, -0.95), GREY, 0.012); padding(p, (x1-0.02, 1.10, -1.58), (x1+0.01, 1.40, -0.90), n=3)
    with p.at((x1-0.11, 0.86, -1.25), ((0, 1, 0), -math.pi/2)): switches(p, (0.0, 0.10, 0), 6); screen(p, (-0.10, -0.03, 0), 0.19, 0.11, 'engine'); p.box((0.05, -0.09, 0), (0.22, 0.03, 0.012), BOX, 0.004); [p.rod((0.085 + 0.05*k, -0.03, 0.012), (0.085 + 0.05*k, -0.03, 0.034), 0.014, BLACK, n=14, bevel=0.002) for k in range(3)]
    p.tube([(x1-0.03, 1.05, -1.2), (x1-0.04, 1.2, -1.25), (x1-0.03, 1.38, -1.1), (x1-0.05, 1.45, -0.95)], 0.012, BLACK, 7)
    for s in (-0.66, -0.34):  # pedals
        with p.at((s, 0.62, -2.00), ((1, 0, 0), -0.6)):
            p.box((-0.055, -0.08, -0.008), (0.055, 0.08, 0.008), IRON, 0.006); p.rod((0, 0, 0), (0, -0.02, -0.12), 0.010, BARE, n=6)
            for k in range(4): p.box((-0.045, -0.06 + 0.035*k, 0.007), (0.045, -0.045 + 0.035*k, 0.012), PAD, 0.002)
    for s in (-1, 1): p.box((-0.50 + s*0.19 - 0.045, f, -1.72), (-0.50 + s*0.19 + 0.045, f+0.09, -1.48), BOX, 0.010); p.box((-0.50 + s*0.19 - 0.018, f+0.085, -1.68), (-0.50 + s*0.19 + 0.018, f+0.094, -1.50), PAD, 0.003)     # boxes the levers stand in
    # A seat hung from the wall, with its harness.
    p.box((-0.74, 0.470, -1.48), (-0.26, 0.495, -1.02), IRON, 0.006); p.box((-0.71, 0.490, -1.47), (-0.29, 0.560, -1.04), CLOTH_, 0.028)
    for s in (-1, 1): p.box((-0.50 + s*0.205 - 0.030, 0.520, -1.44), (-0.50 + s*0.205 + 0.030, 0.585, -1.06), PAD, 0.022)
    with p.at((-0.50, 0.56, -0.98), ((1, 0, 0), 0.20)):
        p.box((-0.20, 0, -0.03), (0.20, 0.50, 0.03), CLOTH_, 0.026); [p.box((s*0.205 - 0.035, 0.05, -0.065), (s*0.205 + 0.035, 0.40, 0.02), PAD, 0.024) for s in (-1, 1)]; p.box((-0.12, 0.52, -0.04), (0.12, 0.68, 0.03), PAD, 0.024)
        for s in (-1, 1): p.box((s*0.085 - 0.020, 0.06, -0.040), (s*0.085 + 0.020, 0.50, -0.032), TAN_BAG, 0.002)
    for z in (-1.02, -1.30): p.box((x0, r-0.025, z-0.02), (x1, r+0.01, z+0.02), WHITE, 0.005)
    for x in (-0.22, -0.80): p.box((x-0.09, r-0.040, -1.19), (x+0.09, r, -1.13), BOX, 0.006); p.box((x-0.078, r-0.045, -1.182), (x+0.078, r-0.039, -1.138), LAMP, 0)
    return p


def turret_room():
    """The fighting compartment, in turret space: walls, basket, racks, seats."""
    p = Part('TankTurretRoom', ao=0.30)
    lo, hi = turret_shape(0.06, 0.02, WALL - 0.035); n = len(lo)
    w = window(lo, hi); faces = []
    for i in range(n):
        j = (i+1) % n; q = [lo[i], lo[j], hi[j], hi[i]]
        if i == 8: faces.append([q, w])
        elif i == 4:  # open to the rack behind
            a = [on(lo[i], lo[j], hi[j], hi[i], u, v) for u, v in ((0.10, 0.25), (0.90, 0.25), (0.90, 0.88), (0.10, 0.88))]; faces.append([q, a]); rack = a
        else: faces.append(q)
    cx, cz, cr = CUPOLA
    faces.append([hi, [v3(cx + cr*math.cos(t), WALL-0.035, cz + cr*math.sin(t)) for t in np.linspace(0, 2*math.pi, 21)[:-1]]])
    R, floor = 0.93, -0.86
    faces.append([lo, [v3(R*math.cos(t), 0.02, R*math.sin(t)) for t in np.linspace(0, 2*math.pi, 33)[:-1]]])
    room(p, faces, WHITE)
    # Cupola throat, seen from within.
    with p.at((cx, 0, cz)): p.lathe([(cr, WALL+0.085), (cr, WALL-0.035)], GREY, 32, axis='y'); p.lathe([(0.30, WALL+0.245), (0, WALL+0.275)], WHITE, 32, axis='y'); p.lathe([(0.285, WALL+0.075), (0.30, WALL+0.088), (0.315, WALL+0.075)][::-1], PAD, 32, axis='y')
    # The basket hangs below the ring and turns with everything.
    p.lathe([(R, 0.02), (R, floor)], GREY, 48, axis='y'); p.lathe([(R, floor), (0, floor)], Look((0.060, 0.061, 0.062), RUBBER), 48, axis='y')
    p.lathe([(R-0.05, -0.02), (R-0.05, 0.03), (R+0.01, 0.03)], BARE, 48, axis='y')
    for i in range(20): a = 2*math.pi*i/20; p.bolt((R*math.cos(a)*0.999, -0.10, R*math.sin(a)*0.999), (-math.cos(a), 0, -math.sin(a)), 0.011, BOX)
    for k in range(-4, 5): z = 0.2*k; half = math.sqrt(max(0.02, (R-0.03)**2 - z*z)); p.box((-half, floor, z-0.006), (half, floor+0.005, z+0.006), IRON, 0.002)
    # Window frame for the gunner.
    c = np.mean(w, 0); nr = normal(w); nr = nr if nr[2] > 0 else -nr
    frame(p, [np.array(v) for v in w], nr, 0.045, 0.026, PAD, 0.010)
    # The rack in the back of the turret, and the door frame of the magazine.
    x, z0, z1, y0, y1 = 0.62, 1.19, 1.68, 0.235, 0.735
    room(p, [[v3(-x, y0, z0), v3(x, y0, z0), v3(x, y0, z1), v3(-x, y0, z1)], [v3(-x, y1, z0), v3(x, y1, z0), v3(x, y1, z1), v3(-x, y1, z1)], [v3(-x, y0, z1), v3(x, y0, z1), v3(x, y1, z1), v3(-x, y1, z1)],
             [v3(-x, y0, z0), v3(-x, y1, z0), v3(-x, y1, z1), v3(-x, y0, z1)], [v3(x, y0, z0), v3(x, y1, z0), v3(x, y1, z1), v3(x, y0, z1)]], GREY)
    for k in range(6): p.box((-0.50 + 0.20*k - 0.008, y0, 1.22), (-0.50 + 0.20*k + 0.008, y1, 1.64), BOX, 0.003)
    p.box((-x, 0.478, 1.22), (x, 0.492, 1.64), BOX, 0.003)
    frame(p, [np.array(v) for v in rack], v3(0, 0.05, -1)/np.linalg.norm((0, 0.05, 1)), 0.028, 0.018, Look((0.42, 0.28, 0.02), PAINT), 0.006)
    # Rack on the left wall for the gunner.
    p.box((-0.90, -0.36, 0.02), (-0.66, -0.34, 0.64), BOX, 0.004); p.box((-0.87, -0.06, 0.02), (-0.845, -0.02, 0.64), BOX, 0.004)
    # Seats.
    for x, y, z in ((-0.58, -0.32, -0.50), (0.50, 0.28, 0.33)):
        p.box((x-0.19, y-0.065, z-0.18), (x+0.19, y, z+0.18), CLOTH_, 0.026); p.box((x-0.20, y-0.085, z-0.19), (x+0.20, y-0.060, z+0.19), IRON, 0.006); p.rod((x, floor, z), (x, y-0.08, z), 0.028, BARE, n=14)
        with p.at((x, floor, z)): p.lathe([(0.075, 0), (0.075, 0.012), (0.045, 0.030), (0.028, 0.032)], IRON, 20, axis='y')
    with p.at((-0.58, -0.28, -0.28), ((1, 0, 0), 0.12)): p.box((-0.17, 0, -0.02), (0.17, 0.30, 0.03), CLOTH_, 0.024); [p.box((s*0.16 - 0.025, 0.02, -0.040), (s*0.16 + 0.025, 0.26, 0.02), PAD, 0.018) for s in (-1, 1)]
    p.tube([(0.30, -0.18, 0.02), (0.30, -0.18, -0.10), (0.70, -0.18, -0.10), (0.70, -0.18, 0.02)], 0.014, BARE, 8); p.rod((0.50, floor, -0.02), (0.50, -0.18, -0.10), 0.014, BARE, n=8)
    # The gunner's corner: which way the hull lies, what is in the breech, switches. His handle is drawn by the game.
    with p.at((-0.985, 0.25, -0.42), ((0, 1, 0), math.pi/2 - 0.10)): p.box((-0.17, -0.14, -0.03), (0.17, 0.11, 0.0), BOX, 0.008); screen(p, (0, 0.020, 0.012), 0.26, 0.15, 'turret'); switches(p, (0, -0.105, 0.0), 5)
    with p.at((-0.585, 0.105, -0.965), ((1, 0, 0), -0.45)): p.box((-0.245, -0.075, -0.03), (0.245, 0.085, 0.0), BOX, 0.010); screen(p, (-0.085, 0.010, 0.010), 0.24, 0.110, 'fire'); switches(p, (0.155, 0.020, 0.0), 2)
    wheel_(p, (-0.30, 0.10, -0.70), 0.075, (0.5, 0.2, 1))
    # The other side: radios, the commander's map, pads on the walls.
    with p.at((0.985, 0.36, -0.10), ((0, 1, 0), -math.pi/2)):
        p.box((-0.24, -0.15, -0.02), (0.24, 0.15, 0.10), GREEN, 0.012)
        for k in range(2):
            y = 0.075 - 0.145*k
            p.box((-0.225, y - 0.060, 0.098), (0.225, y + 0.060, 0.108), BOX, 0.004); screen(p, (-0.10, y + 0.010, 0.110), 0.15, 0.055, 'radio')
            for x in (0.03, 0.085, 0.14, 0.195): p.rod((x, y, 0.106), (x, y, 0.130), 0.0155, BLACK, n=14, bevel=0.003)
        p.tube([(0.10, -0.15, 0.08), (0.08, -0.26, 0.12), (-0.02, -0.28, 0.10), (-0.06, -0.15, 0.08)], 0.008, BLACK, 7)
    with p.at((0.86, 0.50, 0.66), ((0, 1, 0), -math.pi/2 - 0.35), ((1, 0, 0), -0.15)): p.box((-0.03, -0.03, -0.12), (0.03, 0.03, 0.0), IRON, 0.005); screen(p, (0, 0, 0.01), 0.24, 0.17, 'map')
    for y, rr, k in ((0.705, 0.012, GREY), (0.676, 0.009, BLACK)):
        p.tube([(0.80, y, -0.66), (0.90, y, -0.30), (0.90, y, 0.60), (0.72, y, 1.06)], rr, k, 8); p.tube([(-0.80, y, -0.55), (-0.90, y, -0.25), (-0.90, y, 0.60), (-0.72, y, 1.06)], rr, k, 8)
    for s in (-1, 1):
        for k in range(3):
            a, b = (0.20 + 0.20*k, 0.385 + 0.20*k); z = (a + b)/2
            with p.at((s*(0.985 - 0.0), 0.40, z), ((0, 0, 1), s*0.20)):
                if s > 0 and k < 1: continue
                p.box((-0.018, -0.20, -0.088), (0.018, 0.20, 0.088), PAD, 0.016)
    # Beams and lamps under the roof.
    for z in (-0.55, 0.62): p.box((-0.86, WALL-0.065, z-0.02), (0.86, WALL-0.03, z+0.02), WHITE, 0.006)
    for x, z in ((-0.30, 0.10), (0.05, 0.80), (0.72, -0.32)): p.box((x-0.09, WALL-0.070, z-0.03), (x+0.09, WALL-0.035, z+0.03), BOX, 0.006); p.box((x-0.078, WALL-0.075, z-0.022), (x+0.078, WALL-0.069, z+0.022), LAMP, 0)
    return p


def lever():
    """A driver's lever: foot at the origin, grip 0.50 up."""
    p = Part('TankLever', ao=0.05)
    p.rod((0, 0, 0), (0, 0.44, 0), 0.012, BARE, r2=0.010, n=12)
    p.lathe([(0.012, 0.42), (0.024, 0.425), (0.022, 0.45), (0.024, 0.47), (0.022, 0.49), (0.024, 0.51), (0.022, 0.53), (0.025, 0.55), (0.020, 0.567), (0, 0.57)], PAD, 16, axis='y', crease=70)
    p.tube([(0.0, 0.43, -0.012), (0.0, 0.47, -0.040), (0.0, 0.54, -0.040)], 0.006, BARE, 7); p.box((-0.006, 0.556, -0.006), (0.006, 0.576, 0.006), RED, 0.002)
    return p


def handle():
    """The gunner's handle. Grip at the origin, upright; its stalk goes down and forward."""
    p = Part('TankHandle', ao=0.05)
    p.lathe([(0, -0.070), (0.018, -0.068), (0.022, -0.05), (0.020, -0.02), (0.023, 0.01), (0.021, 0.04), (0.025, 0.055), (0.021, 0.072), (0, 0.076)], PAD, 16, axis='y', crease=70)
    p.box((-0.007, 0.020, -0.045), (0.007, 0.048, -0.018), RED, 0.003); p.rod((0, -0.06, 0), (0, -0.14, -0.07), 0.012, BARE, n=10)
    for s in (-1, 1): p.rod((s*0.009, 0.066, -0.006), (s*0.009, 0.079, -0.008), 0.005, GREY, n=10)
    return p


# ------------------------------------------------------------------ their pictures

def mine(maps, spans, name):
    """Which texels belong to a part."""
    a, b = spans[name]
    return (maps['which'] * 3 >= a) & (maps['which'] * 3 < b)


def lamplight(maps, lights, floor=0.05):
    """Light from small lamps inside something: [(position, strength)]."""
    s = np.full(maps['open'].shape, floor, np.float32)
    for at, k in lights:
        d = np.asarray(at, np.float32) - maps['place']; r2 = (d ** 2).sum(2) + 0.02
        s += k * np.clip((d * maps['normal']).sum(2) / np.sqrt(r2), 0, 1) / r2 + k * 0.16 / (r2 + 0.3)
    return s


def hull_pictures(size, get):
    import guns
    return guns.from_kit([hull, wheel, sprocket, link], size, get, seed=81, light=0.30, edge=0.004, round_=0.002, wear=0.12, dust=0.45, lean=0.45, grainy=0.25, patchy=0.7,
                         weight={'TankHull': 1.0, 'TankWheel': 0.75, 'TankSprocket': 0.7, 'TankLink': 0.8})


def turret_pictures(size, get):
    import guns
    def extra(p, maps, spans):
        # Its number on both sides, and on the back.
        on_ = mine(maps, spans, 'TankTurret')
        for s in (-1, 1):
            a, b, c, d = (ring(i, y) * [s, 1, 1] for i, y in ((2, RIM[1]), (3, RIM[1]), (3, WALL), (2, WALL)))
            n = normal(outward([a, b, c, d], v3(0, 0.3, 0.2))); right = unit(a - b) * (1 if s > 0 else -1); right = right if np.cross(right, v3(0, 1, 0)) @ n > 0 else -right
            up_ = np.cross(n, right); mid = on(a, b, c, d, 0.515, 0.40)
            here = dict(maps, there=maps['there'] & on_)
            guns.stamp(p, here, ['21'], mid - right * 0.135, right, up_, 0.215, 0.10, (0.020, 0.019, 0.017), reach=0.03)
    return guns.from_kit([turret, mantlet, barrel], size, get, seed=82, light=0.30, edge=0.004, round_=0.002, wear=0.12, dust=0.35, lean=0.45, grainy=0.25, patchy=0.7, extra=extra,
                         weight={'TankTurret': 1.0, 'TankMantlet': 1.1, 'TankBarrel': 0.9})


def room_pictures(size, get):
    import guns, screens
    SCREENS.clear(); GLASS_OF.clear()
    def extra(p, maps, spans):
        for name, lights, floor in (('TankDriverRoom', DRIVER_LAMPS, 0.10), ('TankTurretRoom', TURRET_LAMPS, 0.09)):
            w = mine(maps, spans, name)
            s = np.clip(lamplight(maps, lights, floor) * (0.25 + 0.75 * np.clip(p.ao * 1.25, 0, 1)), 0, 0.9)
            p.alpha = np.where(w, np.minimum(p.alpha, 1 - s), p.alpha)
        for name, s in (('TankBreech', 0.10), ('TankBlock', 0.10), ('TankShell', 0.05), ('TankLever', 0.20), ('TankHandle', 0.20)):
            p.alpha = np.where(mine(maps, spans, name), np.minimum(p.alpha, 1 - s * p.ao), p.alpha)
        for name, what, mid, right, up_, w, h in SCREENS:
            here = dict(maps, there=maps['there'] & mine(maps, spans, name))
            guns.picture(p, here, screens.draw(what, w, h), mid, right, up_, w, h)
    rooms = [driver_room(), turret_room()]
    panes = list(GLASS_OF.values())
    p, parts = guns.from_kit([lambda q=q: q for q in rooms + panes] + [breech, block, shell, shell_case, lever, handle], size, get, seed=83, light=0.22, edge=0.003, round_=0.0015, wear=0.08, dust=0.15, lean=0.45, grainy=0.25, patchy=0.35, extra=extra,
                         weight={'TankDriverRoomGlass': 5.0, 'TankTurretRoomGlass': 5.0, 'TankDriverRoom': 1.25, 'TankTurretRoom': 1.0, 'TankBreech': 1.3, 'TankBlock': 1.3, 'TankShell': 1.5, 'TankCase': 0.9, 'TankLever': 2.0, 'TankHandle': 2.2})
    for q in rooms: parts[q.name] = parts[q.name] + parts.pop(q.name + 'Glass')
    return p, parts
