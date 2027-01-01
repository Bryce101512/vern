"""The tank. Its measurements repeat physics/tank_spec.h; a test compares a few of them."""
import math
import numpy as np
import kit
from kit import Part, Look, fine, level, rect, circle, rounded, PAINT, STEEL, RUBBER, GLASS, LENS, GLOW, GUNMETAL, POLYMER, WEBBING, CLOTH, WOOD, BRASS

BELLY, DECK, HALF_WIDE, HALF_LONG = 0.44, 1.50, 1.43, 2.62
WALL, RING_Z = 0.82, 0.20
TRUNNION = np.array((0, 0.42, -0.80)); BARREL, BREECH = 3.30, 0.62
SLOT = (-0.95, -0.07, 1.13, 1.34)          # the driver's window: x from, to, heights
CUPOLA = (0.50, 0.25, 0.30)                # x, z, radius inside

ARMOUR = Look((0.95, 0.95, 0.95), PAINT, 1.0)
ARMOUR2 = Look((0.72, 0.72, 0.72), PAINT, 1.0)
DARK = Look((0.055, 0.055, 0.052), PAINT)
IRON = Look((0.13, 0.125, 0.12), STEEL)
BARE = Look((0.42, 0.41, 0.40), STEEL)
TRACK = Look((0.17, 0.15, 0.13), STEEL)
TYRE = Look((0.030, 0.029, 0.028), RUBBER)
BLACK = Look((0.018, 0.018, 0.019), POLYMER)
INSIDE = Look((0.56, 0.58, 0.50), PAINT)
INSIDE2 = Look((0.38, 0.41, 0.36), PAINT)
GREY = Look((0.16, 0.165, 0.165), PAINT)
CANVAS = Look((0.16, 0.145, 0.095), WEBBING)
RED = Look((0.45, 0.035, 0.025), PAINT)
LAMP = Look((1.0, 0.82, 0.55), GLOW)


def on(a, b, c, d, u, v):
    """A point in the four-cornered face a b c d: u along a-b, v from a-b to d-c."""
    a, b, c, d = map(lambda q: np.array(q, float), (a, b, c, d))
    return (a*(1-u) + b*u)*(1-v) + (d*(1-u) + c*u)*v


def hull():
    p = Part('TankHull', ao=0.45)
    # The tub between the tracks.
    p.prism([(-2.05, BELLY), (2.40, BELLY), (2.60, 0.98), (-2.52, 0.98), (-2.62, 0.82)], -0.94, 0.94, ARMOUR, 0.012, axis='x', drop=lambda n, c: n[1] > 0.9)
    # The upper hull, full width, with the driver's window in its front plate.
    w = HALF_WIDE
    prof = [(-2.55, 0.96), (-1.80, 1.09), (-1.58, DECK), (1.45, DECK), (2.52, 1.43), (2.61, 0.96)]
    n = len(prof); V = [(-w, y, z) for z, y in prof] + [(w, y, z) for z, y in prof]
    F = [[i, i+n, (i+1) % n + n, (i+1) % n] for i in range(n)]
    F = [[f] for f in F] + [[list(range(n))], [list(range(n, 2*n))[::-1]]]
    a, b = np.array((1.09, -1.80)), np.array((DECK, -1.58))
    def front(x, y): k = (y - a[0]) / (b[0] - a[0]); return (x, y, a[1] + k*(b[1] - a[1]))
    x0, x1, y0, y1 = SLOT
    hole = [front(x0, y0), front(x1, y0), front(x1, y1), front(x0, y1)]
    k = len(V); V += hole
    F[1].append([k, k+1, k+2, k+3])
    k = len(V); V += [(0.93*math.cos(t), DECK, RING_Z + 0.93*math.sin(t)) for t in np.linspace(0, 2*math.pi, 33)[:-1]]
    F[2].append(list(range(k, k+32)))
    # Make sure every face looks outward.
    VV = np.array(V, float); mid = VV[:2*n].mean(0)
    for f in F:
        l = VV[f[0]]; m = sum(np.cross(l[i-1], l[i]) for i in range(len(l)))
        if m @ (l.mean(0) - mid) < 0: f[0] = f[0][::-1]; m = -m
        for h in range(1, len(f)):
            q = VV[f[h]]
            if sum(np.cross(q[i-1]-q[0], q[i]-q[0]) for i in range(len(q))) @ m > 0: f[h] = f[h][::-1]
    p.solid(V, F, ARMOUR, 0.014, skip=[n-1])
    nrm = kit.unit(np.cross(np.array((0, b[0]-a[0], b[1]-a[1])), (1, 0, 0))); nrm = nrm if nrm[2] < 0 else -nrm
    # Lining of the window, and a raised frame round it with its shutter swung up.
    for i in range(4):
        c, d = np.array(hole[i-1]), np.array(hole[i]); e = -nrm * 0.10
        q = [c, d, d + e, c + e]; centre = np.mean(hole, 0)
        if np.cross(q[1]-q[0], q[2]-q[0]) @ (centre - c) < 0: q = q[::-1]
        p.solid(q, [[0, 1, 2, 3]], ARMOUR2, 0)
    def band(xa, xb, ya, yb, t=0.028):
        q = [front(xa, ya), front(xb, ya), front(xb, yb), front(xa, yb)]
        p.plate([np.array(c) + nrm*t for c in (q if np.cross(np.subtract(q[1], q[0]), np.subtract(q[2], q[0])) @ nrm > 0 else q[::-1])], t + 0.01, ARMOUR, bevel=0.006)
    band(x0-0.055, x1+0.055, y1, y1+0.045); band(x0-0.055, x1+0.055, y0-0.035, y0); band(x0-0.055, x0, y0, y1); band(x1, x1+0.055, y0, y1)
    hinge = np.array(front(0, y1+0.052)) + nrm*0.045
    p.rod((x0+0.05, hinge[1], hinge[2]), (x1-0.05, hinge[1], hinge[2]), 0.014, IRON, n=8)
    with p.at(((x0+x1)/2, hinge[1]+0.03, hinge[2]-0.02), ((1, 0, 0), 0.18)):
        p.box((-(x1-x0)/2-0.01, 0, -0.165), ((x1-x0)/2+0.01, 0.030, 0.0), ARMOUR, 0.007)
        for x in (-0.3, 0.3): p.box((x-0.035, 0.03, -0.12), (x+0.035, 0.05, -0.01), ARMOUR2, 0.005)
    # Nose: bricks of extra armour, tow hooks, lamps, spare links.
    ga, gb = np.array((0, 0.96, -2.55)), np.array((0, 1.09, -1.80)); gl = gb - ga; gn = kit.unit(np.cross(gl, (1, 0, 0))); gn = gn if gn[1] > 0 else -gn
    tilt = math.atan2(gl[1], gl[2])
    for r in range(2):
        for c in range(7):
            at = ga + gl*(0.33 + 0.34*r) + gn*0.035 + np.array((-0.87 + 0.29*c, 0, 0))
            with p.at(at, ((1, 0, 0), -tilt)):
                p.box((-0.135, -0.035, -0.115), (0.135, 0.030, 0.115), ARMOUR, 0.010)
                for sx in (-1, 1): p.bolt((sx*0.105, 0.030, -0.085), (0, 1, 0), 0.010, ARMOUR2); p.bolt((sx*0.105, 0.030, 0.085), (0, 1, 0), 0.010, ARMOUR2)
    def nose():
        with p.at((0.62, 0.70, -2.62)):
            p.prism([(-0.15, -0.05), (0.06, -0.09), (0.06, 0.09), (-0.15, 0.05)], -0.02, 0.02, IRON, 0.005, axis='x', holes=[circle(0.028, 10, (-0.09, 0))])
            p.prism([(-0.15, -0.05), (0.06, -0.09), (0.06, 0.09), (-0.15, 0.05)], 0.06, 0.10, IRON, 0.005, axis='x', holes=[circle(0.028, 10, (-0.09, 0))])
            p.rod((-0.03, 0, -0.09), (0.11, 0, -0.09), 0.018, BARE, n=8)
        # A lamp cluster in its cage.
        with p.at((1.20, 1.10, -2.38)):
            p.box((-0.15, -0.05, -0.06), (0.15, 0.13, 0.08), ARMOUR, 0.012)
            for x in (-0.07, 0.07):
                with p.at((x, 0.045, -0.06), ((0, 1, 0), math.pi)):
                    p.lathe([(0.058, 0), (0.058, 0.035), (0.050, 0.040), (0.048, 0.028)], BLACK, 18)
                    p.lathe([(0.048, 0.028), (0.030, 0.036), (0, 0.040)], Look((0.55, 0.56, 0.55), LENS), 18, crease=80)
            if fine():
                for x in (-0.145, 0, 0.145): p.tube([(x, -0.06, -0.05), (x, -0.05, -0.15), (x, 0.10, -0.15), (x, 0.15, -0.05), (x, 0.15, 0.06)], 0.008, ARMOUR2, 6)
                p.tube([(-0.145, 0.045, -0.155), (0.145, 0.045, -0.155)], 0.007, ARMOUR2, 6)
    p.both_sides(nose)
    if kit.LOD < 2:
        for i in range(4):  # spare links across the nose
            with p.at((-0.36 + 0.24*i, 0.69, -2.40 - 0.04), ((1, 0, 0), 0.0)):
                with p.at((0, 0, -0.10), ((1, 0, 0), -0.99), ((0, 1, 0), math.pi/2)): link_shape(p, 0.20)
    # Roof of the hull.
    for x, z, r in ((-0.50, -1.20, 0.27),):
        p.prism(circle(r, 20, (x, z)), DECK - 0.01, DECK + 0.030, ARMOUR, 0.010, axis='y')
        p.box((x-0.05, DECK+0.03, z+0.10), (x+0.05, DECK+0.055, z+0.30), ARMOUR2, 0.006)
        p.tube([(x-0.08, DECK+0.03, z-0.05), (x-0.08, DECK+0.07, z-0.05), (x+0.08, DECK+0.07, z-0.05), (x+0.08, DECK+0.03, z-0.05)], 0.009, IRON, 6)
    p.prism([(0.30, -1.50), (0.95, -1.50), (0.95, -1.02), (0.30, -1.02)], DECK - 0.01, DECK + 0.022, ARMOUR, 0.008, axis='y')
    for c in ((0.35, -1.45), (0.90, -1.45), (0.35, -1.07), (0.90, -1.07)): p.bolt((c[0], DECK+0.022, c[1]), (0, 1, 0), 0.014, ARMOUR2)
    with p.at((0, DECK, RING_Z)): p.lathe([(1.02, 0.016), (1.10, 0.016), (1.12, 0.006), (1.12, -0.01)][::-1], ARMOUR2, 40, axis='y', wear=0.5)
    # Engine deck: grilles, filler caps, hinged covers.
    slope = math.atan2(0.07, 1.07)
    with p.at((0, DECK, 1.45), ((1, 0, 0), slope)):
        for side in (-1, 1):
            p.prism(rect(side*0.42-0.36, 0.06, side*0.42+0.36, 0.72), -0.01, 0.028, ARMOUR, 0.008, axis='y', holes=[rect(side*0.42-0.31, 0.11, side*0.42+0.31, 0.67)])
            p.box((side*0.42-0.31, -0.01, 0.11), (side*0.42+0.31, 0.002, 0.67), BLACK, 0)
            for i in range(level(13, 7, 0)):
                with p.at((side*0.42, 0.012, 0.135 + 0.043*(i if fine() else i*2)), ((1, 0, 0), 0.5)): p.box((-0.31, -0.018, -0.003), (0.31, 0.018, 0.003), ARMOUR2, 0)
        p.prism(rect(-0.72, 0.78, 0.72, 1.02), -0.01, 0.022, ARMOUR, 0.007, axis='y')
        for x in (-0.6, -0.2, 0.2, 0.6): p.bolt((x, 0.022, 0.82), (0, 1, 0), 0.013, ARMOUR2); p.bolt((x, 0.022, 0.98), (0, 1, 0), 0.013, ARMOUR2)
        for x in (-0.95, 0.95):
            with p.at((x, 0, 0.16)): p.lathe([(0.075, -0.01), (0.075, 0.025), (0.065, 0.032), (0.0, 0.032)], ARMOUR2, 16, axis='y', wear=0.5)
    def side():
        x = HALF_WIDE
        # Skirt: plates with cut corners and their bolts, and a rubber flap behind.
        for i in range(6):
            a = -2.36 + 0.80*i; b = a + 0.785; lo = 0.66
            p.prism([(a, lo+0.06), (a+0.06, lo), (b-0.06, lo), (b, lo+0.06), (b, 1.02), (a, 1.02)], x + 0.012, x + 0.040, ARMOUR, 0.007, axis='x')
            for z in (a+0.09, b-0.09): p.bolt((x+0.040, 0.95, z), (1, 0, 0), 0.016, ARMOUR2); p.bolt((x+0.040, 0.75, z), (1, 0, 0), 0.012, ARMOUR2)
            p.prism([(a+0.02, lo-0.07), (b-0.02, lo-0.07), (b-0.02, lo+0.04), (a+0.02, lo+0.04)], x + 0.016, x + 0.026, TYRE, 0, axis='x')
            if i < 3:  # bricks over the crew
                for k in range(2): p.box((x+0.040, 0.72, a+0.06+0.345*k), (x+0.115, 0.985, a+0.385+0.345*k), ARMOUR, 0.012)
                for k in range(2):
                    for zz in (0.10, 0.345):
                        for yy in (0.76, 0.945): p.bolt((x+0.115, yy, a+zz+0.345*k), (1, 0, 0), 0.011, ARMOUR2)
        p.box((0.94, 0.935, -2.52), (x+0.03, 0.965, 2.58), ARMOUR2, 0.004)
        # Mud flaps.
        p.box((0.98, 0.62, 2.60), (1.42, 0.98, 2.615), TYRE, 0.004)
        with p.at((1.20, 0.94, -2.55), ((1, 0, 0), 0.35)): p.box((-0.24, -0.30, -0.01), (0.24, 0.02, 0.01), TYRE, 0.004)
        # Bin on the sponson at the back, and grab rails.
        p.box((1.03, DECK-0.05, 1.52), (1.42, DECK+0.13, 2.20), ARMOUR, 0.014)
        p.box((1.02, DECK+0.13, 1.51), (1.43, DECK+0.145, 2.21), ARMOUR, 0.006)
        for z in (1.68, 2.04): p.box((1.42, DECK+0.04, z-0.03), (1.437, DECK+0.15, z+0.03), IRON, 0.004)
        # Return rollers, and the arms the wheels swing on.
        for z in (-1.35, 0.0, 1.35): p.rod((0.94, 0.90, z), (1.34, 0.90, z), 0.085, TYRE, n=14, bevel=0.01)
        for i in range(6):
            z = -1.75 + 0.70*i
            p.rod((0.93, 0.56, z + 0.24), (1.02, 0.56, z + 0.24), 0.075, IRON, n=14, bevel=0.01)
        # Rear lights, tow eye, exhaust.
        p.box((1.16, 1.10, 2.56), (1.36, 1.19, 2.625), BLACK, 0.008)
        p.box((1.18, 1.115, 2.62), (1.265, 1.175, 2.632), Look((0.35, 0.02, 0.015), LENS), 0.004)
        p.box((1.275, 1.115, 2.62), (1.34, 1.175, 2.632), Look((0.55, 0.30, 0.05), LENS), 0.004)
        with p.at((0.62, 0.72, 2.50)):
            p.prism([(-0.06, -0.09), (0.17, -0.05), (0.17, 0.05), (-0.06, 0.09)], -0.02, 0.02, IRON, 0.005, axis='x', holes=[circle(0.028, 10, (0.11, 0))])
        p.box((0.40, 1.00, 2.56), (0.86, 1.34, 2.70), ARMOUR2, 0.016)
        p.box((0.43, 1.03, 2.70), (0.83, 1.31, 2.702), BLACK, 0)
        for i in range(level(6, 3, 0)): p.box((0.43, 1.045 + 0.046*(i if fine() else 2*i), 2.69), (0.83, 1.060 + 0.046*(i if fine() else 2*i), 2.725), ARMOUR2, 0.002)
    p.both_sides(side)
    # Tow cable down the left, tools down the right, cans at the back.
    if kit.LOD < 2:
        path = [(-1.10, DECK+0.035, -1.35), (-1.25, DECK+0.035, -1.1), (-1.29, DECK+0.035, -0.5), (-1.28, DECK+0.035, 0.5), (-1.29, DECK+0.035, 1.25), (-1.18, DECK+0.035, 1.42), (-1.0, DECK+0.03, 1.40)]
        fineP = []
        for i in range(len(path)-1):
            for k in range(4): fineP.append(np.array(path[i])*(1-k/4) + np.array(path[i+1])*(k/4))
        p.tube(fineP + [path[-1]], 0.017, IRON, 8)
        for q in (path[0], path[-1]): p.tube([np.array(q) + np.array((0.055*math.cos(t), 0, 0.055*math.sin(t))) for t in np.linspace(0, 2*math.pi, 11)[:-1]], 0.014, IRON, 6, closed=True)
        for z in (-0.7, 0.3, 1.0): p.box((-1.33, DECK, z-0.02), (-1.24, DECK+0.06, z+0.02), ARMOUR2, 0.004)
        p.rod((1.27, DECK+0.035, -1.30), (1.27, DECK+0.035, -0.30), 0.016, Look((0.34, 0.20, 0.09), WOOD), n=8)   # shovel
        with p.at((1.27, DECK+0.030, -0.30)): p.prism([(-0.09, 0), (0.09, 0), (0.08, 0.22), (0, 0.28), (-0.08, 0.22)], 0, 0.007, IRON, 0.002, axis='y')
        p.rod((1.14, DECK+0.03, -1.25), (1.14, DECK+0.03, 0.05), 0.014, IRON, n=8)                                  # crowbar
        p.rod((1.36, DECK+0.035, 0.20), (1.36, DECK+0.035, 0.95), 0.016, Look((0.34, 0.20, 0.09), WOOD), n=8)
        with p.at((1.36, DECK+0.035, 0.90)): p.prism([(-0.15, -0.03), (0.03, -0.05), (0.03, 0.05), (-0.15, 0.06)], -0.018, 0.018, IRON, 0.005, axis='y')
        for z in (-1.0, -0.1, 0.5): p.box((1.10, DECK, z-0.02), (1.40, DECK+0.012, z+0.02), ARMOUR2, 0.003)
    for i, x in enumerate((-0.28, -0.10, 0.08, 0.26)):
        with p.at((x, 1.02, 2.68)): jerrycan(p)
    p.box((-0.38, 1.00, 2.60), (0.38, 1.03, 2.86), ARMOUR2, 0.004)
    for y in (1.15, 1.30): p.tube([(-0.38, y, 2.61), (-0.38, y, 2.86), (0.38, y, 2.86), (0.38, y, 2.61)], 0.009, ARMOUR2, 6)
    # Grab rails by the places where the crew climbs in.
    for s, z in ((-1, -1.30), (-1, 0.40), (1, 0.40)): p.tube([(s*1.42, 1.22, z-0.16), (s*1.51, 1.22, z-0.13), (s*1.51, 1.22, z+0.13), (s*1.42, 1.22, z+0.16)], 0.016, IRON, 8)
    kit.dust(p, 0.45, 1.25, 0.75)
    return p


def jerrycan(p):
    c = Look((0.13, 0.14, 0.085), PAINT)
    p.prism(rounded(-0.08, 0.0, 0.08, 0.30, 0.02, 2), 0.0, 0.155, c, 0.008)
    if fine():
        for s in (-1, 1): p.tube([(-0.055, 0.05, 0.155), (0.055, 0.24, 0.155)][::s], 0.006, c, 5)
        for x in (-0.035, 0.0, 0.035): p.tube([(x, 0.30, 0.03), (x, 0.33, 0.04), (x, 0.33, 0.10), (x, 0.30, 0.11)], 0.006, c, 5)


def link_shape(p, pitch):
    """One link of the track, flat on the ground side -Y... its running length along Z."""
    w, h = 0.23, pitch * 0.5
    if kit.LOD == 2: p.box((-w, -0.03, -h*0.9), (w, 0.022, h*0.9), TRACK, 0, skip='-x +x'); return
    for s in (-1, 1):  # two shoes
        p.box((s*0.120-0.105, -0.018, -h*0.78), (s*0.120+0.105, 0.016, h*0.78), TRACK, 0.006)
        if fine():
            p.box((s*0.120-0.085, -0.040, -h*0.50), (s*0.120+0.085, -0.016, h*0.30), TYRE, 0.006)       # rubber pad
            p.box((s*0.120-0.10, -0.036, h*0.42), (s*0.120+0.10, -0.016, h*0.60), TRACK, 0.004)          # grouser
    if fine():
        p.rod((-w, 0, h), (w, 0, h), 0.015, IRON, n=6)
        for s in (-1, 1): p.box((s*w-0.018, -0.022, -h*0.3), (s*w+0.018, 0.022, h*1.15), TRACK, 0.005)
    p.prism([(-0.045, 0.01), (0.045, 0.01), (0.022, 0.085), (-0.022, 0.085)], -0.014, 0.014, TRACK, 0.004, axis='x')  # the horn that keeps it on


def link():
    p = Part('TankLink', ao=0.10); link_shape(p, 0.18); return p


def wheel():
    """A road wheel: two discs with rubber rims. The axle points along X; the outside is +X."""
    p = Part('TankWheel', ao=0.15); r = 0.288; n = 28
    for x0, x1, out in ((-0.17, -0.03, -1), (0.03, 0.17, 1)):
        prof = [(r-0.045, x0), (r, x0+0.012), (r, x1-0.012), (r-0.045, x1)]
        p.lathe(prof[:1] + [(r-0.008, x0)] + prof[1:3] + [(r-0.008, x1)] + prof[3:], TYRE, n, axis='x')
    if kit.LOD < 2:
        p.lathe([(0.243, 0.17), (0.232, 0.160), (0.225, 0.135), (0.205, 0.115), (0.130, 0.105), (0.105, 0.125), (0.100, 0.150)], ARMOUR, n, axis='x', wear=0.4)
        p.lathe([(0.243, -0.17), (0.230, -0.155), (0.20, -0.10), (0.05, -0.10)][::-1], ARMOUR2, n, axis='x')
    else: p.lathe([(0.243, 0.165), (0.10, 0.11)], ARMOUR, n, axis='x')
    p.lathe([(0.100, 0.150), (0.100, 0.185), (0.088, 0.198), (0.035, 0.202), (0.030, 0.212), (0, 0.212)], ARMOUR2, 20, axis='x', wear=0.5)
    for i in range(10): a = 2*math.pi*i/10; p.bolt((0.108, 0.155*math.cos(a), 0.155*math.sin(a)), (1, 0, 0), 0.014, IRON, h=0.016)
    for i in range(6): a = 2*math.pi*(i+.5)/6; p.bolt((0.198, 0.066*math.cos(a), 0.066*math.sin(a)), (1, 0, 0), 0.009, IRON)
    kit.dust(p, -1.0, 1.0, 1.2)
    return p


def sprocket():
    p = Part('TankSprocket', ao=0.15); n = 11
    for x in (-0.13, 0.13):
        o = []
        for i in range(n):
            for da, r in ((-0.30, 0.225), (-0.14, 0.292), (0.14, 0.292), (0.30, 0.225)): a = 2*math.pi*(i + da*1.0)/n; o.append((r*math.sin(a), r*math.cos(a)))
        if kit.LOD == 2: o = circle(0.26, 10)
        p.prism(o, x-0.016, x+0.016, BARE.but(rgb=(0.24, 0.23, 0.22)), 0.004, axis='x')
    p.lathe([(0.20, -0.13), (0.20, 0.13)], IRON, 22, axis='x')
    p.lathe([(0.205, 0.145), (0.17, 0.15), (0.14, 0.19), (0.07, 0.205), (0, 0.205)], ARMOUR, 22, axis='x', wear=0.4)
    for i in range(8): a = 2*math.pi*i/8; p.bolt((0.168, 0.155*math.cos(a), 0.155*math.sin(a)), (1, 0.3*math.cos(a), 0.3*math.sin(a)), 0.012, IRON, h=0.014)
    kit.dust(p, -1.0, 1.0, 1.0)
    return p


# The turret's walls: corners at the ring and at the roof, going round from the right of the gun.
LOW = [(0.30, -1.26), (0.98, -1.08), (1.13, -0.50), (1.10, 0.82), (0.82, 1.30), (-0.82, 1.30), (-1.10, 0.82), (-1.13, -0.50), (-0.98, -1.08), (-0.30, -1.26)]
HIGH = [(0.27, -0.90), (0.84, -0.78), (0.95, -0.38), (0.93, 0.74), (0.70, 1.20), (-0.70, 1.20), (-0.93, 0.74), (-0.95, -0.38), (-0.84, -0.78), (-0.27, -0.90)]
GUNNER = (0.10, 0.88, 0.33, 0.66)   # the gunner's window in the plate left of the gun: along it from, to; up it from, to


def turret_shape(inset=0.0, y0=0.05, y1=WALL):
    lo, hi = [], []
    for (x, z), (X, Z) in zip(LOW, HIGH):
        k = 1 - inset / math.hypot(x, z); K = 1 - inset / math.hypot(X, Z)
        lo.append((x*k, y0, z*k)); hi.append((X*K, y1, Z*K))
    return lo, hi


def window(lo, hi):
    """Corners of the gunner's window. lo[9]-lo[8] is the plate left of the gun."""
    a, b, c, d = lo[9], lo[8], hi[8], hi[9]; u0, u1, v0, v1 = GUNNER
    return [on(a, b, c, d, u0, v0), on(a, b, c, d, u1, v0), on(a, b, c, d, u1, v1), on(a, b, c, d, u0, v1)]


def turret():
    p = Part('TankTurret', ao=0.45); lo, hi = turret_shape(); n = len(lo)
    V = lo + hi + [tuple(q) for q in window(lo, hi)]
    F = []
    for i in range(n):
        j = (i+1) % n; F.append([[i, i+n, j+n, j]])
    F[8].append([2*n, 2*n+1, 2*n+2, 2*n+3]) 
    cx, cz, cr = CUPOLA; ring = [(cx + (cr+0.02)*math.cos(t), WALL, cz + (cr+0.02)*math.sin(t)) for t in np.linspace(0, 2*math.pi, 21)[:-1]]
    k = len(V); V += ring
    F.append([list(range(n, 2*n))[::-1], list(range(k, k+20))])
    F.append([list(range(n))])
    VV = np.array(V, float); mid = np.array((0, 0.4, 0))
    for f in F:
        l = VV[f[0]]; m = sum(np.cross(l[i-1], l[i]) for i in range(len(l)))
        if m @ (l.mean(0) - mid) < 0: f[0] = f[0][::-1]; m = -m
        for h in range(1, len(f)):
            q = VV[f[h]]; w = sum(np.cross(q[i-1]-q[0], q[i]-q[0]) for i in range(len(q)))
            if w @ m > 0: f[h] = f[h][::-1]
    p.solid(V, F, ARMOUR, 0.016, crease=12, drop=lambda n, c: n[1] < -0.9)
    # Lining and frame of the gunner's window.
    w = [np.array(q) for q in window(lo, hi)]; nrm = kit.unit(np.cross(w[1]-w[0], w[3]-w[0])); nrm = nrm if nrm[2] < 0 else -nrm
    c = np.mean(w, 0)
    for i in range(4):
        a, b = w[i-1], w[i]; e = -nrm*0.08; q = [a, b, b+e, a+e]
        if np.cross(q[1]-q[0], q[2]-q[0]) @ (c - a) < 0: q = q[::-1]
        p.solid(q, [[0, 1, 2, 3]], ARMOUR2, 0)
        out = lambda v: v + kit.unit(v - c)*0.055
        r = [a + nrm*0.025, b + nrm*0.025, out(b) + nrm*0.025, out(a) + nrm*0.025]
        if np.cross(r[1]-r[0], r[2]-r[0]) @ nrm < 0: r = r[::-1]
        p.plate(r, 0.04, ARMOUR, bevel=0.006)
    up = w[3] - w[0]; top = (w[2]+w[3])/2 + nrm*0.05 + kit.unit(up)*0.055; al = kit.unit(w[1]-w[0]); hw = np.linalg.norm(w[1]-w[0])/2
    f = kit.unit(nrm + np.array((0, 0.25, 0)))
    r = [top - al*hw, top + al*hw, top + al*hw + f*0.15, top - al*hw + f*0.15]
    if np.cross(r[1]-r[0], r[2]-r[0])[1] < 0: r = r[::-1]
    p.plate(r, 0.022, ARMOUR, bevel=0.005); p.rod(top - al*hw, top + al*hw, 0.013, IRON, n=8)
    # Bricks on the right cheek and both sides.
    def bricks(i, nu, nv, u0=0.05, u1=0.95, v0=0.10, v1=0.92):
        a, b, c, d = lo[i], lo[i+1], hi[i+1], hi[i]
        for iu in range(nu):
            for iv in range(nv):
                ua, ub = u0 + (u1-u0)*iu/nu + 0.008, u0 + (u1-u0)*(iu+1)/nu - 0.008
                va, vb = v0 + (v1-v0)*iv/nv + 0.015, v0 + (v1-v0)*(iv+1)/nv - 0.015
                q = [on(a, b, c, d, ua, va), on(a, b, c, d, ub, va), on(a, b, c, d, ub, vb), on(a, b, c, d, ua, vb)]
                m = np.cross(q[1]-q[0], q[3]-q[0]); m = kit.unit(m)
                if m @ (np.mean(q, 0) - mid) < 0: m = -m; q = q[::-1]
                p.plate([v + m*0.085 for v in q], 0.085, ARMOUR, bevel=0.011)
                ce = np.mean(q, 0)
                for v in q: p.bolt(ce + (v-ce)*0.78 + m*0.085, m, 0.010, ARMOUR2)
    bricks(0, 2, 2); bricks(1, 2, 2); bricks(2, 4, 2, 0.06, 0.94); bricks(6, 4, 2, 0.06, 0.94); bricks(7, 2, 2)
    # The box behind, with a rail basket and the crew's belongings.
    p.prism([(1.18, 0.20), (1.72, 0.30), (1.72, 0.76), (1.18, 0.80)], -0.66, 0.66, ARMOUR, 0.014, axis='x', drop=lambda n, c: n[2] < -0.8)
    for s in (-1, 1):
        for y in (0.30, 0.48, 0.66): p.tube([(s*0.70, y, 1.40), (s*0.98, y, 1.30), (s*1.02, y, 1.70), (s*0.95, y, 2.02), (0, y, 2.04)], 0.011, ARMOUR2, 6)
        for q in ((s*1.02, 1.70), (s*0.95, 2.02), (s*0.5, 2.03)): p.rod((q[0], 0.30, q[1]), (q[0], 0.66, q[1]), 0.010, ARMOUR2, n=6)
    p.box((-0.96, 0.285, 1.72), (0.96, 0.30, 2.03), ARMOUR2, 0.002)
    p.rod((-0.55, 0.40, 1.88), (0.20, 0.40, 1.88), 0.105, CANVAS, n=14, bevel=0.03)
    p.rod((-0.50, 0.57, 1.86), (0.32, 0.57, 1.86), 0.085, Look((0.11, 0.115, 0.075), CLOTH), n=14, bevel=0.03)
    for x in (-0.38, 0.05): p.rod((x-0.014, 0.40, 1.88), (x+0.014, 0.40, 1.88), 0.109, BLACK, n=14)
    p.box((0.42, 0.30, 1.74), (0.84, 0.56, 1.99), CANVAS, 0.035)
    p.box((0.46, 0.34, 1.99), (0.62, 0.50, 2.03), CANVAS, 0.015); p.box((0.66, 0.34, 1.99), (0.80, 0.50, 2.03), CANVAS, 0.015)
    p.box((-0.92, 0.30, 1.40), (-0.72, 0.52, 1.72), Look((0.13, 0.14, 0.085), PAINT), 0.010)
    # Cupola: posts between its windows, a lid on top.
    with p.at((cx, WALL, cz)):
        p.lathe([(0.40, -0.01), (0.40, 0.055), (0.375, 0.085), (0.30, 0.085)], ARMOUR, 32, axis='y', wear=0.5)
        p.lathe([(0.30, 0.245), (0.385, 0.245), (0.39, 0.255), (0.39, 0.285), (0.36, 0.315), (0.16, 0.335), (0, 0.338)], ARMOUR, 32, axis='y', wear=0.5)
        p.lathe([(0.30, 0.262), (0.30, 0.245)], ARMOUR2, 32, axis='y')
        for i in range(8):
            a = 2*math.pi*(i + 0.5)/8
            with p.at((0, 0, 0), ((0, 1, 0), a)): p.box((0.305, 0.08, -0.030), (0.368, 0.25, 0.030), ARMOUR, 0.008)
        p.tube([(-0.10, 0.335, 0.05), (-0.10, 0.375, 0.05), (0.10, 0.375, 0.05), (0.10, 0.335, 0.05)], 0.010, IRON, 6)
        p.box((-0.06, 0.285, 0.30), (0.06, 0.335, 0.42), ARMOUR2, 0.008)
    # Roof: the gunner's sight head, a hatch, a vent, and the machine gun.
    with p.at((-0.66, WALL, -0.40)):
        p.box((-0.13, -0.01, -0.13), (0.13, 0.17, 0.15), ARMOUR, 0.016)
        p.box((-0.09, 0.05, -0.135), (0.09, 0.14, -0.125), GREY, 0.003); p.box((-0.075, 0.062, -0.139), (0.075, 0.128, -0.134), Look((0.03, 0.022, 0.05), LENS), 0.002)
        p.box((-0.14, 0.165, -0.17), (0.14, 0.18, 0.16), ARMOUR, 0.005)
    with p.at((-0.50, WALL, 0.25)):
        p.lathe([(0.31, -0.01), (0.31, 0.025), (0.295, 0.040), (0.0, 0.052)], ARMOUR, 28, axis='y', wear=0.5)
        p.tube([(-0.10, 0.04, -0.14), (-0.10, 0.08, -0.14), (0.10, 0.08, -0.14), (0.10, 0.04, -0.14)], 0.010, IRON, 6)
        for x in (-0.12, 0.12): p.box((x-0.03, 0.02, 0.25), (x+0.03, 0.06, 0.37), ARMOUR2, 0.006)
    with p.at((0.02, WALL, 0.92)): p.lathe([(0.10, -0.01), (0.10, 0.03), (0.135, 0.045), (0.125, 0.075), (0, 0.095)], ARMOUR, 20, axis='y', wear=0.5)
    with p.at((-0.02, WALL, -0.20)): machine_gun(p)
    # Smoke dischargers, aerials, lifting eyes.
    def side():
        for k in range(4):
            with p.at((1.20, 0.34 + 0.11*(k % 2), 0.02 + 0.12*(k//2) + 0.05*(k % 2)), ((0, 1, 0), -0.55 - 0.12*k), ((1, 0, 0), 0.5)):
                smoke_pot(p)
        p.box((1.08, 0.26, -0.02), (1.20, 0.52, 0.30), ARMOUR2, 0.010)
        p.tube([(0.80, WALL-0.02, -0.55), (0.80, WALL+0.06, -0.55), (0.86, WALL+0.06, -0.45), (0.86, WALL-0.02, -0.45)], 0.013, ARMOUR2, 6)
        with p.at((0.70, 0.80, 1.48)):
            p.lathe([(0.035, -0.04), (0.035, 0.03), (0.022, 0.06), (0.022, 0.13), (0.010, 0.15)], BLACK, 12, axis='y')
            p.rod((0, 0.14, 0), (0, 1.45, 0.10), 0.006, BLACK, r2=0.0025, n=5)
    p.both_sides(side)
    return p


def smoke_pot(p):
    """Points along -Z."""
    with p.at((0, 0, 0), ((0, 1, 0), math.pi)):
        p.lathe([(0, -0.05), (0.040, -0.05), (0.040, 0.14), (0.034, 0.143), (0.032, 0.14), (0.032, 0.10), (0, 0.10)], [ARMOUR2, ARMOUR2, ARMOUR2, ARMOUR2, BLACK, BLACK], 14, wear=0.5)


def machine_gun(p):
    g = Look((0.045, 0.047, 0.050), GUNMETAL)
    p.rod((0, 0, 0), (0, 0.14, 0), 0.030, IRON, n=12, bevel=0.005)
    with p.at((0, 0.20, 0), ((1, 0, 0), 0.06)):
        p.box((-0.035, -0.05, -0.22), (0.035, 0.05, 0.24), g, 0.006)
        p.box((-0.038, 0.05, -0.16), (0.038, 0.068, 0.10), g, 0.006)
        p.rod((0, 0.005, -0.22), (0, 0.005, -0.62), 0.028, g, n=14)
        if fine():
            for k in range(6): p.rod((0, 0.005, -0.27 - 0.055*k), (0, 0.005, -0.285 - 0.055*k), 0.0295, BLACK, n=14)
        p.rod((0, 0.005, -0.62), (0, 0.005, -0.92), 0.013, g, n=10)
        p.rod((0, 0.005, -0.90), (0, 0.005, -0.99), 0.020, g, n=10, bevel=0.003)
        for s in (-1, 1): p.tube([(s*0.05, 0.02, 0.22), (s*0.05, 0.02, 0.30), (s*0.05, -0.06, 0.32)], 0.012, BLACK, 6)
        p.box((-0.20, -0.09, -0.09), (-0.04, 0.045, 0.10), Look((0.12, 0.13, 0.08), PAINT), 0.006)
        if fine():
            for k in range(7): p.rod((-0.05 + 0.002*k, 0.052 + 0.004*math.sin(k), -0.055 + 0.017*k), (-0.005, 0.052, -0.055 + 0.017*k), 0.0055, Look((0.60, 0.42, 0.16), BRASS), n=6)


def mantlet():
    """Everything that tips with the gun but does not recoil. Measured from the trunnion; -Z along the barrel."""
    p = Part('TankMantlet', ao=0.35)
    with p.at((0, 0, -0.30)):
        p.solid([(-0.36, -0.30, 0.12), (0.36, -0.30, 0.12), (0.36, 0.30, 0.12), (-0.36, 0.30, 0.12), (-0.20, -0.17, -0.20), (0.20, -0.17, -0.20), (0.20, 0.17, -0.20), (-0.20, 0.17, -0.20)],
                [[0, 1, 2, 3], [4, 7, 6, 5], [0, 4, 5, 1], [1, 5, 6, 2], [2, 6, 7, 3], [3, 7, 4, 0]], ARMOUR, 0.022)
        for x in (-0.27, 0.27):
            for y in (-0.21, 0.21): p.bolt((x, y, -0.04), (x*0.9, y*0.9, -0.45), 0.018, ARMOUR2)
    with p.at((0, 0, -0.48), ((0, 1, 0), math.pi)): p.lathe([(0.19, 0), (0.17, 0.05), (0.125, 0.12), (0.115, 0.24), (0.105, 0.25), (0.088, 0.25)], ARMOUR, 28, wear=0.4)
    p.rod((0.20, 0.06, -0.42), (0.20, 0.06, -0.60), 0.022, BLACK, n=12)          # the gun beside the gun
    p.rod((0.20, 0.06, -0.60), (0.20, 0.06, -0.66), 0.012, IRON, n=8)
    p.box((-0.255, 0.05, -0.50), (-0.155, 0.13, -0.40), ARMOUR2, 0.010); p.box((-0.235, 0.068, -0.503), (-0.175, 0.112, -0.499), Look((0.03, 0.02, 0.05), LENS), 0.002)
    return p


def barrel():
    """The part that jumps back when fired."""
    p = Part('TankBarrel', ao=0.20); B = BARREL
    with p.at((0, 0, 0), ((0, 1, 0), math.pi)):  # +Z is now along the barrel
        prof = [(0.088, 0.25), (0.084, 0.95), (0.090, 0.955), (0.090, 0.985), (0.080, 0.99), (0.076, 1.42), (0.082, 1.425), (0.082, 1.455), (0.074, 1.46),
                (0.074, 1.60), (0.098, 1.64), (0.102, 1.66), (0.102, 1.98), (0.098, 2.00), (0.072, 2.04), (0.066, 2.48), (0.072, 2.485), (0.072, 2.515), (0.064, 2.52), (0.060, B-0.34),
                (0.082, B-0.33), (0.090, B-0.32), (0.090, B-0.23), (0.066, B-0.21), (0.066, B-0.17), (0.090, B-0.15), (0.090, B-0.01), (0.084, B), (0.052, B), (0.050, B-0.01), (0.050, B-0.40), (0, B-0.40)]
        p.lathe(prof, [ARMOUR]*19 + [ARMOUR2]*9 + [BLACK]*3, 26, wear=0.5)
        for s in (-1, 1): p.box((s*0.075-0.022, -0.035, B-0.145), (s*0.075+0.022, 0.035, B-0.035), BLACK, 0.004)
        p.box((-0.012, 0.085, B-0.10), (0.012, 0.115, B-0.03), IRON, 0.003)
    return p


def breech():
    """The back end of the barrel, inside the turret: a machined block with its recoil cylinders."""
    p = Part('TankBreech', ao=0.20); b = BREECH
    with p.at(): p.lathe([(0.105, -0.25), (0.105, b-0.16)], BARE, 24)
    V = rounded(-0.15, -0.16, 0.15, 0.15, 0.04, 3)
    p.prism(V, b-0.17, b+0.09, BARE.but(rgb=(0.33, 0.325, 0.32)), 0.010, holes=[circle(0.056, 20)], wear=0.8)
    with p.at((0, 0, b+0.09), ((0, 1, 0), math.pi)): p.lathe([(0.0, 0.34), (0.054, 0.34), (0.054, 0.0)], [BLACK, BARE], 20)
    for x in (-0.085, 0.085): p.rod((x, 0.175, -0.10), (x, 0.175, b-0.02), 0.030, IRON, n=14, bevel=0.005); p.rod((x, 0.175, b-0.02), (x, 0.175, b+0.06), 0.014, BARE, n=10)
    p.box((0.15, -0.03, b-0.06), (0.175, 0.03, b+0.02), IRON, 0.005); p.rod((0.172, 0.0, b-0.02), (0.172, -0.16, b+0.03), 0.011, BARE, n=8); p.ball((0.172, -0.165, b+0.032), 0.020, BLACK)
    return p


def block():
    """The breech block: slides down to open."""
    p = Part('TankBlock', ao=0.1); b = BREECH
    p.box((-0.085, -0.085, b+0.030), (0.085, 0.080, b+0.085), BARE.but(rgb=(0.45, 0.44, 0.43)), 0.006, wear=0.8)
    p.lathe([(0.018, b+0.085), (0.015, b+0.088), (0, b+0.088)], IRON, 12)
    return p


def shell():
    """Stands on its base at the origin, pointing up."""
    p = Part('TankShell', ao=0.05)
    brass = Look((0.72, 0.50, 0.20), BRASS)
    p.lathe([(0, 0.004), (0.014, 0.004), (0.014, 0), (0.053, 0), (0.055, 0.003), (0.055, 0.010), (0.049, 0.014), (0.050, 0.024), (0.0485, 0.37), (0.046, 0.395), (0.046, 0.415)], brass, 24, axis='y')
    p.lathe([(0.0455, 0.415), (0.046, 0.42), (0.046, 0.452)], Look((0.055, 0.06, 0.05), PAINT), 24, axis='y')
    p.lathe([(0.047, 0.452), (0.047, 0.470)], Look((0.55, 0.28, 0.10), BRASS), 24, axis='y')
    p.lathe([(0.046, 0.470), (0.0455, 0.50), (0.041, 0.54), (0.032, 0.58), (0.021, 0.61)], Look((0.055, 0.06, 0.05), PAINT), 24, axis='y', crease=80)
    p.lathe([(0.0465, 0.478), (0.0462, 0.492)], Look((0.62, 0.45, 0.05), PAINT), 24, axis='y')
    p.lathe([(0.021, 0.61), (0.019, 0.625), (0.008, 0.645), (0, 0.647)], Look((0.55, 0.54, 0.52), STEEL), 16, axis='y', crease=80)
    return p


def shell_case():
    p = Part('TankCase', ao=0.05); brass = Look((0.72, 0.50, 0.20), BRASS)
    p.lathe([(0, 0.004), (0.014, 0.004), (0.014, 0), (0.053, 0), (0.055, 0.003), (0.055, 0.010), (0.049, 0.014), (0.050, 0.024), (0.0485, 0.37), (0.046, 0.395), (0.046, 0.415), (0.044, 0.415), (0.044, 0.03), (0, 0.03)], [brass]*11 + [brass.but(rgb=(0.20, 0.14, 0.07))]*2, 24, axis='y')
    return p


def gauge(p, at, r, look=None):
    """A dial facing +Z."""
    with p.at(at):
        p.lathe([(r, 0), (r, 0.018), (r*0.86, 0.022), (r*0.84, 0.012)][::1], BLACK, 16)
        p.lathe([(r*0.84, 0.012), (0, 0.012)], Look((0.03, 0.03, 0.03), POLYMER), 16)
        if fine():
            for i in range(9):
                a = math.radians(-130 + 32*i)
                with p.at((0, 0, 0.0125), ((0, 0, 1), -a)): p.box((-r*0.03, r*0.55, 0), (r*0.03, r*0.76, 0.0008), Look((0.75, 0.75, 0.70), POLYMER), 0)
            with p.at((0, 0, 0.0135), ((0, 0, 1), 0.9)): p.box((-r*0.035, -r*0.1, 0), (r*0.035, r*0.66, 0.001), Look((0.9, 0.25, 0.05), POLYMER), 0)


def switches(p, at, n, look=GREY):
    """A panel of switches facing +Z."""
    with p.at(at):
        p.box((-0.03*n - 0.02, -0.05, 0), (0.03*n + 0.02, 0.05, 0.015), look, 0.004)
        for i in range(n):
            x = -0.03*(n-1) + 0.06*i
            p.rod((x, -0.01, 0.015), (x, -0.004 + 0.012*((i*5) % 3 - 1), 0.035), 0.0045, BARE, n=6)
            p.box((x-0.006, 0.025, 0.015), (x+0.006, 0.033, 0.0185), LAMP.but(rgb=[(0.05, 0.9, 0.15), (1.0, 0.45, 0.05), (0.9, 0.05, 0.03)][(i*7) % 3]), 0)


def handwheel(p, at, r, axis):
    z = kit.unit(axis); x = kit.unit(np.cross([0, 1, 0] if abs(z[1]) < 0.9 else [1, 0, 0], z)); y = np.cross(z, x); at = np.array(at, float)
    p.tube([at + r*(math.cos(t)*x + math.sin(t)*y) for t in np.linspace(0, 2*math.pi, 21)[:-1]], 0.011, BLACK, 7, closed=True)
    for k in range(3): t = 2*math.pi*k/3; p.rod(at, at + r*(math.cos(t)*x + math.sin(t)*y), 0.007, BARE, n=6)
    p.rod(at - z*0.06, at + z*0.015, 0.018, BARE, n=10)


def room(p, faces, look):
    """Walls seen from inside: each face a list of corners (or outline and holes), whichever way round."""
    mid = np.mean([q for f in faces for q in (f[0] if isinstance(f[0][0], (list, tuple, np.ndarray)) else f)], 0)
    for f in faces:
        loops = [np.array(l, float) for l in f] if isinstance(f[0][0], (list, tuple, np.ndarray)) else [np.array(f, float)]
        V, F = [], [[]]
        m = sum(np.cross(loops[0][i-1]-loops[0][0], loops[0][i]-loops[0][0]) for i in range(len(loops[0])))
        if m @ (mid - loops[0].mean(0)) < 0: loops[0] = loops[0][::-1]; m = -m
        for j, l in enumerate(loops):
            if j:
                w = sum(np.cross(l[i-1]-l[0], l[i]-l[0]) for i in range(len(l)))
                if w @ m > 0: l = l[::-1]
            F[0].append(list(range(len(V), len(V)+len(l)))); V += list(l)
        p.solid(V, F, look, 0)


def driver_room():
    """What the driver sits in. Hull space."""
    p = Part('TankDriverRoom', ao=0.30)
    if kit.LOD == 2: return p
    x0, x1, f, r, back = -1.02, 0.02, 0.475, DECK-0.03, -0.88
    X0, X1, y0, y1 = SLOT
    def front(x, y): k = (y - 1.09)/(DECK - 1.09); return (x, y, -1.72 + 0.22*k)
    w = [front(X0, y0), front(X1, y0), front(X1, y1), front(X0, y1)]
    room(p, [
        [(x0, f, back), (x1, f, back), (x1, f, -2.00), (x0, f, -2.00)],
        [(x0, r, back), (x1, r, back), front(x1, r), front(x0, r)],
        [(x0, f, back), (x1, f, back), (x1, r, back), (x0, r, back)],
        [[front(x0, 1.06), front(x1, 1.06), front(x1, r), front(x0, r)], w],
        [(x0, 0.98, -2.42), (x1, 0.98, -2.42), front(x1, 1.06), front(x0, 1.06)],
        [(x0, f, -2.00), (x1, f, -2.00), (x1, 0.98, -2.42), (x0, 0.98, -2.42)],
        [(x0, f, back), (x0, f, -2.00), (x0, 0.98, -2.42), front(x0, 1.06), front(x0, r), (x0, r, back)],
        [(x1, f, back), (x1, f, -2.00), (x1, 0.98, -2.42), front(x1, 1.06), front(x1, r), (x1, r, back)]], INSIDE)
    # A padded frame round the window, where foreheads go.
    o = [front(X0-0.035, y0-0.03), front(X1+0.035, y0-0.03), front(X1+0.035, y1+0.035), front(X0-0.035, y1+0.035)]
    nn = np.array((0, -0.22, 0.41)); nn = nn/np.linalg.norm(nn); nn = np.array((0, 0.0, 1.0))
    q = [np.array(v) + nn*0.03 for v in o]; h = [np.array(v) + nn*0.03 for v in w]
    p.plate(q, 0.035, BLACK, [h], bevel=0.010)
    for s in (X0+0.06, X1-0.06): p.bolt((s, y1+0.05, front(0, y1+0.05)[2]+0.005), (0, 0, 1), 0.010, BARE)
    # Instrument panel right of the levers, below the window.
    with p.at((-0.20, 0.965, -1.735), ((1, 0, 0), -0.50)):
        p.box((-0.18, -0.10, -0.02), (0.18, 0.085, 0.0), GREY, 0.006)
        gauge(p, (-0.11, 0.02, 0), 0.046); gauge(p, (0.0, 0.02, 0), 0.046); gauge(p, (0.11, 0.02, 0), 0.046)
        switches(p, (0, -0.072, 0), 4)
    with p.at((-0.82, 0.98, -1.74), ((1, 0, 0), -0.5)): p.box((-0.10, -0.08, -0.02), (0.10, 0.07, 0.0), GREY, 0.006); gauge(p, (-0.045, 0.0, 0), 0.036); gauge(p, (0.045, 0.0, 0), 0.036)
    # Pipes, boxes and cables on the walls.
    for y, rr, c in ((1.40, 0.014, GREY), (1.36, 0.009, RED), (1.33, 0.009, Look((0.5, 0.42, 0.10), PAINT))): p.tube([(x0+0.025, y, -0.90), (x0+0.025, y, -1.40), (x0+0.03, y-0.02, -1.52)], rr, c, 7)
    p.box((x0, 0.85, -1.18), (x0+0.10, 1.12, -0.95), INSIDE2, 0.010); p.box((x0+0.10, 0.90, -1.14), (x0+0.108, 1.07, -0.99), GREY, 0.003)
    p.rod((x0+0.10, 0.70, -1.30), (x0+0.10, 0.70, -0.98), 0.055, RED, n=16, bevel=0.015); p.rod((x0+0.10, 0.70, -1.30), (x0+0.10, 0.70, -1.36), 0.016, BARE, n=8)   # extinguisher
    p.box((x1-0.11, 0.62, -1.55), (x1, 1.05, -0.95), INSIDE2, 0.012)
    with p.at((x1-0.11, 0.84, -1.25), ((0, 1, 0), -math.pi/2)): switches(p, (0.0, 0.08, 0), 5); gauge(p, (-0.12, -0.05, 0), 0.04); gauge(p, (0.0, -0.05, 0), 0.04)
    p.tube([(x1-0.02, 1.05, -1.2), (x1-0.03, 1.2, -1.25), (x1-0.02, 1.38, -1.1), (x1-0.05, 1.45, -0.95)], 0.012, BLACK, 7)
    for s in (-0.66, -0.34):  # pedals
        with p.at((s, 0.62, -2.00), ((1, 0, 0), -0.6)): p.box((-0.055, -0.08, -0.008), (0.055, 0.08, 0.008), BLACK, 0.006); p.rod((0, 0, 0), (0, -0.02, 0.0-0.12), 0.010, BARE, n=6)
    for s in (-1, 1): p.box((-0.50 + s*0.19 - 0.045, f, -1.72), (-0.50 + s*0.19 + 0.045, f+0.09, -1.48), GREY, 0.010)     # boxes the levers stand in
    # Seat.
    p.box((-0.72, 0.475, -1.48), (-0.28, 0.50, -1.02), GREY, 0.006)
    p.box((-0.71, 0.495, -1.47), (-0.29, 0.560, -1.04), BLACK, 0.025)
    with p.at((-0.50, 0.56, -0.98), ((1, 0, 0), 0.20)): p.box((-0.20, 0, -0.03), (0.20, 0.50, 0.03), BLACK, 0.022)
    # Ribs under the roof, a lamp.
    for z in (-1.02, -1.30): p.box((x0, r-0.025, z-0.02), (x1, r+0.01, z+0.02), INSIDE, 0.005)
    p.box((-0.30, r-0.045, -1.19), (-0.14, r, -1.11), GREY, 0.006); p.box((-0.285, r-0.050, -1.18), (-0.155, r-0.044, -1.12), LAMP, 0)
    kit.lamps(p, [((-0.22, r-0.10, -1.15), 0.085)], 0.16)
    return p


def turret_room():
    """The fighting compartment, in turret space: walls, basket, racks, seats."""
    p = Part('TankTurretRoom', ao=0.30)
    if kit.LOD == 2: return p
    lo, hi = turret_shape(0.06, 0.02, WALL - 0.035); n = len(lo)
    w = window(lo, hi); faces = []
    for i in range(n):
        j = (i+1) % n; q = [lo[i], lo[j], hi[j], hi[i]]
        if i == 8: faces.append([q, w])
        elif i == 4:  # open to the rack behind
            a = [on(lo[i], lo[j], hi[j], hi[i], u, v) for u, v in ((0.10, 0.25), (0.90, 0.25), (0.90, 0.88), (0.10, 0.88))]; faces.append([q, a]); rack = a
        else: faces.append(q)
    cx, cz, cr = CUPOLA
    faces.append([hi, [(cx + cr*math.cos(t), WALL-0.035, cz + cr*math.sin(t)) for t in np.linspace(0, 2*math.pi, 21)[:-1]]])
    R, floor = 0.93, -0.86
    faces.append([lo, [(R*math.cos(t), 0.02, R*math.sin(t)) for t in np.linspace(0, 2*math.pi, 33)[:-1]]])
    room(p, faces, INSIDE)
    # Cupola throat, seen from within.
    with p.at((cx, 0, cz)): p.lathe([(cr, WALL+0.085), (cr, WALL-0.035)], INSIDE2, 32, axis='y'); p.lathe([(0.30, WALL+0.245), (0, WALL+0.275)], INSIDE, 32, axis='y')
    with p.at((cx, 0, cz)): p.lathe([(0.285, WALL+0.075), (0.30, WALL+0.088), (0.315, WALL+0.075)][::-1], BLACK, 32, axis='y')
    # The basket hangs below the ring and turns with everything.
    p.lathe([(R, 0.02), (R, floor)], INSIDE2, 40, axis='y'); p.lathe([(R, floor), (0, floor)], GREY, 40, axis='y')
    p.lathe([(R-0.05, -0.02), (R-0.05, 0.03), (R+0.01, 0.03)][::1], BARE, 40, axis='y')
    if fine():
        for i in range(20):
            a = 2*math.pi*i/20; p.bolt((R*math.cos(a)*0.999, -0.10, R*math.sin(a)*0.999), (-math.cos(a), 0, -math.sin(a)), 0.011, GREY)
        for k in range(-4, 5):
            z = 0.2*k; half = math.sqrt(max(0.02, (R-0.03)**2 - z*z)); p.box((-half, floor, z-0.008), (half, floor+0.006, z+0.008), BARE, 0.002)
    # Window frame for the gunner.
    c = np.mean(w, 0); q = [np.array(v) for v in w]; nr = kit.unit(np.cross(q[1]-q[0], q[3]-q[0])); nr = nr if nr[2] > 0 else -nr
    o = [v + kit.unit(v - c)*0.045 + nr*0.028 for v in q]; h = [v + nr*0.028 for v in q]
    if np.cross(o[1]-o[0], o[2]-o[0]) @ nr < 0: o = o[::-1]
    p.plate(o, 0.030, BLACK, [h], bevel=0.009)
    # The rack in the back of the turret.
    b = [np.array(v) for v in rack]
    with p.at((0, 0, 0)):
        x = 0.62; z0, z1, y0, y1 = 1.19, 1.68, 0.235, 0.735
        room(p, [[(-x, y0, z0), (x, y0, z0), (x, y0, z1), (-x, y0, z1)], [(-x, y1, z0), (x, y1, z0), (x, y1, z1), (-x, y1, z1)], [(-x, y0, z1), (x, y0, z1), (x, y1, z1), (-x, y1, z1)],
                 [(-x, y0, z0), (-x, y1, z0), (-x, y1, z1), (-x, y0, z1)], [(x, y0, z0), (x, y1, z0), (x, y1, z1), (x, y0, z1)]], INSIDE2)
        for k in range(6): p.box((-0.50 + 0.20*k - 0.008, y0, 1.22), (-0.50 + 0.20*k + 0.008, y1, 1.64), GREY, 0.003)
        p.box((-x, 0.478, 1.22), (x, 0.492, 1.64), GREY, 0.003)
    # Rack on the left wall for the gunner.
    p.box((-0.90, -0.36, 0.02), (-0.66, -0.34, 0.64), GREY, 0.004)
    p.box((-0.87, -0.06, 0.02), (-0.845, -0.02, 0.64), GREY, 0.004)
    # Seats.
    for (x, y, z), post in (((-0.58, -0.32, -0.50), True), ((0.50, 0.28, 0.33), True)):
        p.box((x-0.19, y-0.06, z-0.18), (x+0.19, y, z+0.18), BLACK, 0.024); p.rod((x, floor, z), (x, y-0.06, z), 0.028, BARE, n=12)
    with p.at((-0.58, -0.28, -0.28), ((1, 0, 0), 0.12)): p.box((-0.17, 0, -0.02), (0.17, 0.30, 0.03), BLACK, 0.02)
    p.tube([(0.30, -0.18, 0.02), (0.30, -0.18, -0.10), (0.70, -0.18, -0.10), (0.70, -0.18, 0.02)], 0.014, BARE, 7); p.rod((0.50, floor, -0.02), (0.50, -0.18, -0.10), 0.014, BARE, n=8)
    # Gunner's corner: boxes, dials, handwheel. His handle is drawn by the game.
    with p.at((-0.985, 0.22, -0.42), ((0, 1, 0), math.pi/2 - 0.10)):
        p.box((-0.15, -0.12, -0.03), (0.15, 0.10, 0.02), GREY, 0.008); gauge(p, (-0.07, 0.03, 0.02), 0.038); gauge(p, (0.05, 0.03, 0.02), 0.038); switches(p, (0, -0.07, 0.02), 4)
    p.box((-0.84, 0.0, -0.99), (-0.34, 0.16, -0.90), GREY, 0.010)
    with p.at((-0.58, 0.085, -0.90)): switches(p, (-0.13, 0.02, 0), 3); gauge(p, (0.06, 0.02, 0), 0.040); gauge(p, (0.16, 0.02, 0), 0.040)
    handwheel(p, (-0.30, 0.10, -0.70), 0.075, (0.5, 0.2, 1))
    # Loader's and commander's side: radio, first aid, pipes.
    with p.at((0.99, 0.36, -0.10), ((0, 1, 0), -math.pi/2)):
        p.box((-0.22, -0.15, -0.02), (0.22, 0.15, 0.12), Look((0.11, 0.12, 0.085), PAINT), 0.012)
        for x in (-0.15, -0.07, 0.01):
            with p.at((x, -0.07, 0.12)): p.lathe([(0.022, 0), (0.020, 0.024), (0, 0.024)], BLACK, 12, wear=0.3)
        p.box((-0.17, 0.02, 0.12), (0.02, 0.10, 0.124), Look((0.10, 0.55, 0.20), GLOW), 0.001); p.box((0.06, -0.11, 0.12), (0.18, 0.11, 0.128), BLACK, 0.004)
        p.tube([(0.10, -0.15, 0.10), (0.08, -0.26, 0.14), (-0.02, -0.28, 0.12), (-0.06, -0.20, 0.10)], 0.008, BLACK, 6)
    for y, rr, k in ((0.70, 0.012, GREY), (0.67, 0.008, RED)):
        p.tube([(0.80, y, -0.66), (0.90, y, -0.30), (0.90, y, 0.60), (0.72, y, 1.06)], rr, k, 7)
        p.tube([(-0.80, y, -0.55), (-0.90, y, -0.25), (-0.90, y, 0.60), (-0.72, y, 1.06)], rr, k, 7)
    # Ribs and lamps under the roof.
    for z in (-0.55, 0.62): p.box((-0.86, WALL-0.065, z-0.02), (0.86, WALL-0.03, z+0.02), INSIDE, 0.006)
    for x, z in ((-0.30, 0.10), (0.05, 0.80)):
        p.box((x-0.08, WALL-0.075, z-0.04), (x+0.08, WALL-0.035, z+0.04), GREY, 0.006); p.box((x-0.065, WALL-0.080, z-0.03), (x+0.065, WALL-0.074, z+0.03), LAMP, 0)
    kit.lamps(p, [((-0.30, WALL-0.13, 0.10), 0.11), ((0.05, WALL-0.13, 0.80), 0.11)], 0.15)
    return p


def lever():
    """A driver's lever: foot at the origin, grip 0.50 up."""
    p = Part('TankLever', ao=0.05)
    p.rod((0, 0, 0), (0, 0.44, 0), 0.012, BARE, r2=0.010, n=10)
    p.lathe([(0.012, 0.42), (0.022, 0.425), (0.021, 0.45), (0.023, 0.47), (0.021, 0.49), (0.023, 0.51), (0.021, 0.53), (0.023, 0.55), (0.018, 0.567), (0, 0.57)], BLACK, 14, axis='y', crease=70)
    p.tube([(0.0, 0.43, -0.012), (0.0, 0.47, -0.040), (0.0, 0.54, -0.040)], 0.006, BARE, 6)
    return p


def handle():
    """The gunner's handle. Grip at the origin, upright; its stalk goes down and forward."""
    p = Part('TankHandle', ao=0.05)
    p.lathe([(0, -0.070), (0.018, -0.068), (0.022, -0.05), (0.020, -0.02), (0.023, 0.01), (0.021, 0.04), (0.024, 0.055), (0.020, 0.072), (0, 0.076)], BLACK, 14, axis='y', crease=70)
    p.box((-0.007, 0.020, -0.045), (0.007, 0.048, -0.018), RED, 0.003)
    p.rod((0, -0.06, 0), (0, -0.14, -0.07), 0.012, BARE, n=8)
    return p


def make():
    lit = kit.lit
    return [hull(), turret(), mantlet(), barrel(), lit(breech(), 0.34), lit(block(), 0.34), wheel(), sprocket(), link(), lit(shell(), 0.22), shell_case(), driver_room(), turret_room(), lit(lever(), 0.3), lit(handle(), 0.3)]


TOGETHER = [['TankHull'], ['TankTurret'], ['TankMantlet', 'TankBarrel', 'TankBreech', 'TankBlock'], ['TankWheel'], ['TankSprocket'], ['TankLink'], ['TankShell'], ['TankCase'], ['TankDriverRoom'], ['TankTurretRoom'], ['TankLever'], ['TankHandle']]
