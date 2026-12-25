#!/usr/bin/env python3
"""VeyAmux for PS5 - the UI's fonts and icons as one picture of distance fields.

    tools/bake_ui.py        assets/veyamux/{fonts,icons} -> title/assets/ui.png, title/assets/ui.bin,
                            app/ui_icons.h

Text and icons stay sharp at every size and can be outlined or made to glow from the same reading. ui.bin holds, for every
font, its line measures and its glyphs (little-endian floats, in ems); an icon is a glyph of the last font.
"""
import io, struct
from pathlib import Path
import cairosvg, cv2, numpy as np
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

root = Path(__file__).resolve().parent.parent; src = root/'assets/veyamux'; out = root/'title/assets'
EM, PAD, UP, W = 64, 9, 4, 4096           # em size in the atlas, room for the field, oversampling, width
latin = [chr(c) for c in list(range(32, 127))+list(range(0xA0, 0x180))]+list('–—‘’“”„…•·×→←↑↓≈✕△□○‹›')
cyr = [chr(c) for c in range(0x400, 0x460)]
fonts = [('body', 'Inter-Medium.otf', None), ('bold', 'Inter-Bold.otf', None), ('mono', 'DejaVuSansMono.ttf', None), ('monobold', 'DejaVuSansMono-Bold.ttf', None),
         ('capitals', 'Cinzel-Variable.ttf', 600), ('pixel', 'PressStart2P-Regular.ttf', None)]

def field(m):  # an antialiased mask at UP times the size -> 0..255, 128 on the edge
    m = np.pad(m, PAD*UP); a = (m > 127).astype(np.uint8)
    d = cv2.distanceTransform(a, cv2.DIST_L2, 5)-cv2.distanceTransform(1-a, cv2.DIST_L2, 5)
    h, w = d.shape; d = d[:h//UP*UP, :w//UP*UP].reshape(h//UP, UP, w//UP, UP).mean((1, 3))/UP
    return np.clip(128+d*(127/PAD), 0, 255).astype(np.uint8)
def up(n): return (n+UP-1)//UP*UP

cells, tables = [], []
for name, file, weight in fonts:
    f = ImageFont.truetype(str(src/'fonts'/file), EM*UP); cmap = TTFont(src/'fonts'/file).getBestCmap()
    if weight: f.set_variation_by_axes([weight])
    asc, desc = f.getmetrics(); glyphs = []
    for ch in latin+cyr:
        if ord(ch) not in cmap: continue
        x0, y0, x1, y1 = f.getbbox(ch, anchor='ls'); adv = f.getlength(ch)/(EM*UP)
        if x1 <= x0 or y1 <= y0: glyphs.append((ord(ch), None, 0, 0, 0, 0, adv)); continue
        x0 = x0//UP*UP; y0 = y0//UP*UP; w, h = up(x1-x0), up(y1-y0); im = Image.new('L', (w, h)); ImageDraw.Draw(im).text((-x0, -y0), ch, 255, font=f, anchor='ls')
        c = field(np.array(im)); cells.append(c); glyphs.append((ord(ch), len(cells)-1, x0/UP/EM-PAD/EM, y0/UP/EM-PAD/EM, c.shape[1]/EM, c.shape[0]/EM, adv))
    tables.append((name, asc/(EM*UP), desc/(EM*UP), glyphs))
icons = sorted(p.stem for p in (src/'icons').glob('*.svg') if not p.stem.startswith('logo')); glyphs = []
for i, n in enumerate(icons):
    png = cairosvg.svg2png(url=str(src/'icons'/f'{n}.svg'), output_width=96*UP, output_height=96*UP); a = np.array(Image.open(io.BytesIO(png)).convert('RGBA'))[..., 3]
    if n != 'play':                       # in the middle of its square, however it was drawn (play leans right, as it should)
        ys, xs = np.where(a > 127); a = np.roll(a, (round((a.shape[0]-1-ys.min()-ys.max())/2), round((a.shape[1]-1-xs.min()-xs.max())/2)), (0, 1))
    c = field(a); cells.append(c); glyphs.append((0xE000+i, len(cells)-1, -PAD/96, -PAD/96, c.shape[1]/96, c.shape[0]/96, 1.0))
tables.append(('icons', 0, 0, glyphs))
# shelves, tallest first
pos = {}; x = y = shelf = 0
for i in sorted(range(len(cells)), key=lambda i: -cells[i].shape[0]):
    h, w = cells[i].shape
    if x+w > W: x = 0; y += shelf; shelf = 0
    pos[i] = (x, y); x += w; shelf = max(shelf, h)
H = (y+shelf+15)//16*16; atlas = np.zeros((H, W), np.uint8)
for i, (x, y) in pos.items(): h, w = cells[i].shape; atlas[y:y+h, x:x+w] = cells[i]
out.mkdir(parents=True, exist_ok=True); cv2.imwrite(str(out/'ui.png'), atlas)
b = struct.pack('<4sfII', b'VUI1', PAD/EM, len(tables), 0)
for name, asc, desc, glyphs in tables:
    b += struct.pack('<ffII', asc, desc, len(glyphs), 0)
    for cp, i, ox, oy, w, h, adv in glyphs:
        u = (0, 0, 0, 0) if i is None else (pos[i][0]/W, pos[i][1]/H, (pos[i][0]+cells[i].shape[1])/W, (pos[i][1]+cells[i].shape[0])/H)
        b += struct.pack('<I9f', cp, *u, ox, oy, w, h, adv)
(out/'ui.bin').write_bytes(b)
(root/'app/ui_icons.h').write_text('// made by tools/bake_ui.py\n#pragma once\n#include <cstdint>\nnamespace icon {\n'+''.join(f'constexpr uint32_t {n.replace("-", "_")} = {0xE000+i:#x};\n' for i, n in enumerate(icons))+'}\n')
# the logos and the title's pictures keep their colours
for n in ('vice', 'code', 'inferno', 'retro'): cairosvg.svg2png(url=str(src/f'icons/logo-{n}.svg'), write_to=str(out/f'logo-{n}.png'), output_width=256, output_height=256)
print('atlas', W, H, 'glyphs', len(cells))
