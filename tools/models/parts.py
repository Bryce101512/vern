"""What you can fit to a gun. Each sits on its own origin: a sight on the top of the rail, a suppressor on the muzzle,
a lamp, laser or grip on a surface below it (the rest hangs down)."""
import math
import numpy as np
import kit
from kit import Part, Look, fine, level, rect, circle, rounded, GUNMETAL, POLYMER, STEEL, RUBBER, GLOW, LENS, PAINT
from guns import GUN, GUN2, POLY, TAN, BARE, HOLE, RED, side, rail, loft

ALU = Look((0.040, 0.041, 0.044), GUNMETAL)


def clamp_(p, z0, z1, y=0.0):
    """Jaws that hold on to the rail."""
    p.box((-0.0135, y-0.0065, z0), (0.0135, y+0.006, z1), ALU, 0.0012)
    p.rod((0.0125, y-0.002, (z0+z1)/2), (0.0185, y-0.002, (z0+z1)/2), 0.0045, BARE.but(rgb=(0.14, 0.14, 0.145)), n=12, bevel=0.0008)


def lens_part(name, points, finish, z):
    p = Part(name); k = len(points); P = [(x, y, z) for x, y in points]
    p.raw(P, [(0, 0, 1)]*k, [(0, i, i+1) for i in range(1, k-1)], Look((1, 1, 1), finish)); return p


WINDOW = rounded(-0.0128, 0.0305, 0.0128, 0.0545, 0.0055, 4)


def dot_sight():
    """An open window with a red dot in it. Its line is 0.0435 up."""
    p = Part('PartDot', ao=0.03); clamp_(p, -0.022, 0.026)
    side(p, [(-0.030, 0.006), (0.034, 0.006), (0.036, 0.016), (0.030, 0.0275), (-0.026, 0.0275), (-0.032, 0.016)], 0.0150, ALU, 0.0022)
    p.prism(rounded(-0.0168, 0.0265, 0.0168, 0.0590, 0.0080, 4), -0.026, 0.024, ALU, 0.0012, holes=[WINDOW[::-1]], crease=40)
    p.prism(rounded(-0.0180, 0.0560, 0.0180, 0.0605, 0.002, 2), -0.030, 0.026, ALU, 0.0008)
    for z in (-0.006, 0.010): p.rod((0.0150, 0.019, z), (0.0175, 0.019, z), 0.0045, Look((0.02, 0.02, 0.02), RUBBER), n=12, bevel=0.0008)
    p.rod((-0.0150, 0.018, 0.004), (-0.0195, 0.018, 0.004), 0.0085, ALU, n=18, bevel=0.0012)
    return p


def holo_sight():
    """A box with a hood and a ring of light. Its line is 0.0435 up too."""
    p = Part('PartHolo', ao=0.03); clamp_(p, -0.036, 0.036)
    side(p, [(-0.046, 0.006), (0.046, 0.006), (0.048, 0.022), (0.040, 0.0270), (-0.040, 0.0270), (-0.048, 0.022)], 0.0190, TAN, 0.0025)
    W = rounded(-0.0150, 0.0290, 0.0150, 0.0580, 0.0025, 2)
    p.prism([(-0.0200, 0.0255), (0.0200, 0.0255), (0.0200, 0.0580), (0.0165, 0.0620), (-0.0165, 0.0620), (-0.0200, 0.0580)], -0.030, 0.018, ALU, 0.0014, holes=[W[::-1]])
    for s in (-1, 1): side(p, [(0.018, 0.026), (0.044, 0.026), (0.038, 0.034), (0.018, 0.050)], 0.0011, ALU, 0.0006, x=s*0.0186)
    for y in (0.012, 0.020): p.box((-0.0100, y-0.0025, 0.0455), (-0.0020, y+0.0025, 0.0490), POLY, 0.0008); p.box((0.0020, y-0.0025, 0.0455), (0.0100, y+0.0025, 0.0490), POLY, 0.0008)
    return p


def scope():
    """Four times larger. Its line is 0.0435 up; you look into the end at +0.085."""
    p = Part('PartScope', ao=0.04)
    with p.at((0, 0.0435, 0)):
        p.lathe([(0.0162, 0.0830), (0.0200, 0.0845), (0.0215, 0.0820), (0.0215, 0.0560), (0.0195, 0.0530), (0.0195, 0.0500), (0.0160, 0.0400), (0.0152, 0.0380), (0.0152, -0.0420), (0.0165, -0.0500), (0.0225, -0.0720), (0.0230, -0.0750), (0.0230, -0.1120), (0.0215, -0.1135), (0.0200, -0.1120), (0.0200, -0.0980)][::-1], ALU, 30, wear=0.4)
        p.lathe([(0.0200, -0.0980), (0.0120, -0.0995), (0, -0.1000)][::-1], Look((0.030, 0.018, 0.050), LENS), 30, crease=80)
        p.lathe([(0.0165, 0.0800), (0.0162, 0.0830)], HOLE, 30); p.lathe([(0, 0.0790), (0.0170, 0.0790)], HOLE, 30)
        if fine():
            for k in range(20): a = 2*math.pi*k/20; p.rod((0.0213*math.cos(a), 0.0213*math.sin(a), 0.060), (0.0213*math.cos(a), 0.0213*math.sin(a), 0.078), 0.0011, GUN2, n=5)
        # Knobs on top and at the right.
        p.rod((0, 0.012, 0.0), (0, 0.0300, 0.0), 0.0115, ALU, n=20, bevel=0.0015); p.rod((0.012, 0, 0.0), (0.0290, 0, 0.0), 0.0115, ALU, n=20, bevel=0.0015)
        p.rod((-0.010, 0, 0.0), (-0.0250, 0, 0.0), 0.0125, ALU, n=20, bevel=0.0015)
        if fine():
            for k in range(14):
                a = 2*math.pi*k/14; c, s = 0.0116*math.cos(a), 0.0116*math.sin(a)
                p.box((c-0.0007, 0.018, s-0.0007), (c+0.0007, 0.0285, s+0.0007), GUN2, 0); p.box((0.018, c-0.0007, s-0.0007), (0.0275, c+0.0007, s+0.0007), GUN2, 0)
    for z in (-0.028, 0.030):   # rings on the rail
        with p.at((0, 0.0435, 0)): p.lathe([(0.0152, z-0.008), (0.0185, z-0.0075), (0.0185, z+0.0075), (0.0152, z+0.008)], ALU, 26, wear=0.5)
        p.box((-0.0105, 0.004, z-0.0075), (0.0105, 0.0300, z+0.0075), ALU, 0.0012); clamp_(p, z-0.0085, z+0.0085)
        for s in (-1, 1): p.box((s*0.0195-0.0030, 0.0400, z-0.006), (s*0.0195+0.0030, 0.0470, z+0.006), ALU, 0.0008)
    return p


def suppressor():
    p = Part('PartSuppressor', ao=0.03)
    with p.at((0, 0, 0), ((0, 1, 0), math.pi)):
        p.lathe([(0.0128, -0.028), (0.0165, -0.0265), (0.0165, -0.012), (0.0190, -0.006), (0.0195, -0.004), (0.0195, 0.020), (0.0188, 0.021), (0.0188, 0.0235), (0.0195, 0.0245), (0.0195, 0.138), (0.0188, 0.139), (0.0188, 0.1415), (0.0195, 0.1425), (0.0195, 0.158), (0.0180, 0.160), (0.0060, 0.160), (0.0055, 0.158), (0.0055, 0.110), (0, 0.110)], [GUN]*15 + [HOLE]*3, 26, wear=0.45)
        if fine():
            for k in range(8):
                a = 2*math.pi*k/8; p.rod((0.0135*math.cos(a), 0.0135*math.sin(a), 0.1595), (0.0135*math.cos(a), 0.0135*math.sin(a), 0.1604), 0.0018, HOLE, n=8)
                p.box((0.0195*math.cos(a)-0.0012, 0.0195*math.sin(a)-0.0012, 0.0005), (0.0195*math.cos(a)+0.0012, 0.0195*math.sin(a)+0.0012, 0.0165), GUN2, 0.0005)
    return p


def grip():
    """Hangs below the fore-end."""
    p = Part('PartGrip', ao=0.03); p.box((-0.0130, -0.0100, -0.0260), (0.0130, 0.0015, 0.0260), POLY, 0.0018)
    loft(p, [(0, -0.006, 0.000, 0.0140, 0.0190, 0), (0, -0.018, 0.001, 0.0150, 0.0165, 0.04), (0, -0.040, 0.003, 0.0150, 0.0160, 0.06), (0, -0.062, 0.005, 0.0152, 0.0170, 0.06), (0, -0.084, 0.006, 0.0160, 0.0185, 0.04), (0, -0.092, 0.006, 0.0150, 0.0175, 0), (0, -0.095, 0.006, 0.0120, 0.0140, 0)], TAN, 18, 2.6)
    if fine():
        for k in range(7):
            for s in (-1, 1): p.box((s*0.0150-0.0006, -0.0285-0.0080*k, -0.0085), (s*0.0150+0.0006, -0.0250-0.0080*k, 0.0120), POLY, 0.0005)
    return p


def light():
    """Shines along -Z from (0, -0.0170, -0.062)."""
    p = Part('PartLight', ao=0.025); p.box((-0.0095, -0.0075, -0.0160), (0.0095, 0.0010, 0.0200), ALU, 0.0012)
    with p.at((0, -0.0170, 0), ((0, 1, 0), math.pi)):
        p.lathe([(0, -0.060), (0.0100, -0.060), (0.0115, -0.058), (0.0115, -0.040), (0.0108, -0.039), (0.0108, 0.024), (0.0120, 0.027), (0.0155, 0.042), (0.0160, 0.044), (0.0160, 0.060), (0.0150, 0.062), (0.0138, 0.061)], ALU, 24, wear=0.45)
        p.lathe([(0.0138, 0.061), (0.0130, 0.054), (0.0050, 0.046), (0, 0.045)], Look((0.62, 0.62, 0.60), LENS), 24)
        if fine():
            for k in range(6): a = 2*math.pi*k/6; p.box((0.0158*math.cos(a)-0.0014, 0.0158*math.sin(a)-0.0014, 0.046), (0.0158*math.cos(a)+0.0014, 0.0158*math.sin(a)+0.0014, 0.0605), ALU, 0.0006)
            for k in range(5): p.lathe([(0.0110, -0.008+0.006*k), (0.0114, -0.0070+0.006*k), (0.0114, -0.0050+0.006*k), (0.0110, -0.004+0.006*k)], GUN2, 20)
    p.rod((0, -0.0170, 0.0595), (0, -0.0170, 0.0630), 0.0070, Look((0.02, 0.02, 0.02), RUBBER), n=14, bevel=0.0012)
    return p


def laser():
    """Shines along -Z from (0, -0.0130, -0.034)."""
    p = Part('PartLaser', ao=0.025); p.box((-0.0095, -0.0060, -0.0160), (0.0095, 0.0010, 0.0160), ALU, 0.0012)
    side(p, [(-0.032, -0.0050), (0.030, -0.0050), (0.034, -0.0085), (0.034, -0.0205), (0.029, -0.0240), (-0.032, -0.0240)], 0.0130, TAN, 0.0022)
    with p.at((0, -0.0130, -0.0320), ((0, 1, 0), math.pi)):
        p.lathe([(0.0062, 0.0), (0.0062, 0.0020), (0.0045, 0.0022), (0.0042, 0.0005)], ALU, 16); p.lathe([(0.0042, 0.0005), (0, 0.0003)], Look((0.25, 0.015, 0.012), LENS), 16)
    p.rod((0, -0.0130, 0.0335), (0, -0.0130, 0.0365), 0.0055, Look((0.02, 0.02, 0.02), RUBBER), n=12, bevel=0.001)
    for s in (-1, 1): p.rod((s*0.0125, -0.0160, -0.014), (s*0.0138, -0.0160, -0.014), 0.0026, BARE, n=8)
    return p


def beam():
    """One metre of light along -Z, stretched by the game."""
    p = Part('LaserGlass'); n = 6; r = 1.0; a = [2*math.pi*i/n for i in range(n+1)]
    P = [(r*math.cos(t), r*math.sin(t), z) for z in (0, -1) for t in a]; N = [(math.cos(t), math.sin(t), 0) for z in (0, 1) for t in a]; T = []
    for i in range(n): T += [(i, i+1, n+2+i), (i, n+2+i, n+1+i)]
    p.raw(P, N, T, Look((1, 1, 1), kit.BEAM)); return p


def make():
    return [dot_sight(), holo_sight(), scope(), suppressor(), grip(), light(), laser(), lens_part('PartDotGlass', WINDOW, kit.RETICLE, -0.010),
            lens_part('PartHoloGlass', rounded(-0.0150, 0.0290, 0.0150, 0.0580, 0.0025, 2), kit.HOLOGRAM, -0.016), lens_part('PartScopeGlass', circle(0.0165, 28), kit.EYEPIECE, 0), beam()]


TOGETHER = [['PartDot'], ['PartHolo'], ['PartScope'], ['PartSuppressor'], ['PartGrip'], ['PartLight'], ['PartLaser'], ['PartDotGlass'], ['PartHoloGlass'], ['PartScopeGlass'], ['LaserGlass']]
