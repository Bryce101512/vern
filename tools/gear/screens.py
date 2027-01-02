"""What the displays in vehicles show. Drawn here, in the style of a real one; the map is Raven City as it is built (citymap.cpp)."""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = '/usr/share/fonts/opentype/inter/Inter-SemiBold.otf'
DOTS = 2600          # pixels to a metre of screen
BACK, LINE, TEXT, DIM, GOOD, WARN = (9, 13, 18), (52, 74, 92), (214, 226, 232), (104, 132, 150), (70, 205, 120), (240, 160, 40)


def font(px): return ImageFont.truetype(FONT, max(6, int(px)))


def sheet(w, h):
    im = Image.new('RGB', (int(w * DOTS), int(h * DOTS)), BACK)
    return im, ImageDraw.Draw(im), im.size[0], im.size[1]


MAP = (60, -130, 800)   # the middle and the width of what the map shows, in metres; kMapX, kMapZ and kMapAcross in game/displays.h


def city(W, H, x=MAP[0], z=MAP[1], across=MAP[2]):
    """The town from above, north up: `across` metres wide."""
    a = np.asarray(Image.open(os.path.join(HERE, 'pictures', 'raven_city.png')))
    kind, tall = a[..., 0] // 40, a[..., 1] // 3
    pal = np.array([(0, 0, 0), (96, 112, 124), (17, 27, 27), (44, 56, 68), (20, 52, 92), (28, 36, 42)], np.float32)
    c = pal[kind]
    c += (kind == 3)[..., None] * np.minimum(tall, 60)[..., None] * 0.55
    edge = (kind == 3) & ((np.roll(kind, 1, 0) != 3) | (np.roll(kind, 1, 1) != 3) | (np.roll(kind, -1, 0) != 3) | (np.roll(kind, -1, 1) != 3))
    c[edge] = (92, 116, 134)
    im = Image.fromarray(c.clip(0, 255).astype(np.uint8))
    half = across / 2; down = half * H / W
    return im.crop((int(600 + x - half), int(600 + z - down), int(600 + x + half), int(600 + z + down))).resize((W, H), Image.LANCZOS)


def map_(w, h):
    im, d, W, H = sheet(w, h)
    im.paste(city(W, H))
    for k in range(1, 6): d.line([(W * k / 6, 0), (W * k / 6, H)], fill=(30, 44, 54)); d.line([(0, W * k / 6), (W, W * k / 6)], fill=(30, 44, 54))
    d.rectangle((0, 0, W, H * 0.115), fill=(14, 22, 30))
    return im


def above(d, x, y, s, turret=True):
    """The tank from above."""
    d.rounded_rectangle((x - s * 0.52, y - s, x + s * 0.52, y + s), s * 0.10, outline=GOOD, width=3)
    for k in (-1, 1): d.rounded_rectangle((x + k * s * 0.44 - s * 0.14, y - s * 0.96, x + k * s * 0.44 + s * 0.14, y + s * 0.96), s * 0.06, outline=DIM, width=2)
    if turret: d.polygon([(x - s * 0.12, y - s * 0.50), (x + s * 0.12, y - s * 0.50), (x + s * 0.36, y - s * 0.28), (x + s * 0.34, y + s * 0.55), (x - s * 0.34, y + s * 0.55), (x - s * 0.36, y - s * 0.28)], outline=GOOD, width=3)


def drive(w, h):
    """The game writes the speed on the left, and the armour and the heading on the right: its letters are sharper than a picture."""
    im, d, W, H = sheet(w, h)
    for x in (0.38, 0.66): d.line([(W * x, H * 0.08), (W * x, H * 0.92)], fill=LINE, width=2)
    above(d, W * 0.52, H * 0.50, H * 0.40)
    return im


def turret(w, h):
    """Which way the hull lies under the gun. The game draws the hull; the gun always points up here."""
    im, d, W, H = sheet(w, h)
    x, y, r = W * 0.34, H * 0.52, H * 0.42
    for k in range(36):
        a = np.pi * k / 18; q = r * (0.90 if k % 9 else 0.82) if k % 3 == 0 else r * 0.95
        d.line([(x + np.sin(a) * q, y - np.cos(a) * q), (x + np.sin(a) * r, y - np.cos(a) * r)], fill=TEXT if k % 9 == 0 else DIM, width=3 if k % 9 == 0 else 2)
    d.line([(W * 0.66, H * 0.08), (W * 0.66, H * 0.92)], fill=LINE, width=2)
    return im


def engine(w, h):
    im, d, W, H = sheet(w, h)
    for k, (name, v) in enumerate((('COOLANT', 0.55), ('GEARBOX', 0.48), ('HYDRAULICS', 0.74), ('CABIN AIR', 0.90))):
        y = H * (0.16 + 0.225 * k); d.text((W * 0.04, y), name, font=font(H * 0.10), fill=DIM, anchor='lm'); d.rectangle((W * 0.52, y - H * 0.045, W * 0.96, y + H * 0.045), outline=LINE); d.rectangle((W * 0.52 + 2, y - H * 0.045 + 2, W * (0.52 + 0.44 * v), y + H * 0.045 - 2), fill=GOOD)
    return im


def fire(w, h):
    """For the gunner: the game writes what is in the breech."""
    im, d, W, H = sheet(w, h)
    d.line([(W * 0.06, H * 0.27), (W * 0.94, H * 0.27)], fill=LINE, width=2)
    return im


def radio(w, h):
    im, d, W, H = sheet(w, h)
    d.text((W * 0.04, H * 0.30), 'NET 1   SECURE', font=font(H * 0.26), fill=DIM, anchor='lm'); d.text((W * 0.04, H * 0.68), '46.750', font=font(H * 0.44), fill=(90, 220, 235), anchor='lm')
    for k in range(5): d.rectangle((W * (0.72 + 0.05 * k), H * (0.80 - 0.10 * k), W * (0.755 + 0.05 * k), H * 0.86), fill=GOOD)
    return im


DRAWN = {'map': map_, 'drive': drive, 'turret': turret, 'engine': engine, 'fire': fire, 'radio': radio}


def draw(what, w, h, strength=0.62):
    """Linear colours. Screens are not as bright as the day."""
    return (np.asarray(DRAWN[what](w, h), np.float32) / 255) ** 2.2 * strength


if __name__ == '__main__':
    made = [DRAWN[n](*s) for n, s in (('drive', (0.34, 0.145)), ('map', (0.20, 0.13)), ('engine', (0.19, 0.11)), ('map', (0.24, 0.17)), ('turret', (0.26, 0.15)), ('fire', (0.24, 0.11)), ('radio', (0.15, 0.055)))]
    o = Image.new('RGB', (1900, 900), (90, 90, 90)); x = y = tall = 0
    for m in made:
        if x + m.size[0] > 1900: x, y, tall = 0, y + tall + 10, 0
        o.paste(m, (x, y)); x += m.size[0] + 10; tall = max(tall, m.size[1])
    o.save('/home/claude/cc0/screens.png')
