#!/usr/bin/env python3
"""Makes the lettering for every display, sign and menu.

    python3 -I tools/font/build.py

Takes Inter (SIL Open Font License 1.1, docs/licenses/Inter.txt) and writes render/font.vtex: for
every point of a letter's square, how far it is from the letter's edge, which stays sharp at any
size. render/font_widths.h says how wide each letter is. Needs numpy, scipy, Pillow and `squeeze`.
"""
import os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(HERE, '..', 'textures'))
import vtex

OUT = os.path.join(HERE, '..', '..', 'app', 'src', 'main', 'cpp', 'render')
PLAIN = os.environ.get('GEAR_PLAIN', '/home/claude/work/plain')
FONT = '/usr/share/fonts/opentype/inter/Inter-SemiBold.otf'
OTHER = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'   # for the few signs Inter lacks
EXTRA = ['\u00b0', '\u25b2', '\u25cf', '\u2191', '\u2193']        # 127 and up: degree, pointer, dot, arrows
COLUMNS, ROWS, CELL, EM, REACH, FINER = 16, 8, 64, 50.0, 7.0, 8  # cells; pixels to an em; how far the distance goes, in pixels


def main():
    chars = [chr(c) for c in range(32, 127)] + EXTRA
    sheet, widths = np.zeros((ROWS * CELL, COLUMNS * CELL), np.float32), []
    font, other = ImageFont.truetype(FONT, int(EM * FINER)), ImageFont.truetype(OTHER, int(EM * FINER * 0.82))
    cap = -font.getbbox('H', anchor='ls')[1] / (EM * FINER)
    for k, c in enumerate(chars):
        f = font if c in '\u00b0\u2191\u2193' or ord(c) < 127 else other
        n = CELL * FINER
        im = Image.new('L', (n, n), 0)
        w = f.getlength(c)
        # The letter stands in the middle of its cell, its foot a quarter of the way up.
        ImageDraw.Draw(im).text(((n - w) / 2, n * 0.73), c, font=f, fill=255, anchor='ls')
        a = np.asarray(im) > 127
        d = ndimage.distance_transform_edt(a) - ndimage.distance_transform_edt(~a) if a.any() else np.full(a.shape, -1e3)
        d = d.reshape(CELL, FINER, CELL, FINER).mean((1, 3)) / FINER
        sheet[k // COLUMNS * CELL:(k // COLUMNS + 1) * CELL, k % COLUMNS * CELL:(k % COLUMNS + 1) * CELL] = np.clip(0.5 + d / (2 * REACH), 0, 1)
        widths.append(w / (EM * FINER))
    levels, c = [], sheet
    for _ in range(5): levels.append(np.repeat(vtex.byte(c)[..., None], 4, 2)); levels[-1][..., 3] = 255; c = vtex.half(c)
    done = vtex.squeeze([(l, vtex.NUMBERS, 4) for l in levels])
    for folder, which, block in ((OUT, 0, 4), (PLAIN, 1, 1)):
        with open(os.path.join(folder, 'font.vtex'), 'wb') as f:
            f.write(struct.pack('<4s7i', b'VTEX', 1, 0, block, COLUMNS * CELL, ROWS * CELL, 1, len(levels)))
            for l in done: f.write(l[which])
    with open(os.path.join(OUT, 'font_widths.h'), 'w') as f:
        f.write('// Written by tools/font/build.py. Do not edit.\n#pragma once\n\nnamespace vern {\n\n')
        f.write('inline constexpr int kLetters = %d, kLetterColumns = %d, kLetterRows = %d;  // the first is a space; after the tilde: a degree sign, a pointer, a dot, arrows up and down\n' % (len(chars), COLUMNS, ROWS))
        f.write('inline constexpr float kLetterCell = %.5ff;   // width and height of a letter\'s square, in ems\n' % (CELL / EM))
        f.write('inline constexpr float kLetterFoot = %.5ff;   // from the bottom of the square up to the line the letters stand on\n' % (CELL * 0.27 / EM))
        f.write('inline constexpr float kCapHeight = %.5ff;\n' % cap)
        f.write('inline constexpr float kLetterWidth[kLetters] = {' + ', '.join('%.4ff' % w for w in widths) + '};\n\n}  // namespace vern\n')
    Image.fromarray(vtex.byte(sheet)).save('/home/claude/cc0/font.png') if os.path.isdir('/home/claude/cc0') else None
    print('%d letters, %.0f kB' % (len(chars), os.path.getsize(os.path.join(OUT, 'font.vtex')) / 1e3))


if __name__ == '__main__': main()
