#!/usr/bin/env python3
"""Generates src/panel_art.h: the printed legends of the EPS-M rack front panel, as 4-bit alpha
bitmaps, for the SDL front end.

Usage: python3 tools/make_panel_art.py

The buttons, the display and the drive keep the places they have in the EPS-16 Plus front end
(measured on a photo of an EPS-16 Plus rack: faceplate x 12..764, y 330..557 in photo pixels,
1870 x 515 "panel units" with the rack ears); the legends are set the way the EPS-M has them:
the button names in an oblique sans serif, upper and lower case, left aligned just over each
button (the keypad number on a line of its own above the name), the section names in bold, each
over a single orange rule (drawn by the front end), "Performance Sampler Module" over the right
end of the display. The faces are FreeSans (GNU FreeFont).
"""
import os
from PIL import Image, ImageDraw, ImageFont

FF = '/usr/share/fonts/truetype/freefont/'
# 'mg': Microgramma D Extended Bold (the user's own copy, not in the repository: personal use only),
# for "Performance Sampler Module" and the OEX-8's "Output Expander"; MICROGRAMMA = its path
MG = os.environ.get('MICROGRAMMA') or next((p for p in (
    os.path.expanduser('~/fonts/MicrogrammaDExtendedBold.otf'),
    os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'fonts', 'MicrogrammaDExtendedBold.otf'))
    if os.path.exists(p)), '')
if not os.path.exists(MG): print('warning: Microgramma D Extended Bold not found (MICROGRAMMA=path): FreeSans Bold instead')
FONTS = {'i': FF + 'FreeSansOblique.ttf', 'bi': FF + 'FreeSansBoldOblique.ttf', 'b': FF + 'FreeSansBold.ttf',
         'mg': MG if os.path.exists(MG) else FF + 'FreeSansBold.ttf'}
OUT = os.path.join(os.path.dirname(__file__), '..', 'src', 'panel_art.h')
RES = 2.25            # texels per panel unit

GREY, YELLOW, BLUE, SMALL = 0, 1, 2, 3
def PU(px): return 178 + (px - 12) * 2.237
def PV(py): return 155 + (py - 330) * 2.237
L = []   # (text, x, y, size, colour, anchor, face, tracking)
def lab(t, x, y, size=15, anchor='l', face='i', col=GREY, track=0.0):
    L.append((t, PU(x), PV(y), size, col, anchor, face, track))

def over(t, left, top, size=15, line=0, face='i'):
    """a button name over a button: left aligned at its left edge; line 0 = just over it"""
    lab(t, left + 1.0, top - 5.0 - line * 7.0, size, face=face)

# power, volume, headphone
over('Power', 35, 420); over('Headphone', 35, 497)
lab('Volume', 85, 415.0, 15, 'c')            # (centred over the slider, as on the EPS-M)
# the keypad (buttons 27 x 11.5 at x 120 / 147.5 / 175, rows at y 358 / 389.5 / 421 / 453)
cols = (120, 147.5, 175); rows = (358, 389.5, 421, 453)
names = (('Env 1', 'Env 2', 'Env 3'), ('Pitch', 'Filter', 'Amp'), ('LFO', 'Wave', 'Layer'))
for r in range(3):
    for k in range(3):
        over(str(r * 3 + k + 1), cols[k], rows[r], 13.5, 1, 'bi')   # (the numbers in bold)
        over(names[r][k], cols[k], rows[r])
over('Keybd', cols[0], rows[3], 15, 1); over('Range', cols[0], rows[3])
over('0', cols[1], rows[3], 13.5, 1, 'bi'); over('Track', cols[1], rows[3])
over('Sample', cols[2], rows[3])
# mode buttons (x = 257.5 + 27.5 i, top 454)
mx = lambda i: 257.5 + 27.5 * i
for i, t in ((0, 'Load'), (1, 'Cmd'), (2, 'Edit'), (4, 'Inst'), (6, 'MIDI'), (7, 'System')): over(t, mx(i), 454)
over('Seq', mx(5), 454, 15, 1); over('Song', mx(5), 454)
# instrument / track numbers over the LEDs (y 489), Loaded / Selected
for i in range(8): lab(str(i + 1), 270.5 + 27.5 * i, 481.0, 13.5, 'c', 'bi')
lab('Loaded', 262.5, 481.0, 15, 'r')
lab('Selected', 470.5, 481.0, 15, 'l')
# sequencer (buttons at y 358: Record 534, Stop 562.5, Play 591)
over('Record', 534, 358); over('Stop', 562.5, 358, 15, 1); over('Cont', 562.5, 358); over('Play', 591, 358)
# data entry
over('Cancel', 535, 501, 15, 1); over('No', 535, 501)
over('Enter', 590, 501, 15, 1); over('Yes', 590, 501)
# section names (bold, each over its rule)
lab('Sequencer', 534, 376.0, 15.5, 'l', 'b')
lab('Patch Selects', 120, 527.5, 15.5, 'l', 'b')
lab('Instrument · Tracks', 257.5, 527.5, 15.5, 'l', 'b')
lab('Data Entry', 535, 527.5, 15.5, 'l', 'b')
lab('SCSI Activity', 709.5, 345.0, 12.5, 'c')   # (under the SCSI LED over the floppy drive)
lab('Performance Sampler Module', 507.2, 351.5, 18.1, 'r', 'mg')   # (about half the display's width, ending with it, as on the EPS-M)

fonts = {}
def font(face, size):
    px = round(size * RES)
    if (face, px) not in fonts: fonts[(face, px)] = ImageFont.truetype(FONTS[face], px)
    return fonts[(face, px)]

alpha = bytearray()
entries = []
for (t, x, y, size, col, anchor, face, track) in L:
    f = font(face, size)
    asc, desc = f.getmetrics()
    tr = track * RES
    W0 = int(f.getlength(t) + tr * len(t)) + 12; H0 = asc + desc + 6
    im = Image.new('L', (W0, H0), 0)
    d = ImageDraw.Draw(im)
    cx = 4.0
    for ch in t:
        d.text((cx, 3), ch, font=f, fill=255)
        cx += f.getlength(ch) + tr
    bb = im.getbbox() or (0, 0, 1, 1)
    # keep the full line height (so that lines of one size share a baseline), trim the sides
    _, ct, _, cb = d.textbbox((4, 3), 'Hg', font=f)
    im = im.crop((max(0, bb[0] - 1), max(0, ct - 1), min(W0, bb[2] + 1), min(H0, cb + 1)))
    w, h = im.size
    px = list(im.tobytes())
    if len(px) % 2: px.append(0)
    off = len(alpha)
    for i in range(0, len(px), 2):
        alpha.append((px[i] >> 4) | (px[i + 1] & 0xf0))
    pw, ph = w / RES, h / RES
    x0 = x - pw / 2 if anchor == 'c' else x - pw if anchor == 'r' else x
    y0 = y - ph / 2
    entries.append((x0, y0, pw, ph, w, h, col, off))

with open(OUT, 'w') as o:
    o.write('// Generated by tools/make_panel_art.py - do not edit.\n')
    o.write('// Front panel legends (EPS-M), typeset in FreeSans, as 4-bit alpha.\n')
    o.write('#pragma once\n#include <cstdint>\n\n')
    o.write('struct PanelLegend { float x, y, w, h; uint16_t tw, th; uint8_t colour; uint32_t offset; };\n')
    o.write('static const PanelLegend PANEL_LEGENDS[] = {\n')
    for (x0, y0, pw, ph, w, h, col, off), item in zip(entries, L):
        o.write('    { %.1ff, %.1ff, %.2ff, %.2ff, %d, %d, %d, %d },   // %s\n' % (x0, y0, pw, ph, w, h, col, off,
                item[0].encode('ascii', 'backslashreplace').decode()))
    o.write('};\n\nstatic const uint8_t PANEL_LEGEND_ALPHA[] = {\n')
    for i in range(0, len(alpha), 24):
        o.write('    ' + ','.join('%d' % v for v in alpha[i:i + 24]) + ',\n')
    o.write('};\n')

# the OEX-8's printing for the OEX page: "Output Expander" (Microgramma), OUTPUT / INPUT and the
# output numbers (a Helvetica-like bold, capitals all of one size); 8-bit alpha, cropped to the ink
# (so that the height of a bitmap is the height of its capitals), at about twice the drawn size
OEX_ITEMS = [('TITLE', 'Output Expander', FONTS['mg'], 56), ('OUTPUT', 'OUTPUT', FONTS['b'], 36),
             ('INPUT', 'INPUT', FONTS['b'], 36)] + [('N%d' % n, str(n), FONTS['b'], 36) for n in range(1, 9)]
with open(os.path.join(os.path.dirname(__file__), '..', 'src', 'oex_title.h'), 'w') as o:
    o.write('// Generated by tools/make_panel_art.py - do not edit.\n// The OEX-8\'s printing (Output Expander, OUTPUT, INPUT, 1-8), 8-bit alpha.\n#pragma once\n#include <cstdint>\n\n')
    o.write('struct OexArt { int w, h; const uint8_t *alpha; };\n')
    names = []
    for key, t, fp, px in OEX_ITEMS:
        f = ImageFont.truetype(fp, px)
        im = Image.new('L', (int(f.getlength(t)) + px, px * 2), 0)
        ImageDraw.Draw(im).text((px // 4, px // 3), t, font=f, fill=255)
        im = im.crop(im.getbbox())
        w, h = im.size
        o.write('static const uint8_t OEX_%s_ALPHA[] = {\n' % key)
        b2 = im.tobytes()
        for i in range(0, len(b2), 32): o.write('    ' + ','.join('%d' % v for v in b2[i:i + 32]) + ',\n')
        o.write('};\n')
        names.append((key, w, h))
    o.write('enum { ' + ', '.join('OEX_ART_%s' % k for k, _, _ in names) + ', OEX_ART_N };\n')
    o.write('static const OexArt OEX_ART[] = {\n' + ''.join('    { %d, %d, OEX_%s_ALPHA },\n' % (w, h, k) for k, w, h in names) + '};\n')
print('%d legends, %d bytes -> %s' % (len(entries), len(alpha), OUT))
