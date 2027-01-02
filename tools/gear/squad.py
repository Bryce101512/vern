"""The light squad vehicle: an open off-road car for four, of the kind infantry has used since about 2020.
Its bodywork is one flowing shape (solid.py); frame, seats, dashboard and the rest are made of tools/models/kit.py pieces.
Measurements belong to physics/jeep_spec.h and game/seats.cpp."""
import os, sys
import math
import numpy as np

from cars import table
from solid import along, both, box, curve, either, outline, rod, smooth, without

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models'))
FRONT, REAR, AXLE_Y, ARCH = -1.20, 1.15, 0.37, 0.465


class Squad:
    """Bonnet, wings and tub. Nose toward -Z."""
    lo, hi = (0.0, 0.42, -2.02), (0.96, 1.14, 2.00)
    bonnet = [(-0.66, 0.60), (-1.86, 0.60), (-1.925, 0.64), (-1.945, 0.76), (-1.930, 0.90), (-1.875, 0.960), (-1.60, 0.995), (-1.10, 1.028), (-0.66, 1.050)]
    wing = [(-0.64, 0.50), (-0.64, 0.945), (-0.80, 0.955), (-1.25, 0.945), (-1.66, 0.915), (-1.84, 0.880), (-1.905, 0.800), (-1.915, 0.640), (-1.870, 0.560), (-1.70, 0.52)]

    def __init__(self):
        self.bonnet_line = curve(self.bonnet, 6, True, corners=(0, 1, 8))
        self.wing_line = curve(self.wing, 6, True, corners=(0, 1, 9))

    def front_end(self, x, y, z):
        crown = 0.020 * (x / 0.6) ** 2
        dome = 0.018 * (1 - smooth(x, 0.25, 0.33)) * smooth(y, 0.85, 0.95)
        b = both(outline(z, y + crown - dome, self.bonnet_line), x - 0.640 + 0.030 * smooth(-z, 1.2, 1.9), 0.035)
        half = 0.868 - 0.115 * smooth(-z, 1.66, 1.95) ** 1.5 - 0.020 * smooth(y, 0.78, 0.95)
        w = both(outline(z, y, self.wing_line), np.maximum(x - half, 0.52 - x), 0.045)
        return either(b, w, 0.018)

    def tub(self, p, x, y, z):
        q = np.stack([x, y, z], 1)
        low = 0.055 * smooth(0.64 - y, 0, 0.14)                           # the flanks slope in underneath
        swage = 0.006 * (1 - smooth(np.abs(y - 0.845) - 0.022, 0, 0.010)) * smooth(0.02 - np.abs(z - 0.62) + 1.16, 0, 0.05)
        outer = box(np.stack([x + low + swage, y, z], 1), (0, 0.745, 0.610), (0.790, 0.245, 1.295), 0.022)
        d = without(outer, box(q, (0, 0.960, 0.610), (0.752, 0.400, 1.257), 0.030), 0.010)
        d = without(d, box(q, (0.80, 0.975, -0.415), (0.20, 0.235, 0.215), 0.055), 0.012)     # the door is only a low sill
        d = np.minimum(d, box(q, (0.680, 0.720, REAR), (0.105, 0.195, 0.52), 0.035))           # a box over the back wheel
        return d

    def __call__(self, p):
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        d = np.minimum(self.front_end(x, y, z), self.tub(p, x, y, z))
        a = np.minimum(np.hypot(z - FRONT, y - AXLE_Y), np.hypot(z - REAR, y - AXLE_Y)) - ARCH
        d = d - 0.022 * smooth(0.055 - a, 0, 0.018) * smooth(x, 0.72, 0.80)                    # black flares
        d = without(d, np.maximum(a, 0.595 - x), 0.008)
        q = np.stack([x, y, z], 1)
        d = without(d, box(q, (0, 0.795, -1.95), (0.455, 0.085, 0.055), 0.020), 0.006)         # behind the grille
        return d

    def regions(self, p):
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        head = np.maximum(box(np.stack([x, y, z * 0], 1), (0.640, 0.800, 0), (0.118, 0.052, 1), 0.012), z + 1.72)
        tail = np.maximum(box(np.stack([x, y, z * 0], 1), (0.690, 0.780, 0), (0.040, 0.105, 1), 0.010), 1.86 - z)
        far = np.full(len(p), 1.0, np.float32)
        return np.stack([far, far, far, head, tail], 1)

    def paint(self, p, n, fine=0.004):
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        nx, ny, nz = np.abs(n[:, 0]), n[:, 1], n[:, 2]
        k = len(p)
        color, tint, metal, high = np.full((k, 3), 1.0, np.float32), np.ones(k, np.float32), np.zeros(k, np.float32), np.zeros(k, np.float32)
        rough = np.full(k, 0.58, np.float32)
        inside = lambda d: np.clip(0.5 - d / fine, 0, 1)

        def lay(w, c, r, m=0.0):
            nonlocal color, rough, metal, tint
            w = np.asarray(w, np.float32)
            color = color * (1 - w[:, None]) + np.asarray(c, np.float32) * w[:, None]
            rough, metal, tint = rough + (r - rough) * w, metal + (m - metal) * w, tint * (1 - w)
        black, soot, steel = (0.020, 0.020, 0.021), (0.005, 0.005, 0.005), (0.30, 0.29, 0.28)
        flank, top, face = smooth(nx, 0.55, 0.7), smooth(ny, 0.55, 0.7), smooth(-nz, 0.45, 0.6)
        line = lambda d, w=0.0014: np.clip(1.3 - np.abs(d) / (0.6 * fine + w), 0, 1)

        def gap(w):
            nonlocal high
            lay(w, soot, 0.9); high = high - 0.004 * w
        # Bonnet: shut lines, a vent, catches.
        nose = z < -0.66
        gap(line(x - 0.560) * top * (z > -1.86) * (z < -0.735)); gap(line(z + 0.735) * top * (x < 0.560)); gap(line(z + 1.845) * (x < 0.560) * smooth(ny, 0.1, 0.4) * nose)
        vent = np.maximum(np.abs(x - 0.155) - 0.095, np.abs(z + 1.12) - 0.13)
        w = inside(vent) * top * nose
        slats = smooth(np.sin((z + 1.12) / 0.030 * 2 * np.pi), -0.2, 0.3)
        lay(w, black, 0.6); lay(w * (1 - slats), soot, 0.9); high += 0.006 * slats * w - 0.002 * w
        for cx, cz in ((0.505, -1.72), (0.505, -0.90)):
            c = np.maximum(np.abs(x - cx) - 0.020, np.abs(z - cz) - 0.045)
            lay(inside(c) * top * nose, black, 0.55); high += 0.006 * smooth(-c, 0, 0.005) * top * nose
        gap(line(z + 1.70) * flank * nose * (y > 0.60)); gap(line(z + 0.655) * flank * (y > 0.5))
        # Nose: black surround, slotted grille, lamps.
        g = np.maximum(np.abs(x) - 0.500, np.abs(y - 0.795) - 0.115)
        w = inside(g) * (z < -1.84) * smooth(-nz, 0.0, 0.3)
        lay(w, black, 0.55)
        slot = np.minimum(np.abs(((x + 0.045) % 0.090) - 0.045) - 0.026, 1)
        slot = np.maximum(slot, np.abs(y - 0.795) - 0.082); slot = np.maximum(slot, x - 0.44)
        lay(w * inside(slot), (0.003, 0.003, 0.003), 0.9); high -= 0.010 * smooth(-slot, 0, 0.006) * w
        h = box(np.stack([x, y, np.zeros(k, np.float32)], 1), (0.640, 0.800, 0), (0.118, 0.052, 1), 0.012)
        w = (z < -1.72)
        lay(w * inside(h - 0.012), black, 0.5); lay(w * inside(h), (0.016, 0.017, 0.018), 0.05)
        for cx in (0.585, 0.655):
            e = np.maximum(np.abs(x - cx), np.abs(y - 0.806)) - 0.026
            lay(w * inside(e), (0.42, 0.43, 0.45), 0.12, 0.8); lay(w * inside(e + 0.007), (0.80, 0.82, 0.85), 0.06)
        lay(w * inside(np.maximum(np.abs(x - 0.640) - 0.108, np.abs(y - 0.758) - 0.0045)), (0.85, 0.87, 0.90), 0.15)
        lay(w * inside(np.maximum(np.abs(x - 0.730) - 0.016, np.abs(y - 0.806) - 0.026)), (0.60, 0.22, 0.02), 0.12)
        # Tub: lamps at the back, a tailgate with its catches, drain channels on the floor.
        t = box(np.stack([x, y, np.zeros(k, np.float32)], 1), (0.690, 0.780, 0), (0.040, 0.105, 1), 0.010)
        w = (z > 1.86) * smooth(nz, 0.4, 0.6)
        lay(w * inside(t - 0.008), black, 0.5); lay(w * inside(t), (0.30, 0.008, 0.006), 0.08)
        lay(w * inside(np.maximum(t + 0.006, np.abs(y - 0.735) - 0.022)), (0.60, 0.60, 0.58), 0.08)
        high += 0.001 * np.sin(y / 0.007 * np.pi) * w * inside(t)
        gap(line(x - 0.590) * w * (y > 0.57)); gap(line(y - 0.570) * w * (x < 0.59))
        c = np.maximum(np.abs(x - 0.48) - 0.045, np.abs(y - 0.925) - 0.016)
        lay(inside(c) * w, black, 0.5); high += 0.008 * smooth(-c, 0, 0.005) * w
        floor = (y < 0.60) * (z > -0.70) * smooth(ny, 0.7, 0.85)
        rib = smooth(np.cos(x / 0.055 * 2 * np.pi), -0.1, 0.35)
        lay(floor, (0.030, 0.030, 0.031), 0.85); high += 0.004 * rib * floor
        lay((y > 0.56) * (z > -0.68) * (z < 1.90) * (x < 0.77) * inside(0.012 - 0) * 0, black, 0.6)
        # Flares, wheel wells, underside.
        a = np.minimum(np.hypot(z - FRONT, y - AXLE_Y), np.hypot(z - REAR, y - AXLE_Y)) - ARCH
        lay(flank * inside(a - 0.050) * (x > 0.70), black, 0.72)
        for ang in np.deg2rad(np.arange(10, 180, 25)):
            for zc in (FRONT, REAR):
                e = np.hypot(z - zc - (ARCH + 0.026) * np.cos(ang), y - AXLE_Y - (ARCH + 0.026) * np.sin(ang)) - 0.0075
                w = inside(e) * flank * (x > 0.70); lay(w, (0.06, 0.06, 0.06), 0.45, 0.5); high += 0.003 * smooth(-e, 0, 0.004) * flank
        lay(np.clip((0.010 - a) / 0.004, 0, 1) * (x > 0.57) * (y < AXLE_Y + ARCH + 0.02), (0.008, 0.008, 0.008), 0.9)
        lay(smooth(-ny, 0.4, 0.7), (0.010, 0.010, 0.010), 0.9)
        # Dried mud along the bottom.
        mud = smooth(0.66 - y, 0, 0.16) * flank * 0.35
        color = color * (1 - mud[:, None]) + (np.where(tint[:, None] > 0.5, 0.75, np.array([0.10, 0.085, 0.065]))) * mud[:, None]
        rough += (0.85 - rough) * mud
        return dict(color=color, rough=rough, metal=metal, tint=tint, high=high)


# The tablet on the dashboard: its middle, right and up, width and height. kTablet in game/jeep.cpp.
TABLET = ((0.035, 1.0759, -0.5549), (1, 0, 0), (0, math.cos(0.18), -math.sin(0.18)), 0.244, 0.150)


def parts():
    """What is bolted to it, for from_kit."""
    from kit import Part, Look, rounded, PAINT, GUNMETAL, POLYMER, STEEL, RUBBER, CLOTH, WEBBING, LENS, GLASS
    TUBE = Look((0.022, 0.022, 0.023), PAINT, wear=0.1); DARK = Look((0.020, 0.020, 0.021), POLYMER); SOFT = Look((0.026, 0.026, 0.027), RUBBER); GREY = Look((0.060, 0.062, 0.064), POLYMER)
    METAL = Look((0.30, 0.29, 0.28), STEEL); FRAME = Look((0.030, 0.030, 0.031), PAINT); TAN = Look((0.235, 0.190, 0.125), WEBBING); MESH = Look((0.045, 0.043, 0.040), CLOTH); SCREEN = Look((0.006, 0.007, 0.008), GLASS)
    OLIVE = Look((0.085, 0.088, 0.055), PAINT); RED = Look((0.35, 0.02, 0.015), PAINT); LAMP = Look((0.75, 0.77, 0.80), LENS); CASE = Look((0.085, 0.088, 0.060), POLYMER); YELLOW = Look((0.50, 0.34, 0.03), PAINT)
    cage, dash, seats, cargo, under, display = (Part(n, ao=0.3) for n in ('Cage', 'Dash', 'Seats', 'Cargo', 'Under', 'Display'))
    p = cage

    def bent(pts, r=0.045, n=4):  # rounds the corners of a path
        q = [np.array(a, float) for a in pts]; out = [q[0]]
        for a, b, c in zip(q, q[1:], q[2:]):
            u, v = a - b, c - b; lu, lv = np.linalg.norm(u), np.linalg.norm(v); k = min(r, lu * 0.45, lv * 0.45)
            s, e = b + u / lu * k, b + v / lv * k
            out += [(1-t)**2 * s + 2*t*(1-t) * b + t*t * e for t in np.linspace(0, 1, n + 1)]
        return out + [q[-1]]
    R = 0.0240
    # The cage.
    hoop = lambda z0, z1, w0, w1, y0, y1: p.tube(bent([(-w0, y0, z0), (-w1, y1, z1), (w1, y1, z1), (w0, y0, z0)], 0.11, 5), R, TUBE, 12)
    hoop(-0.690, -0.555, 0.725, 0.630, 1.00, 1.745); hoop(0.640, 0.620, 0.765, 0.655, 0.95, 1.830); hoop(1.790, 1.620, 0.765, 0.655, 0.95, 1.800)
    def side_():
        p = cage
        p.tube(bent([(0.625, 1.738, -0.555), (0.640, 1.815, 0.20), (0.648, 1.822, 0.62)], 0.2, 4), R, TUBE, 12); p.rod((0.648, 1.822, 0.62), (0.648, 1.792, 1.62), R, TUBE, n=12)
        p.rod((0.700, 1.300, 0.632), (0.758, 1.000, 1.700), R * 0.8, TUBE, n=10); p.rod((0.655, 1.745, 0.65), (0.700, 1.300, 1.705), R * 0.8, TUBE, n=10)
        for z, x, y in ((-0.690, 0.727, 0.995), (0.640, 0.768, 0.985), (1.780, 0.768, 0.985)):
            p.box((x - 0.050, y - 0.008, z - 0.050), (x + 0.018, y + 0.006, z + 0.050), TUBE, 0.004)
            for dz in (-0.034, 0.034): p.bolt((x - 0.036, y + 0.006, z + dz), (0, 1, 0), 0.008, METAL)
        # Mirror.
        p.tube(bent([(0.690, 1.285, -0.640), (0.800, 1.300, -0.655), (0.870, 1.330, -0.655)], 0.04), 0.010, TUBE, 8)
        with p.at((0.935, 1.360, -0.665)):
            p.prism(rounded(-0.068, -0.100, 0.068, 0.100, 0.026, 4), -0.028, 0.010, DARK, 0.010); p.prism(rounded(-0.060, -0.092, 0.060, 0.092, 0.022, 4), 0.010, 0.0125, Look((0.70, 0.72, 0.74), STEEL), 0.0)
        # Slider along the sill, with brackets.
        p.tube(bent([(0.720, 0.475, -0.66), (0.845, 0.470, -0.60), (0.845, 0.470, 0.56), (0.720, 0.475, 0.62)], 0.05), 0.027, TUBE, 10)
        for z in (-0.35, 0.02, 0.38): p.box((0.60, 0.455, z - 0.020), (0.830, 0.485, z + 0.020), TUBE, 0.004)
        # A panel with pouches on the flank.
        p = cargo
        p.box((0.786, 0.615, -0.02), (0.794, 0.925, 0.585), DARK, 0.002)
        for z, w, h in ((0.095, 0.095, 0.20), (0.290, 0.085, 0.24), (0.475, 0.090, 0.17)):
            y0 = 0.640
            p.box((0.792, y0, z - w), (0.846, y0 + h, z + w), TAN, 0.014); p.box((0.794, y0 + h - 0.055, z - w - 0.003), (0.853, y0 + h + 0.010, z + w + 0.003), TAN, 0.010)
            for s in (-0.5, 0.5): p.box((0.850, y0 + h * 0.45, z + s * w - 0.011), (0.856, y0 + h - 0.04, z + s * w + 0.011), TAN.but(rgb=(0.15, 0.12, 0.08)), 0.002)
        # Aerial.
        p = cage
        p.rod((0.700, 0.985, 1.800), (0.700, 1.060, 1.800), 0.018, SOFT, n=12, bevel=0.004); p.rod((0.700, 1.06, 1.800), (0.690, 2.55, 1.880), 0.0045, DARK, r2=0.0018, n=6)
        # Suspension, seen behind the wheels.
        p = under
        for zc in (FRONT, REAR):
            p.rod((0.36, 0.46, zc - 0.16), (0.60, 0.37, zc), 0.020, FRAME, n=8); p.rod((0.36, 0.46, zc + 0.16), (0.60, 0.37, zc), 0.020, FRAME, n=8)
            p.rod((0.40, 0.68, zc + 0.03), (0.56, 0.40, zc + 0.03), 0.030, YELLOW.but(rgb=(0.30, 0.03, 0.02)), n=12); p.tube([(0.40 + 0.16*t + 0.046*np.cos(t*38), 0.68 - 0.28*t, zc + 0.03 + 0.046*np.sin(t*38)) for t in np.linspace(0, 1, 60)], 0.0075, METAL.but(rgb=(0.05, 0.05, 0.05)), 5)
    side_()
    for q in (cage, cargo, under): q.mirror = True
    side_()
    for q in (cage, cargo, under): q.mirror = False
    p = under
    for zc in (FRONT, REAR):
        p.ball((0, 0.40, zc), 0.105, FRAME, 14, (1.2, 1, 1)); p.rod((-0.58, 0.38, zc), (0.58, 0.38, zc), 0.024, FRAME, n=10)
    p.rod((0, 0.42, FRONT), (0, 0.42, REAR), 0.030, FRAME, n=10)
    for s in (-1, 1): p.box((s*0.36 - 0.035, 0.44, -1.85), (s*0.36 + 0.035, 0.545, 1.88), FRAME, 0.006)
    p.box((-0.40, 0.44, -0.60), (0.40, 0.475, 0.60), FRAME, 0.010)
    # A light bar on the front hoop.
    p = cage
    p.box((-0.42, 1.770, -0.580), (0.42, 1.822, -0.530), DARK, 0.008); p.box((-0.405, 1.778, -0.584), (0.405, 1.814, -0.578), LAMP, 0.0)
    for k in range(1, 12): p.box((-0.405 + k*0.0675 - 0.002, 1.777, -0.587), (-0.405 + k*0.0675 + 0.002, 1.815, -0.577), DARK, 0.0)
    for s in (-1, 1): p.box((s*0.36 - 0.012, 1.745, -0.570), (s*0.36 + 0.012, 1.775, -0.540), DARK, 0.002)
    # Dashboard.
    p = dash
    p.prism([(-0.700, 1.045), (-0.645, 1.078), (-0.615, 1.072), (-0.604, 1.050), (-0.604, 0.938), (-0.640, 0.870), (-0.700, 0.820)], -0.752, 0.752, DARK, 0.008, axis='x')
    p.prism([(-0.690, 1.060), (-0.655, 1.190), (-0.560, 1.198), (-0.556, 1.188), (-0.625, 1.176), (-0.612, 1.060)], -0.560, -0.200, DARK, 0.006, axis='x')   # the driver's display, high enough to be seen through the wheel
    p.box((-0.548, 1.066, -0.618), (-0.212, 1.174, -0.5985), SCREEN, 0.003)
    for x in (-0.66, 0.66):
        p.box((x - 0.055, 0.960, -0.606), (x + 0.055, 1.030, -0.600), GREY, 0.004)
        for k in range(5): p.box((x - 0.048, 0.967 + 0.0125*k, -0.602), (x + 0.048, 0.972 + 0.0125*k, -0.594), DARK, 0.001)
    with p.at((0.035, 1.075, -0.560), ((1, 0, 0), -0.18)):     # tablet
        p.prism(rounded(-0.135, -0.088, 0.135, 0.088, 0.014, 4), -0.016, 0.004, DARK, 0.004); R, t = p.stack[-1]; display.stack.append(p.stack[-1]); display.box((-0.122, -0.075, 0.0), (0.122, 0.075, 0.0052), SCREEN, 0, skip='-x +x -y +y -z')
        for s in (-1, 1): p.box((s*0.129 - 0.004, -0.05, -0.012), (s*0.129 + 0.010, 0.05, 0.007), SOFT, 0.003)
    p.rod((0.035, 1.02, -0.62), (0.035, 1.07, -0.57), 0.016, GREY, n=10)
    p.box((-0.110, 0.880, -0.655), (0.170, 0.985, -0.592), GREY, 0.006)                                                        # radios
    for k in range(2):
        y = 0.892 + 0.046*k; p.box((-0.100, y, -0.596), (0.160, y + 0.040, -0.586), DARK, 0.003); p.box((-0.088, y + 0.010, -0.588), (0.010, y + 0.032, -0.5845), SCREEN, 0.001)
        for x in (0.045, 0.085, 0.130): p.rod((x, y + 0.020, -0.590), (x, y + 0.020, -0.572), 0.0125, GREY, n=14, bevel=0.002)
    for k in range(7):
        x = 0.255 + 0.047*k; p.box((x - 0.016, 0.955, -0.606), (x + 0.016, 0.995, -0.600), GREY, 0.002); p.rod((x, 0.975, -0.602), (x, 0.981, -0.580), 0.0045, METAL, n=8); p.box((x - 0.012, 1.002, -0.606), (x + 0.012, 1.010, -0.6025), Look((0.45, 0.45, 0.43), PAINT), 0.0)
    p.tube(bent([(0.26, 1.085, -0.630), (0.26, 1.125, -0.600), (0.66, 1.125, -0.600), (0.66, 1.085, -0.630)], 0.03), 0.0115, SOFT, 10)   # something to hold on to
    with p.at((-0.38, 1.10, -0.43), ((1, 0, 0), -0.56)): p.rod((0, 0, -0.34), (0, 0, -0.045), 0.030, DARK, n=14); p.box((-0.05, -0.045, -0.24), (0.05, 0.045, -0.09), DARK, 0.012)
    # Tunnel, with a tray, and the fire extinguisher.
    p.box((-0.105, 0.555, -0.66), (0.105, 0.690, 0.500), DARK, 0.018); p.box((-0.080, 0.685, 0.06), (0.080, 0.820, 0.44), GREY, 0.016); p.box((-0.084, 0.812, 0.05), (0.084, 0.835, 0.45), SOFT, 0.008)
    p.prism(rounded(-0.055, -0.20, 0.055, -0.01, 0.015, 3), 0.688, 0.697, GREY, 0.003, axis='y')
    p.rod((0.70, 0.60, 0.56), (0.70, 0.88, 0.56), 0.040, RED, n=16, bevel=0.014); p.rod((0.70, 0.88, 0.56), (0.70, 0.925, 0.56), 0.014, METAL, n=8); p.box((0.685, 0.915, 0.53), (0.715, 0.935, 0.60), DARK, 0.004)
    # Seats: a tube frame with padded shells, harness straps.
    p = seats
    for cx, cy, cz in ((-0.38, 0.84, 0.24), (0.38, 0.84, 0.24), (-0.38, 0.92, 1.10), (0.38, 0.92, 1.10)):
        with p.at((cx, cy, cz)):
            base = 0.565 - cy
            p.box((-0.225, -0.085, -0.255), (0.225, -0.030, 0.215), SOFT, 0.020); p.box((-0.200, -0.045, -0.250), (0.200, -0.006, 0.200), MESH, 0.018)
            for s in (-1, 1):
                p.box((s*0.215 - 0.026, -0.070, -0.240), (s*0.215 + 0.026, 0.020, 0.190), SOFT, 0.020)
                p.tube(bent([(s*0.17, base, -0.20), (s*0.17, -0.10, -0.20), (s*0.17, -0.10, 0.19), (s*0.17, base, 0.19)], 0.03), 0.0125, TUBE, 8)
            with p.at((0, -0.02, 0.215), ((1, 0, 0), 0.20)):
                p.box((-0.215, 0.0, 0.000), (0.215, 0.520, 0.050), SOFT, 0.030); p.box((-0.175, 0.03, -0.012), (0.175, 0.500, 0.030), MESH, 0.016)
                for s in (-1, 1): p.box((s*0.205 - 0.028, 0.06, -0.045), (s*0.205 + 0.028, 0.42, 0.040), SOFT, 0.022)
                p.box((-0.110, 0.540, -0.010), (0.110, 0.660, 0.050), MESH, 0.024)
                for s in (-1, 1):
                    p.rod((s*0.06, 0.50, 0.025), (s*0.06, 0.57, 0.025), 0.008, METAL, n=8)
                    p.box((s*0.085 - 0.022, 0.10, -0.022), (s*0.085 + 0.022, 0.515, -0.014), Look((0.050, 0.050, 0.048), WEBBING), 0.002)
                p.box((-0.032, 0.085, -0.030), (0.032, 0.150, -0.012), METAL.but(rgb=(0.10, 0.10, 0.10)), 0.006)
    # What they carry behind the back seats.
    p = cargo
    for x, y, z, w, h, l, c in ((-0.33, 0.56, 1.60, 0.19, 0.22, 0.16, CASE), (0.05, 0.56, 1.63, 0.16, 0.17, 0.15, Look((0.060, 0.068, 0.040), PAINT)), (0.05, 0.735, 1.63, 0.155, 0.15, 0.145, Look((0.060, 0.068, 0.040), PAINT)), (0.42, 0.56, 1.62, 0.17, 0.26, 0.16, TAN)):
        p.box((x - w, y, z - l), (x + w, y + h, z + l), c, 0.016)
        p.box((x - w - 0.004, y + h*0.62, z - l - 0.004), (x + w + 0.004, y + h*0.70, z + l + 0.004), c, 0.002); p.box((x - 0.030, y + h*0.52, z + l - 0.002), (x + 0.030, y + h*0.80, z + l + 0.012), DARK, 0.003)
    p.rod((-0.45, 0.895, 1.64), (0.45, 0.935, 1.62), 0.085, TAN, n=18, bevel=0.02)

    f = Part('FrontBumper', ao=0.3)
    f.prism([(-0.800, -1.890), (-0.735, -2.010), (-0.400, -2.050), (0.400, -2.050), (0.735, -2.010), (0.800, -1.890), (0.620, -1.890), (0.560, -1.930), (-0.560, -1.930), (-0.620, -1.890)], 0.470, 0.625, TUBE, 0.014, axis='y')
    f.box((-0.255, 0.505, -2.058), (0.255, 0.600, -2.030), DARK, 0.004); f.box((-0.130, 0.520, -2.072), (0.130, 0.585, -2.050), METAL, 0.010); f.box((-0.095, 0.542, -2.075), (0.095, 0.564, -2.060), Look((0.004, 0.004, 0.004), POLYMER), 0.003)
    f.rod((-0.20, 0.690, -1.985), (0.20, 0.690, -1.985), 0.050, METAL.but(rgb=(0.10, 0.09, 0.08)), n=18); f.box((-0.255, 0.620, -2.045), (-0.195, 0.755, -1.915), DARK, 0.012); f.box((0.195, 0.620, -2.045), (0.255, 0.755, -1.915), DARK, 0.012)
    f.tube(bent([(0.050, 0.560, -2.062), (0.050, 0.540, -2.095), (0.030, 0.500, -2.100), (0.000, 0.490, -2.085)], 0.02), 0.009, RED, 8)
    def hooks():
        f.box((0.520, 0.500, -2.110), (0.550, 0.565, -2.010), TUBE, 0.006)
        a = np.linspace(-2.2, 2.2, 13); f.tube([(0.535 + 0.040*np.sin(t), 0.500 - 0.020*(1 + np.cos(t)) + 0.02, -2.085 - 0.018*np.cos(t)) for t in a], 0.0105, RED, 8)
        with f.at((0.655, 0.545, -2.025), ((0, 1, 0), 0.22)): f.rod((0, 0, 0.02), (0, 0, -0.018), 0.046, DARK, n=20, bevel=0.005); f.rod((0, 0, -0.016), (0, 0, -0.021), 0.037, LAMP, n=20)
        f.tube(bent([(0.455, 0.620, -1.990), (0.445, 0.860, -1.995), (0.0, 0.860, -1.995)], 0.09, 6), 0.022, TUBE, 10)
    f.both_sides(hooks)
    f.plate([(-0.46, 0.470, -2.030), (-0.40, 0.440, -1.700), (0.40, 0.440, -1.700), (0.46, 0.470, -2.030)], 0.006, Look((0.10, 0.10, 0.10), STEEL))

    b = Part('RearBumper', ao=0.3)
    b.prism([(-0.780, 1.915), (-0.735, 2.015), (0.735, 2.015), (0.780, 1.915)], 0.475, 0.595, TUBE, 0.012, axis='y')
    b.box((-0.045, 0.440, 1.980), (0.045, 0.530, 2.070), TUBE, 0.006); b.box((-0.030, 0.455, 2.055), (0.030, 0.515, 2.073), Look((0.004, 0.004, 0.004), POLYMER), 0.0)
    for s in (-1, 1): b.box((s*0.50 - 0.016, 0.495, 2.005), (s*0.50 + 0.016, 0.570, 2.085), RED, 0.008)
    b.rod((0.300, 0.980, 1.910), (0.300, 0.980, 2.010), 0.060, TUBE, n=16, bevel=0.004); b.rod((0.300, 0.620, 1.935), (0.300, 0.980, 1.960), 0.024, TUBE, n=10); b.box((0.240, 0.590, 1.915), (0.360, 0.650, 1.960), TUBE, 0.006)
    return [cage, dash, display, seats, cargo, under, f, b]


def steering_wheel():
    """Faces the driver along +Z; turns about its middle. Its rim is Jeep::kWheelRadius."""
    from kit import Part, Look, POLYMER, RUBBER, STEEL, PAINT
    p = Part('SteeringWheel', ao=0.1); RIM = Look((0.024, 0.024, 0.025), RUBBER); DARK = Look((0.018, 0.018, 0.019), POLYMER); GREY = Look((0.10, 0.10, 0.105), STEEL); MARK = Look((0.50, 0.30, 0.03), PAINT)
    n = 40; a = np.arange(n) * 2 * np.pi / n
    thick = 0.0135 + 0.0020 * np.exp(-((a - 2.5) / 0.25) ** 2) + 0.0020 * np.exp(-((a - 0.64) / 0.25) ** 2)
    p.tube([(0.190 * np.cos(t), 0.190 * np.sin(t), 0) for t in a], thick, RIM, 12, closed=True)
    t = np.linspace(1.50, 1.64, 4); p.tube([(0.190 * np.cos(u), 0.190 * np.sin(u), 0) for u in t], 0.0146, MARK, 12)
    p.prism([(0.062 * np.cos(u) * 1.15, 0.055 * np.sin(u) - 0.004) for u in np.linspace(0, 2 * np.pi, 20)[:-1]], -0.034, 0.014, DARK, 0.010)
    for s in (-1, 1):
        p.prism([(s*0.050, 0.020), (s*0.182, 0.016), (s*0.182, -0.020), (s*0.050, -0.030)][::s], -0.012, 0.002, DARK, 0.004)
        p.prism([(s*0.078, 0.012), (s*0.128, 0.011), (s*0.128, -0.014), (s*0.078, -0.018)][::s], 0.002, 0.006, GREY, 0.002)
    p.prism([(-0.024, -0.040), (0.024, -0.040), (0.032, -0.182), (-0.032, -0.182)][::-1], -0.012, 0.000, DARK, 0.004)
    return p


def shifter():
    """The gear lever, standing on its foot."""
    from kit import Part, Look, POLYMER, RUBBER, STEEL
    p = Part('Shifter', ao=0.05)
    p.rod((0, 0, 0), (0, 0.20, 0), 0.0085, Look((0.25, 0.25, 0.25), STEEL), n=10); p.lathe([(0.036, 0.0), (0.030, 0.018), (0.020, 0.045), (0.010, 0.060)], Look((0.02, 0.02, 0.021), RUBBER), 16, axis='y')
    p.lathe([(0, 0.185), (0.014, 0.188), (0.024, 0.205), (0.0255, 0.225), (0.020, 0.243), (0.009, 0.250), (0, 0.251)], Look((0.018, 0.018, 0.019), POLYMER), 18, axis='y')
    return p
