"""Things in a street that the photographed models do not cover."""
import math
import numpy as np
from kit import Part, Look, fine, level, rounded, PAINT, GUNMETAL, POLYMER, STEEL, RUBBER, GLOW, LENS
from guns import side, GUN2, HOLE


def wheelie_bin():
    """A bin on two wheels: its back is at +Z, where the handle is."""
    p = Part('WheelieBin', ao=0.3); BODY = Look((0.045, 0.075, 0.050), POLYMER); LID = Look((0.030, 0.050, 0.035), POLYMER); SOFT = Look((0.018, 0.018, 0.019), RUBBER)
    def ring(y, hw, z0, z1, r=0.045, n=3):
        return [(x, y, z) for x, z in rounded(-hw, z0, hw, z1, r, n)]
    rows = [ring(0.06, 0.205, -0.235, 0.205), ring(0.50, 0.245, -0.285, 0.235), ring(0.93, 0.280, -0.330, 0.265), ring(0.955, 0.292, -0.345, 0.275), ring(0.985, 0.292, -0.345, 0.275)]
    for a, b in zip(rows, rows[1:]):
        k = len(a); p.grid(np.array([a + a[:1], b + b[:1]]), BODY, closeu=False) if False else None
        for i in range(k):
            q = [a[i], a[(i+1) % k], b[(i+1) % k], b[i]]; n = np.cross(np.subtract(q[1], q[0]), np.subtract(q[3], q[0])); n = n / max(np.linalg.norm(n), 1e-9)
            c = np.mean(q, 0) - [0, np.mean(q, 0)[1], -0.02]
            if n @ c < 0: q, n = q[::-1], -n
            p.raw(q, [n]*4, [(0, 1, 2), (0, 2, 3)], BODY)
    p.box((-0.200, 0.055, -0.230), (0.200, 0.070, 0.200), BODY, 0.004)
    side(p, [(-0.365, 0.985), (-0.350, 1.005), (-0.100, 1.055), (0.200, 1.060), (0.285, 1.040), (0.300, 0.985)], 0.300, LID, 0.018)
    for s in (-1, 1):
        p.rod((s*0.225, 0.100, 0.215), (s*0.275, 0.100, 0.215), 0.100, SOFT, n=level(22, 12, 8), bevel=0.010)
        p.rod((s*0.274, 0.100, 0.215), (s*0.279, 0.100, 0.215), 0.055, BODY, n=16, bevel=0.003)
        p.box((s*0.235-0.018, 0.930, 0.262), (s*0.235+0.018, 0.985, 0.352), BODY, 0.006)
    p.rod((-0.255, 0.965, 0.335), (0.255, 0.965, 0.335), 0.014, BODY, n=12)
    p.rod((-0.24, 0.100, 0.215), (0.24, 0.100, 0.215), 0.012, GUN2, n=8)
    if fine():
        for x in (-0.13, 0, 0.13): p.box((x-0.012, 0.12, -0.262), (x+0.012, 0.80, -0.236), BODY, 0.006)
        p.box((-0.09, 0.62, -0.312), (0.09, 0.74, -0.302), Look((0.5, 0.5, 0.48), PAINT), 0.001)
    return p


def hard_case(name='HardCase', rgb=(0.085, 0.085, 0.060)):
    """A moulded transport case, lying down."""
    p = Part(name, ao=0.15); SHELL = Look(rgb, POLYMER); HARD = Look((0.022, 0.022, 0.023), POLYMER)
    p.box((-0.40, 0.000, -0.24), (0.40, 0.185, 0.24), SHELL, 0.018); p.box((-0.40, 0.195, -0.24), (0.40, 0.330, 0.24), SHELL, 0.018)
    p.box((-0.394, 0.180, -0.234), (0.394, 0.200, 0.234), HARD, 0.002)
    for z in (-0.16, -0.055, 0.055, 0.16):
        p.box((-0.33, 0.326, z-0.022), (0.33, 0.342, z+0.022), SHELL, 0.006)
    for x in (-0.30, -0.10, 0.10, 0.30):
        for s in (-1, 1):
            p.box((x-0.030, 0.015, s*0.246-0.008), (x+0.030, 0.165, s*0.246+0.008), SHELL, 0.005); p.box((x-0.030, 0.215, s*0.246-0.008), (x+0.030, 0.318, s*0.246+0.008), SHELL, 0.005)
    for x in (-0.20, 0.20): p.box((x-0.035, 0.130, -0.262), (x+0.035, 0.250, -0.240), HARD, 0.004)
    p.box((-0.075, 0.140, -0.258), (0.075, 0.165, -0.240), HARD, 0.004)
    p.tube([(-0.07, 0.150, -0.252), (-0.065, 0.140, -0.285), (0.065, 0.140, -0.285), (0.07, 0.150, -0.252)], 0.0085, HARD, 8)
    for s in (-1, 1):
        p.box((s*0.400-0.006, 0.120, -0.060), (s*0.400+0.006, 0.160, 0.060), HARD, 0.003)
        p.tube([(s*0.405, 0.145, -0.055), (s*0.432, 0.135, -0.050), (s*0.432, 0.135, 0.050), (s*0.405, 0.145, 0.055)], 0.0080, HARD, 8)
    for s in (-1, 1): p.rod((s*0.33-0.02, 0.022, 0.235), (s*0.33+0.02, 0.022, 0.235), 0.022, Look((0.018, 0.018, 0.019), RUBBER), n=12)
    return p


def traffic_light():
    """Stands on its pole at the origin; its lamps look toward -Z."""
    p = Part('TrafficLight', ao=0.3); POLE = Look((0.10, 0.105, 0.11), PAINT); BOX = Look((0.020, 0.021, 0.022), POLYMER)
    p.rod((0, 0, 0), (0, 3.55, 0), 0.055, POLE, n=level(16, 10, 6)); p.rod((0, 0, 0), (0, 0.55, 0), 0.085, POLE, n=level(16, 10, 6), bevel=0.01)
    for y0, h, lamps in ((2.35, 0.96, ((0.80, (0.55, 0.03, 0.02)), (0.48, (0.30, 0.16, 0.02)), (0.16, (0.02, 0.16, 0.07)))),):
        p.box((-0.165, y0, -0.235), (0.165, y0+h, -0.060), BOX, 0.020)
        p.box((-0.230, y0-0.05, -0.085), (0.230, y0+h+0.05, -0.075), BOX, 0.003)
        for dy, rgb in lamps:
            lit = dy > 0.7
            p.rod((0, y0+dy, -0.232), (0, y0+dy, -0.246), 0.105, Look((1.0, 0.10, 0.05) if lit else rgb, GLOW if lit else LENS), n=24)
            if fine():
                n = 15; a = np.linspace(math.radians(-25), math.radians(205), n)
                P = np.array([[(0.118*math.cos(t), y0+dy+0.118*math.sin(t), z) for t in a] for z in (-0.232, -0.385)]); p.grid(P, BOX, both=True)
        p.box((-0.03, y0+0.15, -0.08), (0.03, y0+0.21, 0.0), BOX, 0.004); p.box((-0.03, y0+0.75, -0.08), (0.03, y0+0.81, 0.0), BOX, 0.004)
    p.box((-0.06, 1.05, -0.115), (0.06, 1.27, -0.045), Look((0.60, 0.42, 0.02), PAINT), 0.010); p.rod((0, 1.13, -0.114), (0, 1.13, -0.122), 0.026, GUN2, n=16)   # button
    return p


def bollard():
    p = Part('Bollard', ao=0.2); C = Look((0.055, 0.058, 0.060), PAINT)
    p.lathe([(0.072, 0.0), (0.072, 0.02), (0.058, 0.03), (0.055, 0.92), (0.048, 0.965), (0.030, 0.985), (0, 0.990)], C, level(20, 12, 8), axis='y')
    p.lathe([(0.0562, 0.78), (0.0562, 0.86)], Look((0.62, 0.62, 0.60), PAINT), level(20, 12, 8), axis='y'); return p


def make(): return [wheelie_bin(), hard_case(), traffic_light(), bollard()]
