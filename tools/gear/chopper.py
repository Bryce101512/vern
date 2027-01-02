"""The light helicopter: a small scout with open doors, of the kind special forces still fly.
Cabin, engine housing and boom are one flowing shape (solid.py); seats, instruments, skids and rotor are made of tools/models/kit.py pieces.
Measurements belong to physics/heli_spec.h, game/seats.cpp and game/helicopter.cpp."""
import os, sys
import numpy as np

from cars import table
from solid import along, ball, both, box, curve, either, outline, rod, smooth, without

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models'))
SHELL = 0.040


def boom_y(z): return 1.60 + 0.24 * np.clip((z - 1.6) / 2.4, 0, 1)
def boom_r(z): return 0.255 - 0.140 * np.clip((z - 1.6) / 3.8, 0, 1)


class Chopper:
    lo, hi = (0.0, 0.40, -2.18), (0.92, 2.52, 6.02)
    side = [(-2.125, 0.86), (-2.085, 1.02), (-1.93, 1.30), (-1.66, 1.61), (-1.30, 1.855), (-0.90, 1.985), (-0.40, 2.030), (0.30, 2.030), (1.00, 2.000), (1.45, 1.930), (1.95, 1.820), (2.45, 1.740), (2.50, 1.60),
            (2.40, 1.46), (2.00, 1.17), (1.62, 0.88), (1.25, 0.66), (0.90, 0.535), (0.40, 0.475), (-0.60, 0.460), (-1.20, 0.492), (-1.66, 0.580), (-1.98, 0.705)]
    plan = [(-1, -2.125), (0, -2.125), (0.26, -2.095), (0.49, -1.97), (0.665, -1.72), (0.785, -1.35), (0.850, -0.90), (0.868, -0.40), (0.868, 0.40), (0.835, 0.92), (0.710, 1.42), (0.47, 1.95), (0.27, 2.38), (0.20, 2.50), (0, 2.52), (-1, 2.52)]
    housing = [(-0.72, 1.90), (-0.60, 2.060), (-0.36, 2.205), (0.00, 2.320), (0.40, 2.385), (0.85, 2.385), (1.30, 2.300), (1.80, 2.110), (2.35, 1.860), (2.40, 1.70), (-0.60, 1.80)]
    fin = [(5.28, 1.80), (5.64, 2.450), (5.68, 2.475), (5.93, 2.475), (5.94, 2.440), (5.87, 1.86), (5.95, 1.360), (5.93, 1.335), (5.74, 1.335), (5.70, 1.360), (5.42, 1.74)]
    plane = [(4.63, -0.1), (4.665, 0.700), (4.70, 0.735), (4.95, 0.735), (4.975, 0.710), (4.985, -0.1)]
    tip = [(4.690, 1.800), (4.900, 2.075), (4.925, 2.085), (5.060, 2.085), (5.075, 2.070), (5.030, 1.840), (5.055, 1.700), (5.040, 1.685), (4.930, 1.685), (4.910, 1.692)]
    belt = (1.0,)

    def __init__(self):
        self.side_line, self.plan_line = curve(self.side, 6, True), curve(self.plan, 6, True, corners=(0, 1, 14, 15))
        self.housing_line = curve(self.housing, 6, True, corners=(0, 9, 10))
        self.fin_line, self.plane_line = curve(self.fin, 3, True, corners=range(11)), curve(self.plane, 3, True, corners=range(6))
        self.tip_line = curve(self.tip, 3, True, corners=range(10))

    def egg(self, x, y, z):
        # Fullest at hip height, drawn in above and below.
        tuck = 0.085 * smooth(0.95 - y, 0, 0.48) ** 1.6 + 0.235 * smooth(y, 1.12, 2.06) ** 1.9
        long_ = outline(z, y + 0.055 * (x / 0.8) ** 2 * smooth(y, 1.3, 1.9) - 0.060 * (x / 0.8) ** 2 * smooth(0.9 - y, 0, 0.4), self.side_line)
        return both(long_, outline(x + tuck, z, self.plan_line), 0.10 + 0.10 * smooth(-z, 0.9, 1.9))

    # Openings: distances in front or side view, negative where there is a hole.
    def post(self, y): return -1.185 + 0.40 * (y - 1.0)
    def screen(self, x, y, z):
        d = np.maximum(np.maximum(0.024 - x, 1.005 - y + 0.06 * (x / 0.7) ** 2), np.maximum(z - self.post(y) + 0.045, z + 0.975))
        return d
    def chin(self, x, y, z): return both(both(0.565 - y, y - 0.905, 0.04), both(0.135 - x, z + 1.40, 0.04), 0.05)
    def door(self, x, y, z):
        front = both(both(self.post(y) + 0.035 - z, z - 0.035, 0.05), both(0.610 - y, y - 1.845, 0.06), 0.06)
        back = both(both(0.165 - z, z - 0.985, 0.05), both(0.610 - y, y - 1.845, 0.06), 0.08)
        return np.maximum(np.minimum(front, back), 0.45 - x)

    def __call__(self, p):
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        e = self.egg(x, y, z)
        room = both(both(e + SHELL, both(0.565 - y, y - 1.925, 0.02), 0.03), z - 1.030, 0.03)
        front = z < 1.2
        d = np.where(front, without(e, room, 0.012), e)
        holes = np.minimum(np.minimum(self.screen(x, y, z), self.chin(x, y, z)), self.door(x, y, z))
        d = without(d, holes, 0.012)
        # Engine housing.
        half = 0.455 * (1 - 0.50 * smooth(z, 1.0, 2.3)) * (1 - 0.35 * smooth(-z, 0.0, 0.7))
        h = both(outline(z, y + 0.10 * (x / 0.45) ** 2, self.housing_line), x - half + 0.10 * smooth(y, 2.05, 2.40), 0.075)
        h = without(h, box(np.stack([x, y, z], 1), (0, 2.165, -0.58), (0.245, 0.070, 0.16), 0.030), 0.010)        # its mouth
        d = either(d, np.where(y > 1.93, h, np.maximum(h, 0.05)), 0.030)
        d = either(d, both(np.hypot(x, z - 0.10) - 0.085, np.abs(y - 2.36) - 0.09, 0.012), 0.030)
        # Boom.
        t = np.hypot(x, y - boom_y(z)) - boom_r(z)
        t = both(both(t, 1.5 - z, 0.01), z - 5.78, 0.05)
        d = either(d, t, 0.090)
        f = both(outline(z, y, self.fin_line), x - 0.030 + 0.012 * np.clip((z - 5.6) / 0.35, -1, 1) ** 2, 0.014)
        d = either(d, f, 0.030)
        w = both(outline(z, x, self.plane_line), np.abs(y - 1.862) - 0.022 + 0.010 * np.clip((z - 4.8) / 0.2, -1, 1) ** 2, 0.011)
        tip = both(outline(z, y, self.tip_line), np.abs(x - 0.735) - 0.011, 0.009)
        d = either(d, either(w, tip, 0.006), 0.018)
        # Exhaust under the boom.
        q = np.stack([x, y - 1.235 - (z - 2.0) * 0.20, z], 1)
        pipe = np.hypot(x, q[:, 1])
        d = either(d, np.maximum(pipe - 0.135, np.abs(z - 1.95) - 0.17), 0.030)
        d = without(d, np.maximum(pipe - 0.112, 1.90 - z), 0.004)
        return d

    def regions(self, p):
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        far = np.full(len(p), 1.0, np.float32)
        lamp = np.maximum(np.hypot(x, z + 1.70) - 0.070, y - 0.62)
        back = np.maximum(np.abs(y - 2.44) - 0.022, 5.90 - z)
        return np.stack([far, far, far, lamp, back], 1)

    def paint(self, p, n, fine=0.003):
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        nx, ny, nz = np.abs(n[:, 0]), n[:, 1], n[:, 2]
        k = len(p)
        color, tint, metal, high = np.full((k, 3), 1.0, np.float32), np.ones(k, np.float32), np.zeros(k, np.float32), np.zeros(k, np.float32)
        rough = np.full(k, 0.50, np.float32)
        inside = lambda d: np.clip(0.5 - d / fine, 0, 1)

        def lay(w, c, r, m=0.0):
            nonlocal color, rough, metal, tint
            w = np.asarray(w, np.float32)
            color = color * (1 - w[:, None]) + np.asarray(c, np.float32) * w[:, None]
            rough, metal, tint = rough + (r - rough) * w, metal + (m - metal) * w, tint * (1 - w)
        black, soot = (0.018, 0.018, 0.019), (0.004, 0.004, 0.004)
        e = self.egg(x, y, z)
        within = (e < -SHELL * 0.45) & (z < 1.06) & (y < 1.96) & (y > 0.55)
        skin = ~within
        line = lambda d, w=0.0013: np.clip(1.3 - np.abs(d) / (0.6 * fine + w), 0, 1)

        def gap(w):
            nonlocal high, color
            w = w * skin
            color = color * (1 - 0.72 * w)[:, None]; high = high - 0.0025 * w

        def rivets(a, d, w, step=0.045, r=0.0042):  # a: along the row, d: away from it
            nonlocal high, color
            e_ = np.hypot((a / step) % 1 - 0.5, d / step) * step - r
            w = w * skin
            high = high + 0.0011 * smooth(-e_, 0, r * 0.7) * w; color = color * (1 - 0.14 * np.clip(0.5 - (np.abs(e_) - 0.0008) / fine, 0, 1) * w)[:, None]
        # Boom: rings and rows of rivets.
        angle = np.arctan2(y - boom_y(z), x)
        on = (z > 2.45) & (z < 5.40) & (np.hypot(x, y - boom_y(z)) < boom_r(z) + 0.02)
        for at in np.arange(2.62, 5.4, 0.56):
            gap(line(z - at) * on)
            for s in (-0.022, 0.022): rivets(angle * 0.19, z - at - s, on & (np.abs(z - at - s) < 0.01))
        for a in (-1.15, 0.0, 1.15): rivets(z, (angle - a) * 0.19, on & (np.abs(angle - a) * 0.19 < 0.01))
        # Cabin: frames round the openings, panels behind and underneath.
        for hole in (self.door(x, y, z), self.screen(x, y, z), self.chin(x, y, z)):
            w = (hole < 0.040) & (hole > 0.0) & (z < 1.06)
            lay(w * skin * inside(hole - 0.016), black, 0.55)
            rivets(y * 1.0 + z * 0.8, hole - 0.027, w & (np.abs(hole - 0.027) < 0.009))
        flank = smooth(nx, 0.35, 0.5) * (z < 2.3)
        gap(line(z - 1.055) * (y < 2.0) * (y > 0.5)); gap(line(z - 1.62) * flank * (y > 1.0)); gap(line(y - 1.42 - 0.02 * z) * flank * (z > 1.055) * (z < 2.3)); gap(line(y - 0.600) * flank * (z > -1.3) * (z < 1.055))
        for zz in (1.078, 1.597, 1.643): rivets(y, z - zz, flank * (np.abs(z - zz) < 0.01) * (y < 1.95))
        hatch = np.maximum(np.abs(z - 1.33) - 0.19, np.abs(y - 1.66) - 0.13)
        gap(line(hatch) * flank); rivets(y + z, hatch + 0.020, flank * (np.abs(hatch + 0.020) < 0.009))
        for zz in (1.20, 1.46): w = np.maximum(np.abs(z - zz) - 0.022, np.abs(y - 1.555) - 0.011); lay(inside(w) * flank, black, 0.4); high += 0.004 * smooth(-w, 0, 0.004) * flank
        # Engine housing: doors, grilles, soot behind the exhaust.
        house = (y > 2.02) & (z < 2.2) & (z > -0.66)
        gap(line(y - 2.075) * house * (z > -0.35) * (z < 1.6) * flank); gap(line(z - 0.28) * house); gap(line(z - 1.05) * house)
        for zz in (0.255, 0.305, 1.025, 1.075): rivets(x + y, z - zz, house & (np.abs(z - zz) < 0.01))
        g = np.maximum(np.abs(z - 0.67) - 0.22, np.abs(y - 2.195) - 0.060)
        w = inside(g) * house * smooth(nx, 0.4, 0.6)
        mesh_ = smooth(np.abs(np.sin(z / 0.016 * np.pi)) * np.abs(np.sin(y / 0.016 * np.pi)), 0.12, 0.35)
        lay(w, black, 0.6); lay(w * mesh_, soot, 0.95)
        mouth = (z < -0.40) & (y > 2.06) & (x < 0.26) & (nz > -0.5) & (y < 2.26)
        lay(mouth * 0.9, soot, 0.9)
        pipe = np.hypot(x, y - 1.235 - (z - 2.0) * 0.20)
        w = smooth(0.150 - pipe, 0, 0.010) * (z > 1.80) * (z < 2.3)
        lay(w, (0.085, 0.072, 0.060), 0.45, 0.7); lay(smooth(0.118 - pipe, 0, 0.006) * (z > 1.85) * (z < 2.3), soot, 0.95)
        smoke = smooth(0.34 - np.abs(y - 1.50), 0, 0.3) * smooth(z, 2.10, 2.35) * (1 - smooth(z, 2.5, 3.6)) * (ny < 0.2) * 0.55
        color = color * (1 - smoke)[:, None]; rough += (0.8 - rough) * smoke
        # Fin and tailplane: warning stripes at the tips, light at the top.
        lay(((z > 5.3) & (y > 2.36) & (y < 2.42)) * 1.0, (0.42, 0.27, 0.02), 0.5); lay(((z > 5.3) & (y < 1.42)) * 1.0, (0.42, 0.27, 0.02), 0.5)
        lay(((z > 5.895) & (np.abs(y - 2.44) < 0.022)) * 1.0, (0.40, 0.010, 0.008), 0.1)
        gap(line(z - 5.72 - 0.06 * (y - 1.9)) * (z > 5.3) * (np.abs(y - 1.9) > 0.16) * (np.abs(y - 1.9) < 0.42))
        # Landing light under the nose.
        d = np.hypot(x, z + 1.70)
        under = (y < 0.66) & (ny < -0.2) & skin
        lay(under * inside(d - 0.082), black, 0.5); lay(under * inside(d - 0.070), (0.70, 0.72, 0.75), 0.08)
        # Inside: dark lining, a ribbed floor.
        lay(within * 1.0, (0.066, 0.068, 0.070), 0.72)
        floor = within & (ny > 0.7) & (y < 0.62)
        lay(floor * 1.0, (0.042, 0.042, 0.043), 0.85)
        stud = np.hypot((x / 0.040) % 1 - 0.5, (z / 0.040) % 1 - 0.5) * 0.040 - 0.008
        high += 0.0015 * smooth(-stud, 0, 0.004) * floor
        wall = within & ~floor & (z > 0.99) & (n[:, 2] < -0.7)
        quilt = np.minimum(np.abs((y / 0.16) % 1 - 0.5), np.abs(((x + z) / 0.16) % 1 - 0.5)) * 0.16
        high += 0.004 * smooth(quilt, 0, 0.030) * wall
        return dict(color=color, rough=rough, metal=metal, tint=tint, high=high)


class Panes(Chopper):
    """Its windows: the same skin without the holes, a thin sheet."""
    def __call__(self, p):
        p = np.asarray(p, np.float32)
        return self.egg(np.abs(p[:, 0]), p[:, 1], p[:, 2]) + 0.006

    def regions(self, p):
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        return np.minimum(self.screen(x, y, z), self.chin(x, y, z))[:, None] - 0.008


def parts():
    """What is fitted to it, for from_kit."""
    from kit import Part, Look, rounded, PAINT, GUNMETAL, POLYMER, STEEL, RUBBER, CLOTH, WEBBING, LENS, GLASS
    DARK = Look((0.018, 0.018, 0.019), POLYMER); SOFT = Look((0.036, 0.036, 0.037), RUBBER); GREY = Look((0.055, 0.057, 0.060), POLYMER); TUBE = Look((0.026, 0.027, 0.028), PAINT)
    METAL = Look((0.30, 0.29, 0.28), STEEL); MESH = Look((0.062, 0.061, 0.058), CLOTH); STRAP = Look((0.105, 0.098, 0.080), WEBBING); SCREEN = Look((0.006, 0.007, 0.008), GLASS); PALE = Look((0.42, 0.42, 0.40), PAINT)
    skids, panel, seats, guns, display = (Part(n, ao=0.3) for n in ('Skids', 'Panel', 'HeliSeats', 'Mounts', 'Display'))

    def bent(pts, r=0.045, n=4):
        q = [np.array(a, float) for a in pts]; out = [q[0]]
        for a, b, c in zip(q, q[1:], q[2:]):
            u, v = a - b, c - b; lu, lv = np.linalg.norm(u), np.linalg.norm(v); k = min(r, lu * 0.45, lv * 0.45)
            s, e = b + u / lu * k, b + v / lv * k
            out += [(1-t)**2 * s + 2*t*(1-t) * b + t*t * e for t in np.linspace(0, 1, n + 1)]
        return out + [q[-1]]

    def half():
        p = skids
        p.tube(bent([(0.95, 0.290, -1.80), (0.95, 0.115, -1.62), (0.95, 0.055, -1.30), (0.95, 0.055, 1.46)], 0.16, 5), 0.036, TUBE, 12)
        p.box((0.925, 0.014, -1.20), (0.975, 0.030, 1.40), METAL.but(rgb=(0.10, 0.10, 0.10)), 0.003)
        for z in (-0.66, 0.68):   # legs in a streamlined sleeve
            p.tube(bent([(0.30, 0.52, z * 0.92), (0.60, 0.46, z * 0.95), (0.90, 0.115, z), (0.95, 0.060, z)], 0.10, 5), 0.028, TUBE, 10)
            a, b = np.array([0.60, 0.455, z * 0.95]), np.array([0.895, 0.120, z])
            p.plate([a + [0.0, 0, -0.055], b + [0.0, 0, -0.050], b + [0, 0, 0.085], a + [0, 0, 0.090]], 0.030, TUBE, bevel=0.012)
            p.box((0.905, 0.030, z - 0.045), (0.995, 0.098, z + 0.045), TUBE, 0.014)
        p.tube([(0.765, 0.31, -0.68), (0.800, 0.305, -0.66), (0.800, 0.305, -0.10), (0.700, 0.40, -0.08)], 0.014, TUBE, 8); p.box((0.700, 0.302, -0.60), (0.880, 0.318, -0.16), TUBE, 0.005)   # step
        for k in range(8): p.box((0.705, 0.317, -0.585 + k*0.055), (0.875, 0.323, -0.565 + k*0.055), SOFT, 0.001)
        # Guns: an arm from the belly, ammunition and its chute.
        p = guns
        p.prism([(-1.34, 0.510), (-1.02, 0.505), (-1.02, 0.475), (-1.34, 0.480)], 0.10, 0.700, TUBE, 0.008, axis='x')
        p.box((0.600, 0.490, -1.26), (0.720, 0.545, -1.10), DARK, 0.008); p.rod((0.66, 0.48, -1.18), (0.66, 0.63, -1.18), 0.030, METAL.but(rgb=(0.10, 0.10, 0.10)), n=14, bevel=0.003)
        feed = bent([(0.44, 0.500, -0.90), (0.56, 0.452, -0.93), (0.655, 0.470, -0.99), (0.655, 0.560, -1.05)], 0.06, 5)
        for a, b in zip(feed, feed[1:]): p.tube([a, b], [0.028, 0.028], METAL.but(rgb=(0.14, 0.13, 0.11)), 8)
        for k in range(9):
            q = feed[1 + k]; p.ball(q, 0.0315, METAL.but(rgb=(0.20, 0.17, 0.10)), 8)
        # Seats.
        p = seats
        for cy, cz in ((0.84, -0.42), (0.88, 0.66)):
            with p.at((0.42, cy, cz)):
                base = 0.565 - cy
                p.box((-0.225, -0.075, -0.240), (0.225, -0.028, 0.205), SOFT, 0.020); p.box((-0.198, -0.045, -0.235), (0.198, -0.004, 0.190), MESH, 0.020)
                for s in (-1, 1): p.tube(bent([(s*0.18, base, -0.24), (s*0.18, -0.085, -0.20), (s*0.18, -0.085, 0.19), (s*0.18, base, 0.25)], 0.03), 0.0125, TUBE, 8)
                with p.at((0, -0.02, 0.205), ((1, 0, 0), 0.13)):
                    p.box((-0.215, 0.0, 0.000), (0.215, 0.560, 0.045), SOFT, 0.030); p.box((-0.180, 0.03, -0.014), (0.180, 0.540, 0.028), MESH, 0.018)
                    for s in (-1, 1): p.box((s*0.205 - 0.024, 0.06, -0.040), (s*0.205 + 0.024, 0.42, 0.036), SOFT, 0.018)
                    p.box((-0.105, 0.575, -0.010), (0.105, 0.690, 0.045), MESH, 0.022)
                    for s in (-1, 1):
                        p.rod((s*0.055, 0.54, 0.022), (s*0.055, 0.60, 0.022), 0.007, METAL, n=8); p.box((s*0.080 - 0.022, 0.08, -0.022), (s*0.080 + 0.022, 0.555, -0.015), STRAP, 0.002)
                    p.rod((0, 0.11, -0.020), (0, 0.11, -0.034), 0.036, METAL.but(rgb=(0.12, 0.12, 0.12)), n=16, bevel=0.003)
    half()
    for q in (skids, seats, guns): q.mirror = True
    half()
    for q in (skids, seats, guns): q.mirror = False
    p = guns
    # Camera ball under the nose.
    p.rod((0, 0.60, -1.42), (0, 0.475, -1.42), 0.060, DARK, n=18, bevel=0.006); p.ball((0, 0.420, -1.42), 0.098, DARK, 20); p.rod((0, 0.425, -1.47), (0, 0.425, -1.522), 0.046, GREY, n=20, bevel=0.003); p.rod((0, 0.425, -1.515), (0, 0.425, -1.5235), 0.038, Look((0.05, 0.02, 0.08), LENS), n=20)
    p.rod((0.052, 0.400, -1.47), (0.052, 0.400, -1.505), 0.018, Look((0.02, 0.05, 0.05), LENS), n=14)
    # Instruments: a pillar between the pilots with a hooded panel. Its glass is where game/helicopter.cpp writes.
    p = panel
    p.prism([(-1.46, 0.565), (-1.30, 0.565), (-1.272, 0.980), (-1.300, 1.000), (-1.440, 1.000)], 0.045, 0.275, DARK, 0.014, axis='x')
    p.prism([(-1.420, 0.970), (-1.290, 0.970), (-1.284, 0.985), (-1.284, 1.215), (-1.225, 1.245), (-1.225, 1.258), (-1.330, 1.262), (-1.400, 1.200)], -0.500, 0.515, DARK, 0.010, axis='x')
    p.box((-0.480, 0.995, -1.287), (0.485, 1.212, -1.2790), GREY, 0.003)
    p.box((-0.135, 1.008, -1.281), (0.460, 1.202, -1.2755), SCREEN, 0.002)
    display.box((-0.455, 1.008, -1.281), (-0.175, 1.202, -1.2755), SCREEN, 0, skip='-x +x -y +y -z')      # a map for whoever sits on the left
    for k in range(14): p.box((-0.440 + k*0.066 - 0.012, 0.984, -1.282), (-0.440 + k*0.066 + 0.012, 0.996, -1.270), DARK.but(rgb=(0.05, 0.05, 0.05)), 0.002)
    for r in range(3):
        y = 0.890 - r*0.085; z = -1.279 - 0.0068*(0.980 - y) / 0.1
        p.box((0.060, y - 0.036, z - 0.01), (0.260, y + 0.036, z + 0.006), GREY, 0.003); p.box((0.072, y - 0.008, z + 0.004), (0.170, y + 0.026, z + 0.0085), SCREEN, 0.001)
        for x in (0.195, 0.235): p.rod((x, y + 0.010, z), (x, y + 0.010, z + 0.022), 0.0125, DARK, n=14, bevel=0.002)
        for x in (0.085, 0.110, 0.135, 0.160): p.box((x - 0.009, y - 0.028, z), (x + 0.009, y - 0.016, z + 0.010), PALE, 0.002)
    p.tube(bent([(0.16, 1.255, -1.34), (0.16, 1.285, -1.34), (0.16, 1.300, -1.34)], 0.01), 0.018, DARK, 10); p.ball((0.16, 1.318, -1.34), 0.030, DARK, 14)      # compass
    for x in (0.29, 0.55, -0.29, -0.55):   # pedals
        p.rod((x, 0.575, -1.42), (x, 0.655, -1.335), 0.009, METAL, n=8); p.box((x - 0.050, 0.640, -1.345), (x + 0.050, 0.700, -1.325), METAL.but(rgb=(0.10, 0.10, 0.10)), 0.005)
    # Overhead switches, and a beam across the cabin's front edge.
    p.box((-0.13, 1.850, -0.92), (0.13, 1.935, -0.36), DARK, 0.018)
    for i in range(6):
        for j in range(4): p.rod((-0.085 + j*0.057, 1.852, -0.84 + i*0.080), (-0.085 + j*0.057, 1.828, -0.83 + i*0.080), 0.0045, METAL, n=6); p.box((-0.085 + j*0.057 - 0.016, 1.8465, -0.862 + i*0.080), (-0.085 + j*0.057 + 0.016, 1.851, -0.818 + i*0.080), GREY, 0.001)
    p.tube([(-0.64, 1.905, -0.93), (-0.3, 1.935, -0.965), (0.3, 1.935, -0.965), (0.64, 1.905, -0.93)], 0.020, TUBE, 10)
    for s in (-1, 1):
        p.tube([(s*0.70, 1.86, 0.10), (s*0.775, 1.60, 0.10), (s*0.820, 1.20, 0.10), (s*0.815, 0.62, 0.10)], 0.024, TUBE, 10)
        p.tube(bent([(s*0.66, 1.800, -0.55), (s*0.640, 1.740, -0.55), (s*0.640, 1.740, -0.34), (s*0.66, 1.800, -0.34)], 0.03), 0.010, SOFT, 8)                  # handles to hold on to
    p.box((-0.64, 0.565, 0.985), (0.64, 0.760, 1.010), GREY, 0.006); p.box((-0.10, 0.60, 0.30), (0.10, 0.86, 0.52), Look((0.060, 0.066, 0.040), PAINT), 0.010)
    p.rod((-0.02, 0.94, 0.965), (-0.02, 1.22, 0.965), 0.046, Look((0.33, 0.02, 0.015), PAINT), n=16, bevel=0.014); p.rod((-0.02, 1.22, 0.965), (-0.02, 1.27, 0.965), 0.014, METAL, n=8)
    return [skids, panel, seats, guns, display]


def rotor_head():
    """Turns about Y. Four arms hold the blades."""
    from kit import Part, Look, STEEL, POLYMER, PAINT, RUBBER
    p = Part('RotorHead', ao=0.15); METAL = Look((0.16, 0.155, 0.15), STEEL); DARK = Look((0.022, 0.022, 0.023), PAINT); SOFT = Look((0.02, 0.02, 0.021), RUBBER); BRIGHT = Look((0.34, 0.33, 0.32), STEEL)
    p.lathe([(0, -0.36), (0.048, -0.36), (0.048, -0.10), (0.060, -0.08), (0.060, -0.045), (0.130, -0.030), (0.140, -0.015), (0.140, 0.020), (0.120, 0.034), (0.060, 0.042), (0.052, 0.075), (0.030, 0.092), (0, 0.094)], METAL, 28, axis='y', wear=0.3)
    p.lathe([(0.050, -0.235), (0.118, -0.225), (0.118, -0.200), (0.050, -0.190)], BRIGHT, 24, axis='y'); p.lathe([(0.050, -0.285), (0.100, -0.278), (0.100, -0.258), (0.050, -0.250)], DARK, 24, axis='y')
    for k in range(4):
        with p.at((0, 0, 0), ((0, 1, 0), k * np.pi / 2)):
            p.box((0.100, -0.022, -0.040), (0.270, 0.024, 0.040), DARK, 0.010); p.box((0.235, -0.030, -0.050), (0.345, 0.032, 0.050), METAL, 0.008)
            for x, z in ((0.265, -0.026), (0.265, 0.026), (0.318, 0.0)): p.rod((x, -0.040, z), (x, 0.046, z), 0.0095, BRIGHT, n=8)
            p.rod((0.118, -0.212, 0.052), (0.215, -0.020, 0.072), 0.0085, BRIGHT, n=8); p.ball((0.118, -0.212, 0.052), 0.016, METAL, 10); p.box((0.170, -0.026, 0.035), (0.225, 0.006, 0.085), METAL, 0.006)
            p.rod((0.175, 0.024, 0), (0.175, 0.058, 0), 0.026, SOFT, n=14, bevel=0.004)
            for z in (-0.022, 0.022): p.bolt((0.150, 0.024, z), (0, 1, 0), 0.007, BRIGHT)
    return p


def blade(name, length, root, chord, thick, tip_rgb=(0.50, 0.34, 0.02)):
    """One rotor blade along +X from `root`, leading edge toward -Z, a little twisted."""
    from kit import Part, Look, POLYMER, STEEL, PAINT
    p = Part(name, ao=0.05); SKIN = Look((0.016, 0.016, 0.017), PAINT); EDGE = Look((0.10, 0.10, 0.10), STEEL); TIP = Look(tip_rgb, PAINT)
    u = np.linspace(0, 1, 9)
    form = lambda t: thick * 5 * (0.2969*np.sqrt(t) - 0.1260*t - 0.3516*t**2 + 0.2843*t**3 - 0.1036*t**4)
    ring = [(t, form(t)) for t in u[::-1]] + [(t, -form(t)) for t in u[1:]]
    rows, looks = [], []
    stations = [(root, 0.45, 0.16), (root + 0.10, 0.60, 0.15), (root + 0.26, 1.0, 0.14)] + [(root + 0.26 + (length - root - 0.26) * k / 6, 1.0, 0.14 * (1 - k / 6) + 0.02) for k in range(1, 6)] + [(length - 0.16, 1.0, 0.02), (length - 0.015, 1.0, 0.02), (length, 0.9, 0.02)]
    for x, c, tw in stations:
        row = []
        for t, h in ring:
            z, y = (t - 0.27) * chord * c, h * chord * (1.0 if c == 1 else 1.5)
            row.append((x, y * np.cos(tw) - z * np.sin(tw), z * np.cos(tw) + y * np.sin(tw)))
        rows.append(row)
    P = np.array(rows)
    cut = len(rows) - 3
    p.grid(P[:cut + 1], SKIN, out=(length * 0.5, 0, 0)) ; p.grid(P[cut:], TIP, out=(length, 0, 0))
    end = P[-1]; c = end.mean(0); p.raw(np.vstack([end, c]), np.tile([1.0, 0, 0], (len(end) + 1, 1)), [(k, k + 1, len(end)) for k in range(len(end) - 1)] + [(k + 1, k, len(end)) for k in range(len(end) - 1)], TIP)
    p.box((root + 0.02, -0.012, -0.030), (root + 0.26, 0.016, 0.040), EDGE, 0.004)
    return p


def tail_rotor():
    """Turns about X. It pushes sideways."""
    from kit import Part, Look, STEEL, PAINT
    p = Part('TailRotor', ao=0.08); METAL = Look((0.20, 0.195, 0.19), STEEL); SKIN = Look((0.016, 0.016, 0.017), PAINT); TIP = Look((0.50, 0.34, 0.02), PAINT); DARK = Look((0.03, 0.03, 0.031), PAINT)
    p.lathe([(0, -0.060), (0.040, -0.060), (0.048, -0.030), (0.048, 0.022), (0.030, 0.042), (0, 0.044)], METAL, 20, axis='x', wear=0.3)
    for k in range(4):
        with p.at((0.0, 0, 0), ((1, 0, 0), k * np.pi / 2)):
            p.box((-0.012, 0.030, -0.018), (0.012, 0.160, 0.018), METAL, 0.005)
            for y0, y1, look in ((0.130, 0.615, SKIN), (0.615, 0.690, TIP)):
                u = np.linspace(0, 1, 7); h = lambda t: 0.16 * 5 * (0.2969*np.sqrt(t) - 0.1260*t - 0.3516*t**2 + 0.2843*t**3 - 0.1036*t**4) * 0.105
                ring = [(t, h(t)) for t in u[::-1]] + [(t, -h(t)) for t in u[1:]]
                p.grid(np.array([[(b * np.cos(0.16) + (t - 0.27) * 0.105 * np.sin(0.16), y, (t - 0.27) * 0.105 * np.cos(0.16) - b * np.sin(0.16)) for t, b in ring] for y in (y0, y1)]), look, out=(0, (y0 + y1) / 2, 0))
    return p


def gearbox():
    """Carries the tail rotor, on the left of the boom."""
    from kit import Part, Look, STEEL, PAINT
    p = Part('TailGear', ao=0.1); DARK = Look((0.030, 0.031, 0.032), PAINT); METAL = Look((0.20, 0.195, 0.19), STEEL)
    p.rod((-0.02, 1.90, 5.62), (-0.155, 1.90, 5.62), 0.062, DARK, n=18, bevel=0.010); p.rod((-0.155, 1.90, 5.62), (-0.200, 1.90, 5.62), 0.026, METAL, n=14)
    p.tube([(0.10, 1.72, 5.40), (-0.16, 1.60, 5.55), (-0.34, 1.50, 5.80), (-0.34, 1.46, 6.00)], 0.010, DARK, 8)      # keeps the blades off the ground
    return p
