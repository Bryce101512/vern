"""Modern cars, described as flowing shapes (solid.py) and painted from the same description.

Nose toward -Z, metres, wheels on the ground at y = 0. No real maker's car: only what cars of the 2020s have in common.
"""
import numpy as np
from scipy.interpolate import PchipInterpolator

from solid import along, ball, both, box, curve, either, outline, rod, smooth, without


def table(points, lo, hi, n=600):
    """A smooth function through points, as a fast lookup."""
    p = np.asarray(points, float)
    x = np.linspace(lo, hi, n)
    y = PchipInterpolator(p[:, 0], p[:, 1], extrapolate=True)(np.clip(x, p[0, 0], p[-1, 0]))
    return lambda q: np.interp(q, x, y).astype(np.float32)


class Hatch:
    """A five-door hatchback, 4.3 m long."""
    front, back, wheel, wheel_y = -1.34, 1.30, 0.325, 0.325
    arch = 0.385
    lo, hi = (0.0, 0.10, -2.24), (1.08, 1.56, 2.24)
    lower = [(-1.95, 0.205), (-2.07, 0.235), (-2.125, 0.33), (-2.15, 0.47), (-2.145, 0.58), (-2.115, 0.68), (-2.05, 0.755), (-1.90, 0.825), (-1.60, 0.895), (-1.25, 0.950),
             (-0.95, 0.985), (-0.5, 1.00), (0.3, 1.005), (1.1, 1.02), (1.70, 1.035), (1.99, 1.02), (2.055, 0.95), (2.085, 0.82), (2.09, 0.66), (2.145, 0.585), (2.15, 0.47), (2.13, 0.36),
             (2.08, 0.29), (1.95, 0.245), (1.5, 0.205), (0, 0.185), (-1.5, 0.19)]
    plan = [(-1, -2.15), (0, -2.15), (0.30, -2.143), (0.55, -2.11), (0.72, -2.03), (0.815, -1.90), (0.860, -1.70), (0.880, -1.40), (0.888, -0.9), (0.890, 0), (0.890, 0.9),
            (0.882, 1.4), (0.860, 1.75), (0.815, 1.97), (0.72, 2.08), (0.55, 2.13), (0.30, 2.147), (0, 2.15), (-1, 2.15)]
    cabin = [(-1.15, 0.90), (-0.93, 0.985), (-0.70, 1.125), (-0.45, 1.265), (-0.20, 1.375), (0.05, 1.435), (0.40, 1.465), (0.80, 1.465), (1.25, 1.442), (1.60, 1.402),
             (1.88, 1.352), (1.89, 1.330), (1.915, 1.25), (1.98, 1.12), (2.045, 0.98), (2.05, 0.86), (-1.1, 0.85)]
    cabin_corners = (10, 11, 15, 16)
    crease = (0.775, 0.035)
    belt = (1.0, 0.782, 0.44, 0.195, 0.125)  # height of the belt line, half width there, height of the cabin, how much narrower it gets, and toward the tail
    grille = (0.612, 0.690, 0.455)           # a dark panel between the lights: from, to, half width
    intake = 0.0                             # how much higher than the hatchback's the lower one is
    head_low = (0.690, 0.19, 0.60)           # where the lenses are: height, rise, first one
    bar_y, plate_y = 0.898, 0.700
    mirror_at = (0.945, 1.035, -0.595)
    cheek, plate_deep = 0.765, 0.040
    lamp_rise = 0.125
    clad = False                             # black plastic round the wheels and along the sills
    sill = 0.262
    # How far the flank leans in, by height above the crease.
    flank = [(-0.62, 0.110), (-0.55, 0.050), (-0.46, 0.018), (-0.35, 0.004), (-0.22, 0.006), (-0.12, 0.017), (-0.05, 0.021), (-0.015, 0.014), (0, 0.004), (0.02, 0.006), (0.08, 0.020), (0.15, 0.046), (0.22, 0.090), (0.30, 0.17)]

    def __init__(self):
        self.lower_line = curve(self.lower, 6, True)
        self.plan_line = curve(self.plan, 6, True, corners=(0, 1, len(self.plan) - 2, len(self.plan) - 1))
        self.cabin_line = curve(self.cabin, 6, True, corners=self.cabin_corners)
        self.lean = table(self.flank, -0.7, 0.9)
        right = [q for q in self.plan if q[0] >= 0]
        self.round_line = curve(right, 8)  # from the middle of the nose, round the side, to the middle of the tail
        self.nose, self.stern = right[0][1], right[-1][1]

    # Where things are painted. Side view: (z, y). Front and back: (way round from the middle, y). From above: (x, z).
    side_glass = [(-0.80, 1.018), (-0.50, 1.178), (-0.22, 1.315), (0.05, 1.380), (0.40, 1.404), (0.80, 1.402), (1.20, 1.372), (1.52, 1.315), (1.66, 1.235), (1.62, 1.10), (1.50, 1.055), (1.0, 1.038), (0, 1.024)]
    pillars = ((0.155, 0.245), (1.155, 1.205))
    front_glass = [(-1, 0.995), (0, 0.995), (0.685, 1.008), (0.655, 1.10), (0.505, 1.365), (0.40, 1.378), (0, 1.388), (-1, 1.388)]
    back_glass = [(-1, 1.072), (0, 1.072), (0.50, 1.078), (0.545, 1.10), (0.475, 1.275), (0.42, 1.315), (0, 1.325), (-1, 1.325)]
    head = [(0.455, 0.690), (0.62, 0.722), (0.82, 0.760), (1.05, 0.800), (1.075, 0.782), (0.98, 0.725), (0.80, 0.682), (0.60, 0.655), (0.47, 0.655)]
    tail = [(0.44, 0.945), (0.75, 0.962), (1.10, 0.975), (1.08, 0.935), (0.96, 0.880), (0.72, 0.845), (0.47, 0.850)]
    bonnet = [(0, -2.035), (0.42, -2.005), (0.62, -1.90), (0.735, -1.62), (0.768, -1.20), (0.752, -0.93)]
    seams = ([(-0.84, 0.268), (-0.872, 0.45), (-0.868, 0.70), (-0.825, 0.93), (-0.79, 1.02)], [(0.195, 0.268), (0.202, 1.03)],
             [(0.80, 0.268), (0.855, 0.42), (0.93, 0.60), (1.04, 0.74), (1.105, 0.85), (1.135, 1.05)], [(-0.84, 0.268), (0.80, 0.268)], [(-1.755, 0.30), (-1.765, 0.60), (-1.74, 0.775)], [(1.70, 0.32), (1.72, 0.60), (1.70, 0.84)])
    hatch = [(0, 0.592), (0.56, 0.596), (0.625, 0.66), (0.640, 0.85), (0.66, 1.02)]
    handles = ((0.02, 0.835), (0.93, 0.850))
    black_roof = False

    def crease_at(self, z): return self.crease[0] + self.crease[1] * smooth(z, -1.2, 1.9)

    def body(self, p):
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        t = y - self.crease_at(z)
        ends = smooth(z, self.nose + 0.20, self.nose + 0.70) * (1 - smooth(z, self.stern - 0.65, self.stern - 0.15))
        off = self.lean(t)
        plain = np.maximum(0, np.abs(t + 0.14) - 0.14) ** 2 * 0.95   # without the crease, toward the ends
        off = off * ends + np.minimum(plain, 0.2) * (1 - ends)
        for w in (self.front, self.back): off = off - 0.014 * np.exp(-((z - w) / 0.36) ** 2) * smooth(t, -0.38, -0.05) * (1 - smooth(t, 0.03, 0.20))
        side = outline(x + off, z, self.plan_line)
        crown = 0.045 * (x / 0.88) ** 2.2 * smooth(t, -0.27, 0.08)
        long_ = outline(z, y + crown, self.lower_line)
        r = 0.060 + 0.045 * (1 - smooth(z, self.nose + 0.25, self.nose + 1.25)) * smooth(t, -0.22, 0.03) + 0.03 * smooth(z, self.stern - 0.55, self.stern - 0.15)
        return both(long_, side, r)

    def house(self, p):
        """The cabin above the belt line."""
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        fore, aft = smooth(0.2 - z, 0, 0.6), smooth(z, 0.9, 1.5)
        zz = z - 0.15 * (x / 0.7) ** 2 * fore + 0.10 * (x / 0.65) ** 2 * aft
        long_ = outline(zz, y + 0.030 * (x / 0.6) ** 2, self.cabin_line)
        base, half, tall, lean, tail = self.belt
        s = np.maximum(y - base, -0.15) / tall
        wide = half - lean * np.sign(s) * np.abs(s) ** 1.18 - tail * smooth(z, 0.7, self.stern - 0.15) - 0.045 * smooth(-z, 0.0, 1.0)
        return both(long_, (x - wide) * 0.90, 0.055)

    def arches(self, p):
        """Distance to the rim of the nearer wheel arch, in side view."""
        y, z = p[:, 1], p[:, 2]
        return np.minimum(np.hypot(z - self.front, y - self.wheel_y), np.hypot(z - self.back, y - self.wheel_y)) - self.arch

    def mirror(self, p):
        q = np.stack([np.abs(p[:, 0]), p[:, 1], p[:, 2]], 1)
        mx, my, mz = self.mirror_at
        shell = both(ball(q, self.mirror_at, (0.100, 0.064, 0.085)), q[:, 2] - mz - 0.035, 0.008)
        return either(shell, rod(q, (mx - 0.155, my - 0.050, mz - 0.020), (mx - 0.045, my - 0.030, mz - 0.005), 0.017), 0.012)

    def cuts(self, p, d):
        q = np.stack([np.abs(p[:, 0]), p[:, 1], p[:, 2]], 1)
        a, b, _ = self.grille
        d = without(d, box(q, (0, 0.315 + self.intake, self.nose), (0.50, 0.062, 0.055), 0.030), 0.008)     # lower intake
        d = without(d, box(q, (0, a + 0.02, self.nose), (0.37, 0.020, 0.045), 0.015), 0.005)               # and the slot above it
        d = without(d, box(q, (self.cheek, 0.40 + self.intake, self.nose + 0.09), (0.030, 0.095, 0.14), 0.020), 0.008)  # air for the brakes
        return without(d, box(q, (0, self.plate_y, self.stern + 0.01), (0.275, 0.066, self.plate_deep), 0.012), 0.006)     # number plate at the back

    def __call__(self, p):
        p = np.asarray(p, np.float32)
        x, y = np.abs(p[:, 0]), p[:, 1]
        d = either(self.body(p), self.house(p), 0.022)
        a = self.arches(p)
        d = d - 0.011 * smooth(0.050 - a, 0, 0.022) * smooth(x, 0.70, 0.80)   # a lip round the wheel
        d = without(d, np.maximum(a, 0.56 - x), 0.006)
        d = self.cuts(p, d)
        return np.minimum(d, self.mirror(p))

    def regions(self, p):
        """What can break or come off: side glass, windscreen, rear window, headlights, tail lights, front bumper, rear bumper. Distances, negative inside."""
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        belt = self.belt[0]
        way, _ = along(x, z, self.round_line)
        rear = float(np.linalg.norm(np.diff(self.round_line, axis=0), axis=1).sum()) - way
        fore, aft = self.nose + 0.72, self.stern - 0.72
        side = np.maximum(outline(z, y, curve(self.side_glass, 6, True)), np.maximum(0.50 - x, x - self.belt[1] - 0.05))  # not the mirror
        screen = np.maximum(outline(x, y, curve(self.front_glass, 6, True, corners=(0, 1, 6, 7))) , z - 0.15)
        back = np.maximum(outline(x, y, curve(self.back_glass, 6, True, corners=(0, 1, 6, 7))), 0.9 - z)
        back = np.maximum(back, belt - y)
        head = np.maximum(outline(way, y, curve(self.head, 6, True)), z - fore)
        tail = np.maximum(outline(rear, y, curve(self.tail, 6, True)), aft - z)
        a, _, c = self.grille
        front = np.maximum(z - self.nose - 0.390, y - (a - 0.004 + self.lamp_rise * smooth(way, c - 0.03, c + 0.55)))
        stern = np.maximum(self.stern - 0.440 - z, y - self.hatch[0][1] + 0.002)
        return np.stack([side, screen, back, head, tail, front, stern], 1)

    def paint(self, p, n, fine=0.004):
        """What the skin is made of at these places. tint: takes the colour of the car. fine: how wide an edge is, in metres."""
        p = np.asarray(p, np.float32)
        x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
        nx, ny, nz = np.abs(n[:, 0]), n[:, 1], n[:, 2]
        color = np.ones((len(p), 3), np.float32)
        rough, metal, tint = np.full(len(p), 0.14, np.float32), np.zeros(len(p), np.float32), np.ones(len(p), np.float32)
        high = np.zeros(len(p), np.float32)  # bumps, in metres
        inside = lambda d: np.clip(0.5 - d / fine, 0, 1)

        def lay(w, c, r, m=0.0):
            nonlocal color, rough, metal, tint
            w = np.asarray(w, np.float32)
            color = color * (1 - w[:, None]) + np.asarray(c, np.float32) * w[:, None]
            rough, metal, tint = rough + (r - rough) * w, metal + (m - metal) * w, tint * (1 - w)
        plastic, gloss, glass = (0.022, 0.023, 0.024), (0.010, 0.010, 0.011), (0.012, 0.014, 0.016)
        way, _ = along(x, z, self.round_line)
        total = float(np.linalg.norm(np.diff(self.round_line, axis=0), axis=1).sum())
        rear = total - way
        flank = smooth(nx, 0.45, 0.60)
        # Panel gaps.
        for line in self.seams:
            _, d = along(z, y, curve(line, 8))
            g = np.clip(1.3 - d / (0.6 * fine + 0.0012), 0, 1) * flank
            lay(g, (0.006, 0.006, 0.006), 0.8); high -= 0.004 * g
        _, d = along(x, z, curve(self.bonnet, 8))
        g = np.clip(1.3 - d / (0.6 * fine + 0.0015), 0, 1) * smooth(ny, 0.35, 0.5) * (z < -0.5)
        lay(g, (0.006, 0.006, 0.006), 0.8); high -= 0.004 * g
        _, d = along(x, y, curve(self.hatch, 8))
        g = np.clip(1.3 - d / (0.6 * fine + 0.0012), 0, 1) * (z > 1.6) * (nx < 0.75)
        lay(g, (0.006, 0.006, 0.006), 0.8); high -= 0.004 * g
        a, b, c = self.grille
        d = np.where((z < self.nose + 0.395) & (way > c - 0.02), np.abs(y - (a - 0.004 + self.lamp_rise * smooth(way, c - 0.03, c + 0.55))), 1)
        g = np.clip(1.3 - d / (0.6 * fine + 0.0012), 0, 1)
        lay(g, (0.006, 0.006, 0.006), 0.8); high -= 0.004 * g
        # Glass and what frames it.
        d = outline(z, y, curve(self.side_glass, 6, True))
        belt = self.belt[0]
        up_side = (nx > 0.55) & (y > belt - 0.01)
        lay(inside(d - 0.018) * up_side, gloss, 0.22)
        pane = np.where(up_side, d + 0.004, 1)
        for a, b in self.pillars: pane = np.maximum(pane, -(np.abs(z - (a + b) / 2) - (b - a) / 2))
        lay(inside(pane), glass, 0.045); high -= 0.003 * inside(pane)
        for shape, here, trim in ((self.front_glass, (nz < -0.25) & (y > belt - 0.03) & (z > -1.25), 0.035), (self.back_glass, (nz > 0.20) & (y > belt) & (z > 0.9), 0.030)):
            d = np.where(here, outline(x, y, curve(shape, 6, True, corners=(0, 1, len(shape) - 2, len(shape) - 1))), 1)
            lay(inside(d - 0.006), (0.006, 0.006, 0.006), 0.6)
            lay(inside(d), gloss, 0.06)
            lay(inside(d + trim), glass, 0.045)
        foot = self.bonnet[-1][1]
        lay(((ny > 0.3) & (y > belt - 0.07) & (y < belt + 0.01)) * inside(foot - 0.055 + 0.17 * (x / 0.7) ** 2 - z) * inside(z - foot - 0.13) * inside(x - 0.735), (0.012, 0.012, 0.012), 0.7)   # below the windscreen
        if self.black_roof: lay(smooth(ny, 0.75, 0.82) * (y > belt + 0.38) * inside(x - 0.52), gloss, 0.07)
        # Nose.
        face = z < self.nose + 0.60
        a, b, c = self.grille
        m = a + (b - a) * 0.55
        d = np.where(face, outline(way, y, curve([(-1, a), (0, a), (c - 0.025, a + 0.018), (c + 0.015, m), (c, b), (0, b), (-1, b)], 4, True, corners=(0, 1, 5, 6))), 1)
        lay(inside(d), gloss, 0.10)
        slats = np.clip(np.sin((y - a) / 0.013 * np.pi) * 1.5, -1, 1) * inside(d + 0.010)
        color *= (1 + 0.8 * slats)[:, None]; high += 0.002 * slats
        k = self.intake
        d = np.where(face, outline(way, y, curve([(-1, 0.236 + k), (0, 0.236 + k), (0.50, 0.240 + k), (0.585, 0.30 + k), (0.53, 0.388 + k), (0, 0.392 + k), (-1, 0.392 + k)], 4, True, corners=(0, 1, 5, 6))), 1)
        w = inside(d)
        lay(w, plastic, 0.55)
        comb = (np.abs(np.sin(way / 0.022 * np.pi + np.floor(y / 0.0155) % 2 * np.pi / 2)) ** 0.5 * np.abs(np.sin(y / 0.0155 * np.pi)) ** 0.5)
        lay(inside(d + 0.014) * smooth(comb, 0.35, 0.6), (0.002, 0.002, 0.002), 0.9)
        lay((face & (x > 0.60)) * inside(np.abs(y - 0.40 - k) - 0.092) * inside(np.abs(x - self.cheek) - 0.030) * smooth(-nz, 0.2, 0.4), (0.004, 0.004, 0.004), 0.8)
        lay((z < self.nose + 0.75) * inside(y - 0.240 - k), plastic, 0.6)
        # Tail.
        end = z > self.stern - 0.65
        lay(end * inside(y - 0.395 - k - 0.03 * smooth(rear, 0.5, 0.9)), plastic, 0.6)
        lay(end * (np.abs(x) < 0.285) * inside(np.abs(y - self.plate_y) - 0.072), (0.012, 0.012, 0.012), 0.5)
        d = np.where(end, outline(rear, y, curve(self.tail, 6, True)), 1)
        bar = np.where(end & (rear < 0.5) & (nz > 0.4), np.abs(y - self.bar_y) - 0.016, 1)
        d = np.minimum(d, bar)
        lay(inside(d - 0.004), (0.006, 0.006, 0.006), 0.3)
        stripes = 0.55 + 0.45 * np.clip(np.sin((y + 0.10 * rear) / 0.013 * np.pi) * 2, -1, 1)
        lay(inside(d + 0.003), (1, 1, 1), 0.08)
        red = inside(d + 0.003)
        color = color * (1 - red[:, None]) + (np.array([0.42, 0.010, 0.008], np.float32) * (0.45 + 0.75 * stripes)[:, None]) * red[:, None]
        lay(end * inside(np.hypot(np.maximum(np.abs(rear - 0.72) - 0.045, 0), y - 0.44 - k) - 0.010), (0.30, 0.008, 0.006), 0.15)
        # Headlights: a dark case, lenses, and a bright strip along the lower edge.
        d = np.where(z < self.nose + 0.70, outline(way, y, curve(self.head, 6, True)), 1)
        hy, rise, first = self.head_low
        lay(inside(d - 0.004), (0.004, 0.004, 0.004), 0.4)
        lay(inside(d), (0.020, 0.021, 0.023), 0.05)
        for a in (first, first + 0.10, first + 0.20):
            e = np.hypot((way - a) * 0.8, y - (hy + rise * (a - first))) - 0.0165
            lay(inside(np.maximum(e, d + 0.006)), (0.45, 0.47, 0.50), 0.10, 0.6)
            lay(inside(np.maximum(e + 0.008, d + 0.006)), (0.75, 0.77, 0.80), 0.06, 0.0)
        strip = np.maximum(np.abs(d + 0.0105) - 0.0045, np.where(nz < 2, (y - (hy - 0.002 + rise * np.maximum(way - first, -0.05))), 1))
        lay(inside(strip) * inside(d), (0.85, 0.87, 0.90), 0.15)
        # Wheel wells, underside, sills.
        a = self.arches(p)
        lay(np.clip((0.007 - a) / 0.003, 0, 1) * (x > 0.5) * (y < self.wheel_y + self.arch + 0.02), (0.006, 0.006, 0.006), 0.9)
        if self.clad:
            lay(flank * inside(a - 0.052) * (a > 0.006), plastic, 0.55)
            lay(flank * inside(y - self.sill - 0.10) * (np.abs(z) < 1.9), plastic, 0.55)
        lay(smooth(-ny, 0.35, 0.6) * (y < 0.42 + k), (0.008, 0.008, 0.008), 0.9)
        lay(flank * inside(y - self.sill) * (np.abs(z) < 1.5), plastic, 0.6)
        # Mirrors.
        m = self.mirror(p) < 0.004
        lay(m * inside(y - self.mirror_at[1] + 0.035), plastic, 0.5)
        lay(m * smooth(nz, 0.7, 0.85), (0.72, 0.74, 0.76), 0.03, 1.0)
        # Door handles.
        for a_, b_ in self.handles:
            d = np.hypot(np.maximum(np.abs(z - a_ - 0.075) - 0.075, 0), y - b_) - 0.012
            w = flank * (x > 0.75)
            lay(np.clip(1.2 - np.abs(d - 0.002) / 0.003, 0, 1) * w * 0.9, (0.01, 0.01, 0.01), 0.5)
            high += 0.010 * smooth(-d, -0.002, 0.008) * w
        return dict(color=color, rough=rough, metal=metal, tint=tint, high=high)


class Sedan(Hatch):
    """A four-door saloon, 4.72 m long."""
    front, back, wheel, wheel_y = -1.43, 1.40, 0.335, 0.335
    arch = 0.392
    lo, hi = (0.0, 0.10, -2.44), (1.09, 1.54, 2.44)
    lower = [(-2.16, 0.205), (-2.28, 0.235), (-2.335, 0.33), (-2.36, 0.46), (-2.352, 0.56), (-2.32, 0.65), (-2.25, 0.72), (-2.08, 0.79), (-1.75, 0.868), (-1.35, 0.93),
             (-1.02, 0.965), (-0.5, 0.985), (0.3, 0.995), (1.1, 1.01), (1.75, 1.035), (2.10, 1.045), (2.27, 1.040), (2.285, 1.015), (2.27, 0.90), (2.275, 0.72), (2.335, 0.60), (2.355, 0.47), (2.33, 0.35),
             (2.26, 0.28), (2.13, 0.24), (1.6, 0.205), (0, 0.185), (-1.6, 0.19)]
    plan = [(-1, -2.36), (0, -2.36), (0.30, -2.352), (0.56, -2.315), (0.74, -2.225), (0.835, -2.08), (0.882, -1.85), (0.902, -1.50), (0.910, -0.9), (0.912, 0), (0.912, 0.9),
            (0.904, 1.45), (0.880, 1.85), (0.830, 2.12), (0.73, 2.26), (0.55, 2.33), (0.30, 2.352), (0, 2.36), (-1, 2.36)]
    cabin = [(-1.20, 0.88), (-0.98, 0.965), (-0.74, 1.105), (-0.48, 1.240), (-0.22, 1.345), (0.05, 1.405), (0.36, 1.432), (0.72, 1.428), (1.05, 1.395), (1.35, 1.325),
             (1.62, 1.225), (1.86, 1.115), (2.06, 1.045), (2.12, 0.98), (2.05, 0.86), (-1.1, 0.85)]
    cabin_corners = (14, 15)
    crease = (0.755, 0.060)
    belt = (0.985, 0.800, 0.42, 0.205, 0.150)
    grille = (0.577, 0.655, 0.475)
    mirror_at = (0.965, 1.020, -0.640)
    cheek = 0.785
    side_glass = [(-0.84, 1.000), (-0.52, 1.160), (-0.24, 1.290), (0.05, 1.350), (0.36, 1.372), (0.72, 1.364), (1.00, 1.332), (1.28, 1.255), (1.44, 1.165), (1.46, 1.085), (1.30, 1.038), (0.9, 1.022), (0, 1.008)]
    pillars = ((0.165, 0.250), (1.085, 1.130))
    front_glass = [(-1, 0.975), (0, 0.975), (0.690, 0.988), (0.660, 1.08), (0.510, 1.335), (0.40, 1.350), (0, 1.360), (-1, 1.360)]
    back_glass = [(-1, 1.085), (0, 1.085), (0.53, 1.088), (0.56, 1.105), (0.475, 1.300), (0.42, 1.340), (0, 1.350), (-1, 1.350)]
    head = [(0.475, 0.655), (0.64, 0.690), (0.86, 0.730), (1.13, 0.772), (1.155, 0.752), (1.03, 0.690), (0.83, 0.645), (0.62, 0.620), (0.49, 0.620)]
    head_low = (0.655, 0.155, 0.635)
    tail = [(0.40, 0.985), (0.75, 0.990), (1.16, 0.985), (1.14, 0.945), (1.00, 0.905), (0.74, 0.885), (0.43, 0.895)]
    bar_y, plate_y = 0.945, 0.745
    bonnet = [(0, -2.235), (0.43, -2.205), (0.64, -2.09), (0.755, -1.80), (0.785, -1.35), (0.765, -0.98)]
    seams = ([(-0.90, 0.268), (-0.935, 0.45), (-0.93, 0.70), (-0.885, 0.92), (-0.85, 1.00)], [(0.205, 0.268), (0.212, 1.02)],
             [(0.88, 0.268), (0.935, 0.42), (1.01, 0.60), (1.12, 0.74), (1.175, 0.85), (1.19, 1.05)], [(-0.90, 0.268), (0.88, 0.268)], [(-1.865, 0.30), (-1.875, 0.60), (-1.85, 0.755)], [(1.83, 0.32), (1.85, 0.60), (1.83, 0.86)])
    hatch = [(0, 0.635), (0.54, 0.640), (0.63, 0.70), (0.655, 0.88), (0.68, 1.03)]
    handles = ((0.02, 0.825), (0.98, 0.845))


class Suv(Hatch):
    """A family SUV, 4.66 m long and 1.68 m high."""
    front, back, wheel, wheel_y = -1.40, 1.38, 0.365, 0.365
    arch = 0.430
    lo, hi = (0.0, 0.16, -2.42), (1.13, 1.78, 2.42)
    lower = [(-2.12, 0.285), (-2.25, 0.325), (-2.31, 0.43), (-2.33, 0.58), (-2.325, 0.74), (-2.295, 0.86), (-2.22, 0.935), (-2.05, 0.995), (-1.70, 1.055), (-1.32, 1.098),
             (-1.00, 1.125), (-0.5, 1.135), (0.3, 1.140), (1.1, 1.155), (1.80, 1.170), (2.13, 1.155), (2.20, 1.07), (2.225, 0.92), (2.23, 0.76), (2.305, 0.68), (2.325, 0.55), (2.30, 0.42),
             (2.23, 0.33), (2.08, 0.285), (1.6, 0.250), (0, 0.235), (-1.6, 0.245)]
    plan = [(-1, -2.33), (0, -2.33), (0.32, -2.322), (0.60, -2.285), (0.78, -2.195), (0.875, -2.05), (0.918, -1.82), (0.934, -1.50), (0.940, -0.9), (0.942, 0), (0.942, 0.9),
            (0.934, 1.45), (0.912, 1.85), (0.865, 2.10), (0.77, 2.23), (0.58, 2.30), (0.32, 2.322), (0, 2.33), (-1, 2.33)]
    cabin = [(-1.22, 1.03), (-1.00, 1.125), (-0.78, 1.275), (-0.54, 1.430), (-0.30, 1.555), (-0.05, 1.630), (0.30, 1.668), (0.80, 1.675), (1.35, 1.660), (1.75, 1.628),
             (2.04, 1.585), (2.05, 1.560), (2.075, 1.46), (2.13, 1.30), (2.185, 1.12), (2.19, 0.99), (-1.1, 0.98)]
    crease = (0.905, 0.035)
    belt = (1.140, 0.835, 0.50, 0.175, 0.100)
    grille = (0.690, 0.862, 0.500)
    intake = 0.095
    mirror_at = (1.000, 1.185, -0.640)
    cheek, sill = 0.825, 0.372
    side_glass = [(-0.86, 1.158), (-0.58, 1.330), (-0.33, 1.480), (-0.06, 1.560), (0.30, 1.598), (0.80, 1.604), (1.30, 1.588), (1.68, 1.545), (1.82, 1.460), (1.80, 1.28), (1.68, 1.205), (1.1, 1.178), (0, 1.164)]
    pillars = ((0.155, 0.250), (1.170, 1.235))
    front_glass = [(-1, 1.135), (0, 1.135), (0.735, 1.148), (0.700, 1.25), (0.560, 1.560), (0.45, 1.575), (0, 1.585), (-1, 1.585)]
    back_glass = [(-1, 1.220), (0, 1.220), (0.58, 1.228), (0.62, 1.255), (0.560, 1.480), (0.50, 1.530), (0, 1.540), (-1, 1.540)]
    head = [(0.50, 0.862), (0.67, 0.888), (0.88, 0.920), (1.12, 0.950), (1.145, 0.930), (1.03, 0.880), (0.84, 0.845), (0.65, 0.822), (0.515, 0.822)]
    head_low = (0.855, 0.125, 0.665)
    tail = [(0.50, 1.085), (0.80, 1.100), (1.16, 1.110), (1.14, 1.060), (1.02, 0.985), (0.78, 0.950), (0.53, 0.970)]
    bar_y, plate_y = 1.030, 0.840
    bonnet = [(0, -2.215), (0.45, -2.185), (0.66, -2.07), (0.785, -1.78), (0.815, -1.33), (0.795, -0.98)]
    seams = ([(-0.88, 0.375), (-0.935, 0.60), (-0.93, 0.85), (-0.885, 1.07), (-0.85, 1.16)], [(0.198, 0.375), (0.205, 1.17)],
             [(0.845, 0.375), (0.90, 0.53), (0.985, 0.72), (1.11, 0.87), (1.185, 0.99), (1.215, 1.20)], [(-0.88, 0.375), (0.845, 0.375)], [(-1.865, 0.42), (-1.875, 0.72), (-1.85, 0.91)], [(1.85, 0.44), (1.87, 0.72), (1.85, 0.97)])
    hatch = [(0, 0.712), (0.60, 0.716), (0.675, 0.78), (0.695, 0.98), (0.715, 1.16)]
    handles = ((0.02, 0.965), (0.96, 0.985))
    clad = True


class Wheel:
    """A light-alloy wheel with its tyre. The axle runs along X; the side you see faces +X."""
    radius, width, rim = 0.325, 0.205, 0.236
    spokes = 5
    lo, hi = (-0.115, -0.34, -0.34), (0.115, 0.34, 0.34)
    half = False

    def tyre(self, x, r):
        h = self.radius - self.rim
        q0, q1 = np.abs(x), np.abs(r - (self.rim + h / 2 - 0.006)) - (h / 2 + 0.006)
        bulge = self.width / 2 - 0.006 + 0.010 * np.cos(np.clip((r - self.rim - h * 0.5) / h, -0.5, 0.5) * np.pi)
        crown = 0.006 * (x / 0.1) ** 2
        return both(q1 + crown, q0 - bulge, 0.026)

    def metal(self, p, x, r):
        tau = 2 * np.pi / self.spokes
        a = np.arctan2(p[:, 2], p[:, 1])
        a = (a + tau / 2) % tau - tau / 2
        out, off = r * np.cos(a), np.abs(r * np.sin(a))
        shell = np.maximum(np.abs(r - (self.rim - 0.008)) - 0.006, np.abs(x) - self.width / 2 + 0.008)
        lip = np.hypot(np.abs(x) - self.width / 2 + 0.010, r - self.rim + 0.002) - 0.008
        face = 0.060 + 0.030 * smooth(r, 0.05, self.rim)                       # how far out the spokes stand
        line = 0.013 + 0.115 * np.maximum(out - 0.06, 0)                       # each spoke splits in two
        wide = 0.0125 + 0.010 * smooth(r, 0.16, self.rim)
        bar = both(np.abs(off - line) - wide, np.abs(x - face + 0.013) - 0.013 - 0.006 * (1 - smooth(r, 0.05, 0.2)), 0.005)
        bar = np.maximum(bar, r - self.rim + 0.004)
        hub = both(r - 0.068, np.abs(x - 0.030) - 0.036, 0.008)
        nuts = np.hypot(r * np.cos((np.arctan2(p[:, 2], p[:, 1]) + 0.3) % tau - tau / 2) - 0.050, r * np.sin((np.arctan2(p[:, 2], p[:, 1]) + 0.3) % tau - tau / 2)) - 0.0085
        hub = without(hub, np.maximum(nuts, 0.052 - x), 0.002)
        cap = both(r - 0.030, x - 0.071, 0.004)
        return either(either(either(shell, lip, 0.003), bar, 0.006), either(hub, np.maximum(cap, -x), 0.002), 0.008)

    def disc(self, x, r): return np.maximum(np.maximum(np.abs(x + 0.005) - 0.011, r - 0.160), -r)

    def __call__(self, p):
        p = np.asarray(p, np.float32)
        x, r = p[:, 0], np.hypot(p[:, 1], p[:, 2])
        return np.minimum(np.minimum(self.tyre(x, r), self.metal(p, x, r)), self.disc(x, r))

    def paint(self, p, n, fine=0.002):
        p = np.asarray(p, np.float32)
        x, r = p[:, 0], np.hypot(p[:, 1], p[:, 2])
        t, m, d = self.tyre(x, r), self.metal(p, x, r), self.disc(x, r)
        which = np.argmin(np.stack([t, m, d]), 0)
        color, rough, metal, high = np.empty((len(p), 3), np.float32), np.empty(len(p), np.float32), np.zeros(len(p), np.float32), np.zeros(len(p), np.float32)
        a = np.arctan2(p[:, 2], p[:, 1])
        k = which == 0
        color[k], rough[k] = (0.021, 0.021, 0.022), 0.86
        # Tread: three grooves round, and short ones across; letters and rings on the side wall are only hinted at.
        groove = np.clip(1.4 - np.abs(np.abs(x) - 0.028) / 0.004, 0, 1)
        across = np.clip(1.3 - np.abs(((a * self.radius + 0.35 * np.abs(x)) / 0.032) % 1 - 0.5) * 2 * 0.032 / 0.004, 0, 1) * (np.abs(x) > 0.034)
        cut = np.maximum(groove, across) * smooth(r, self.radius - 0.020, self.radius - 0.012) * k
        high -= 0.006 * cut; color *= (1 - 0.75 * cut)[:, None]
        ring = (np.clip(1.5 - np.abs(r - self.rim - 0.030) / 0.0012, 0, 1) + np.clip(1.5 - np.abs(r - self.rim - 0.060) / 0.0012, 0, 1)) * k
        high += 0.0012 * ring
        letters = (np.abs(r - self.rim - 0.045) < 0.009) & (np.sin(a * 2) > 0.55) & (np.sin(a * 90) * np.sin(a * 37 + 1) + 0.3 * np.sin(r * 900) > -0.1) & k
        high += 0.0008 * letters; color[letters] *= 1.35
        k = which == 1
        color[k], rough[k], metal[k] = (0.030, 0.031, 0.033), 0.34, 0.35       # dark lacquer
        bright = k * smooth(n[:, 0], 0.80, 0.93) * (x > 0.045) * (r > 0.033)   # the face is turned bright
        color += (np.array([0.56, 0.57, 0.58], np.float32) - color) * bright[:, None]; metal += (1 - metal) * bright; rough += (0.26 - rough) * bright
        cap = k & (r < 0.029) & (x > 0.06)
        color[cap], metal[cap], rough[cap] = (0.012, 0.012, 0.013), 0.0, 0.12
        k = which == 2
        color[k], rough[k], metal[k] = (0.42, 0.41, 0.40), 0.32, 1.0
        edge = k & (r < 0.085)
        color[edge], rough[edge] = (0.10, 0.09, 0.085), 0.6
        return dict(color=color, rough=rough, metal=metal, tint=np.zeros(len(p), np.float32), high=high)


class OffroadWheel(Wheel):
    """For the squad vehicle: a coarse tyre on a plain dark wheel with a bolted ring."""
    radius, width, rim = 0.380, 0.235, 0.222
    spokes = 8
    lo, hi = (-0.135, -0.395, -0.395), (0.135, 0.395, 0.395)
    LUGS = 22

    def lug(self, x, a):
        """1 on a block of the tread, 0 in the grooves between them."""
        u = a / (2 * np.pi) * self.LUGS
        ax = np.abs(x)
        soft = 0.045  # of the distance from one block to the next
        middle = smooth(0.36 - np.abs((u + 0.5 * (x > 0) + 2.2 * ax) % 1 - 0.5), -soft, soft) * smooth(ax, 0.003, 0.008) * (1 - smooth(ax, 0.060, 0.065))
        edge = smooth(0.30 - np.abs((u + 0.5 * (x > 0) + 0.15) % 1 - 0.5), -soft, soft) * smooth(ax, 0.069, 0.074)
        return np.maximum(middle, edge).astype(np.float32)

    def tyre(self, x, r, a=None):
        h = self.radius - self.rim
        q0, q1 = np.abs(x), np.abs(r - (self.rim + h / 2 - 0.006)) - (h / 2 + 0.006)
        bulge = self.width / 2 - 0.010 + 0.012 * np.cos(np.clip((r - self.rim - h * 0.45) / h, -0.5, 0.5) * np.pi)
        d = both(q1 + 0.010 * (x / 0.11) ** 2, q0 - bulge, 0.030)
        if a is None: return d
        return d + 0.013 * (1 - self.lug(x, a)) * smooth(r, self.radius - 0.052, self.radius - 0.030)

    def metal(self, p, x, r):
        tau = 2 * np.pi / self.spokes
        a = (np.arctan2(p[:, 2], p[:, 1]) + tau / 2) % tau - tau / 2
        out, off = r * np.cos(a), np.abs(r * np.sin(a))
        shell = np.maximum(np.abs(r - (self.rim - 0.010)) - 0.007, np.abs(x) - self.width / 2 + 0.006)
        ring = both(np.abs(r - self.rim + 0.008) - 0.020, np.abs(x - self.width / 2 + 0.008) - 0.009, 0.004)
        face = 0.052 - 0.030 * smooth(r, 0.07, 0.14) + 0.045 * smooth(r, 0.14, self.rim)
        plate = both(np.abs(x - face) - 0.008, r - self.rim + 0.004, 0.003)
        hole = np.hypot((out - 0.152) * 0.9, off) - 0.030
        plate = without(plate, hole, 0.006)
        hub = both(r - 0.052, np.abs(x - 0.035) - 0.042, 0.008)
        return either(either(shell, ring, 0.003), either(plate, hub, 0.008), 0.004)

    def __call__(self, p):
        p = np.asarray(p, np.float32)
        x, r, a = p[:, 0], np.hypot(p[:, 1], p[:, 2]), np.arctan2(p[:, 2], p[:, 1])
        return np.minimum(np.minimum(self.tyre(x, r, a), self.metal(p, x, r)), self.disc(x, r))

    def paint(self, p, n, fine=0.002):
        p = np.asarray(p, np.float32)
        x, r, a = p[:, 0], np.hypot(p[:, 1], p[:, 2]), np.arctan2(p[:, 2], p[:, 1])
        which = np.argmin(np.stack([self.tyre(x, r, a), self.metal(p, x, r), self.disc(x, r)]), 0)
        color, rough, metal, high = np.empty((len(p), 3), np.float32), np.empty(len(p), np.float32), np.zeros(len(p), np.float32), np.zeros(len(p), np.float32)
        k = which == 0
        deep = (1 - self.lug(x, a)) * smooth(r, self.radius - 0.052, self.radius - 0.030)
        color[k], rough[k] = (0.024, 0.0235, 0.023), 0.88
        color *= np.where(k, 1 - 0.45 * deep, 1)[:, None]
        mud = np.clip(0.55 * deep + 0.25 * smooth(r, self.radius - 0.07, self.radius - 0.02), 0, 1) * k
        color += (np.array([0.095, 0.080, 0.062], np.float32) - color) * (mud * 0.55)[:, None]
        for at in (0.028, 0.070, 0.098): high += 0.0015 * np.clip(1.5 - np.abs(r - self.rim - at) / 0.0013, 0, 1) * k
        letters = (np.abs(r - self.rim - 0.050) < 0.012) & (np.sin(a * 2) > 0.5) & (np.sin(a * 80) * np.sin(a * 33 + 1) + 0.3 * np.sin(r * 700) > -0.1) & k
        high += 0.0012 * letters; color[letters] *= 1.35
        k = which == 1
        color[k], rough[k], metal[k] = (0.030, 0.030, 0.031), 0.52, 0.1
        for count, at, size, x0 in ((16, self.rim - 0.008, 0.0062, 0.10), (6, 0.085, 0.0095, 0.02)):
            tau = 2 * np.pi / count
            b = (a + tau / 2) % tau - tau / 2
            e = np.hypot(r * np.cos(b) - at, r * np.sin(b)) - size
            w = np.clip(0.5 - e / fine, 0, 1) * k * (x > x0) * (n[:, 0] > 0.6)
            color += (np.array([0.30, 0.29, 0.28], np.float32) - color) * w[:, None]; metal += (0.9 - metal) * w; rough += (0.38 - rough) * w
            high += 0.004 * smooth(-e, 0, 0.003) * k * (x > x0)
        k = which == 2
        color[k], rough[k], metal[k] = (0.35, 0.34, 0.33), 0.35, 1.0
        return dict(color=color, rough=rough, metal=metal, tint=np.zeros(len(p), np.float32), high=high)
