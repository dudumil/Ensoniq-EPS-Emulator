#!/usr/bin/env python3
"""EPS-16 PLUS memory mod: the two J2 boards (2 MB in OTIS bank 0), as netlists.

  python3 boards.py <out dir>

writes, for each model ("sram", "dram"):
  <model>.net        KiCad netlist (Pcbnew: File > Import > Netlist), THT footprints
  <model>-bom.csv    parts list
  <model>-*.svg      schematic sheets (net-label style: a pin's wire ends in its net's name;
                     the same name = the same net)
and checks every net (no pin used twice, no net with one pin, power on every chip).

J2 (main board "NON VOLATILE MEMORY EXPANSION", schematic 4010013501 rev G, sheet 1) as read from
the drawing. Pins drawn as stubs with a dot are taken as ground and pin 1 as +5 V: CHECK THEM WITH
A METER ON YOUR BOARD before plugging anything in.
"""
import csv, os, sys, uuid
from collections import defaultdict
from html import escape

J2 = {
    1: '+5V', 2: 'GND', 3: 'DA5', 4: 'DA17', 5: 'GND', 6: 'DA4', 7: 'DA16', 8: 'GND', 9: 'DA7',
    10: 'DA19', 11: 'DA18', 12: 'DA6', 13: '~UGWE', 14: 'MA0', 15: 'MA2', 16: 'MA1', 17: 'MA3',
    18: 'GND', 19: 'MA8', 20: 'MA4', 21: '~URD', 22: '~LRD', 23: 'D0', 24: '~CAS0', 25: 'MA9',
    26: '~DTACK', 27: '~EXTCS2', 28: 'MA10', 29: 'DA13', 30: 'DA9', 31: 'DA8', 32: 'DA12',
    33: '~LGWE', 34: 'DA11', 35: '~RAS', 36: 'DA15', 37: 'GND', 38: 'DA14', 39: 'GND', 40: 'MA5',
    41: '~RES', 42: 'DA10', 43: 'GND', 44: 'MA6', 45: 'GND', 46: 'MA7', 47: 'NC', 48: 'NC',
    49: '+VD', 50: '+VA',
}
J2_UNUSED = {'~URD', '~LRD', 'D0', '~DTACK', '~EXTCS2', '~RES', 'NC', '+VD', '+VA'}

# ------------------------------------------------------------------ part types: pin -> name
def p573():   # 74xx573 octal D latch (LE high = transparent)
    d = {1: '~OE', 10: 'GND', 11: 'LE', 20: 'VCC'}
    for i in range(8):
        d[2 + i] = 'D%d' % i
        d[19 - i] = 'Q%d' % i
    return d

def p244():
    d = {1: '~1OE', 19: '~2OE', 10: 'GND', 20: 'VCC'}
    for i, (a, y) in enumerate(((2, 18), (4, 16), (6, 14), (8, 12))):
        d[a] = '1A%d' % (i + 1); d[y] = '1Y%d' % (i + 1)
    for i, (a, y) in enumerate(((11, 9), (13, 7), (15, 5), (17, 3))):
        d[a] = '2A%d' % (i + 1); d[y] = '2Y%d' % (i + 1)
    return d

P139 = {1: '~1G', 2: '1A', 3: '1B', 4: '~1Y0', 5: '~1Y1', 6: '~1Y2', 7: '~1Y3', 8: 'GND',
        9: '~2Y3', 10: '~2Y2', 11: '~2Y1', 12: '~2Y0', 13: '2B', 14: '2A', 15: '~2G', 16: 'VCC'}
P32 = {1: '1A', 2: '1B', 3: '1Y', 4: '2A', 5: '2B', 6: '2Y', 7: 'GND', 8: '3Y', 9: '3A', 10: '3B',
       11: '4Y', 12: '4A', 13: '4B', 14: 'VCC'}
P10 = {1: '1A', 2: '1B', 13: '1C', 12: '1Y', 3: '2A', 4: '2B', 5: '2C', 6: '2Y', 9: '3A', 10: '3B',
       11: '3C', 8: '3Y', 7: 'GND', 14: 'VCC'}
# 512K x 8 SRAM, JEDEC DIP-32 (AS6C4008, 628512)
P4008 = {1: 'A18', 2: 'A16', 3: 'A14', 4: 'A12', 5: 'A7', 6: 'A6', 7: 'A5', 8: 'A4', 9: 'A3',
         10: 'A2', 11: 'A1', 12: 'A0', 13: 'DQ0', 14: 'DQ1', 15: 'DQ2', 16: 'VSS', 17: 'DQ3',
         18: 'DQ4', 19: 'DQ5', 20: 'DQ6', 21: 'DQ7', 22: '~CE', 23: 'A10', 24: '~OE', 25: 'A11',
         26: 'A9', 27: 'A8', 28: 'A13', 29: '~WE', 30: 'A17', 31: 'A15', 32: 'VCC'}
# 256K x 4 DRAM, DIP-20 (KM44C256, MSM514256, HY514256, TMS44C256, uPD424256C)
PDRAM = {1: 'DQ1', 2: 'DQ2', 3: '~WE', 4: '~RAS', 5: 'NC', 6: 'A0', 7: 'A1', 8: 'A2', 9: 'A3',
         10: 'VCC', 11: 'A4', 12: 'A5', 13: 'A6', 14: 'A7', 15: 'A8', 16: '~OE', 17: '~CAS',
         18: 'DQ3', 19: 'DQ4', 20: 'VSS'}
P4116 = {i: ('R%d.%s' % (i if i <= 8 else 17 - i, 'a' if i <= 8 else 'b')) for i in range(1, 17)}

FP = {
    'dip14': 'Package_DIP:DIP-14_W7.62mm_Socket', 'dip16': 'Package_DIP:DIP-16_W7.62mm_Socket',
    'dip20': 'Package_DIP:DIP-20_W7.62mm_Socket', 'dip32w': 'Package_DIP:DIP-32_W15.24mm_Socket',
    'rn16': 'Package_DIP:DIP-16_W7.62mm',
    'j2': 'Connector_PinSocket_2.54mm:PinSocket_2x25_P2.54mm_Vertical',
    'r': 'Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal',
    'c': 'Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm',
    'cp': 'Capacitor_THT:CP_Radial_D5.0mm_P2.00mm',
}


class Board:
    def __init__(self, name, title):
        self.name, self.title = name, title
        self.parts = {}            # ref -> dict(value, fp, pins{num: name}, desc)
        self.conn = {}             # (ref, pin) -> net
        self.sheet = {}            # ref -> sheet number (drawing)

    def part(self, ref, value, fp, pins, desc='', sheet=1):
        self.parts[ref] = dict(value=value, fp=FP[fp], pins=pins, desc=desc)
        self.sheet[ref] = sheet

    def c(self, ref, pin, net):
        pins = self.parts[ref]['pins']
        if not isinstance(pin, int):           # by pin name
            nums = [n for n, s in pins.items() if s == pin]
            assert len(nums) == 1, (ref, pin)
            pin = nums[0]
        key = (ref, pin)
        assert key not in self.conn or self.conn[key] == net, ('pin used twice', key, self.conn.get(key), net)
        self.conn[key] = net

    def power(self, ref, gnd='GND', vcc='VCC'):
        self.c(ref, gnd, 'GND'); self.c(ref, vcc, '+5V')

    def check(self):
        nets = defaultdict(list)
        for k, n in self.conn.items():
            nets[n].append(k)
        bad = [n for n, ks in nets.items() if len(ks) < 2 and not n.startswith('NC_')]
        assert not bad, ('nets with one pin', self.name, bad)
        for ref, p in self.parts.items():
            if ref.startswith(('U', 'RN')) and not ref.startswith('RN'):
                for num, s in p['pins'].items():
                    if s in ('VCC', 'GND', 'VSS'):
                        assert (ref, num) in self.conn, ('power not connected', ref, s)
        return nets

    # ------------------------------------------------------------------ outputs
    def kicad_net(self, path):
        nets = self.check()
        L = ['(export (version "E")',
             '  (design (source "boards.py") (tool "boards.py (EPS-16 PLUS memory mod)"))',
             '  (components']
        for ref in sorted(self.parts, key=sortkey):
            p = self.parts[ref]
            L.append('    (comp (ref "%s") (value "%s") (footprint "%s") (description "%s")'
                     ' (libsource (lib "memmod") (part "%s") (description ""))'
                     ' (sheetpath (names "/") (tstamps "/")) (tstamps "%s"))'
                     % (ref, p['value'], p['fp'], p['desc'], p['value'], uuid.uuid5(uuid.NAMESPACE_DNS, self.name + ref)))
        L.append('  )')
        L.append('  (nets')
        for code, n in enumerate(sorted(nets, key=netkey), 1):
            nodes = ' '.join('(node (ref "%s") (pin "%d") (pinfunction "%s"))' % (r, pn, self.parts[r]['pins'].get(pn, ''))
                             for r, pn in sorted(nets[n], key=lambda k: (sortkey(k[0]), k[1])))
            L.append('    (net (code "%d") (name "%s") %s)' % (code, n, nodes))
        L.append('  )')
        L.append(')')
        open(path, 'w').write('\n'.join(L) + '\n')

    def bom(self, path):
        groups = defaultdict(list)
        for ref, p in self.parts.items():
            d = 'ceramic, one next to each chip' if p['desc'].startswith('ceramic') else p['desc'].split(',')[0]
            groups[(p['value'], p['fp'], d)].append(ref)
        with open(path, 'w', newline='') as f:
            w = csv.writer(f)
            w.writerow(['Qty', 'Refs', 'Value', 'Description', 'Footprint'])
            for (v, fp, d), refs in sorted(groups.items(), key=lambda g: sortkey(sorted(g[1], key=sortkey)[0])):
                refs = sorted(refs, key=sortkey)
                w.writerow([len(refs), ' '.join(refs), v, d, fp])
        return groups


def sortkey(ref):
    import re
    m = re.match(r'([A-Z]+)(\d+)', ref)
    return (m.group(1), int(m.group(2))) if m else (ref, 0)

def netkey(n):
    import re
    return [int(t) if t.isdigit() else t for t in re.split(r'(\d+)', n)]


def connector(b):
    b.part('J1', 'J2 plug 2x25', 'j2', dict(J2), 'to main board J2 (check gender / pin 1 / odd-even rows)')
    for pin, s in J2.items():
        if s in J2_UNUSED:
            continue
        b.c('J1', pin, s)
    # unused J2 pins are left open on purpose (FlashBank signals)


def decoupling(b, refs, start, bulk):
    n = start
    for r in refs:
        b.part('C%d' % n, '100n', 'c', {1: '1', 2: '2'}, 'ceramic, one next to each chip (' + r + ')', sheet=0)
        b.c('C%d' % n, 1, '+5V'); b.c('C%d' % n, 2, 'GND'); n += 1
    for _ in range(bulk):
        b.part('C%d' % n, '10u', 'cp', {1: '+', 2: '-'}, 'electrolytic/tantalum 16 V', sheet=0)
        b.c('C%d' % n, 1, '+5V'); b.c('C%d' % n, 2, 'GND'); n += 1


# ================================================================== model 1: SRAM
def sram():
    b = Board('sram', 'J2 board, SRAM model: 4x AS6C4008 (512K x 8)')
    connector(b)
    # address latches: row on ~RAS (latched when RAS falls), column on ~CAS0
    b.part('U1', '74ACT573', 'dip20', p573(), 'row latch MA0-7 (LE = ~RAS)')
    b.part('U2', '74ACT573', 'dip20', p573(), 'row latch MA8 (LE = ~RAS)')
    b.part('U3', '74ACT573', 'dip20', p573(), 'column latch MA0-7 (LE = ~CAS0)')
    b.part('U4', '74ACT573', 'dip20', p573(), 'column latch MA8 (LE = ~CAS0)')
    for u, le, pre, bits in (('U1', '~RAS', 'R', range(8)), ('U2', '~RAS', 'R', [8]),
                             ('U3', '~CAS0', 'C', range(8)), ('U4', '~CAS0', 'C', [8])):
        b.power(u); b.c(u, '~OE', 'GND'); b.c(u, 'LE', le)
        for i, bit in enumerate(bits):
            b.c(u, 'D%d' % i, 'MA%d' % bit); b.c(u, 'Q%d' % i, '%sA%d' % (pre, bit))
        for i in range(len(bits), 8):
            b.c(u, 'D%d' % i, 'GND'); b.c(u, 'Q%d' % i, 'NC_%s_Q%d' % (u, i))
    # chip enables: one pair per MA10 half, only while ~RAS is low
    b.part('U5', '74ACT139', 'dip16', P139, 'chip enable: MA10 with ~RAS')
    b.power('U5')
    b.c('U5', '~1G', '~RAS'); b.c('U5', '1A', 'MA10'); b.c('U5', '1B', 'GND')
    b.c('U5', '~1Y0', '~CE0'); b.c('U5', '~1Y1', '~CE1')
    b.c('U5', '~1Y2', 'NC_U5_1Y2'); b.c('U5', '~1Y3', 'NC_U5_1Y3')
    b.c('U5', '~2G', '+5V'); b.c('U5', '2A', 'GND'); b.c('U5', '2B', 'GND')
    for y in ('~2Y0', '~2Y1', '~2Y2', '~2Y3'):
        b.c('U5', y, 'NC_U5_' + y[1:])
    # writes only while ~CAS0 is low (the column address is latched by then)
    b.part('U6', '74ACT32', 'dip14', P32, 'write strobes: ~xGWE OR ~CAS0')
    b.power('U6')
    b.c('U6', '1A', '~UGWE'); b.c('U6', '1B', '~CAS0'); b.c('U6', '1Y', '~WEU')
    b.c('U6', '2A', '~LGWE'); b.c('U6', '2B', '~CAS0'); b.c('U6', '2Y', '~WEL')
    for g in '34':
        b.c('U6', g + 'A', 'GND'); b.c('U6', g + 'B', 'GND'); b.c('U6', g + 'Y', 'NC_U6_%sY' % g)
    # output enable: ~CAS0 low and no write strobe
    b.part('U7', '74ACT10', 'dip14', P10, 'output enable: NAND(CAS0, ~UGWE, ~LGWE)')
    b.power('U7')
    for x in 'ABC':
        b.c('U7', '1' + x, '~CAS0')
    b.c('U7', '1Y', 'CAS0')
    b.c('U7', '2A', 'CAS0'); b.c('U7', '2B', '~UGWE'); b.c('U7', '2C', '~LGWE'); b.c('U7', '2Y', '~OE')
    for x in 'ABC':
        b.c('U7', '3' + x, 'GND')
    b.c('U7', '3Y', 'NC_U7_3Y')
    # the SRAMs: U8/U9 = MA10 0, U10/U11 = MA10 1; U8/U10 upper byte (DA12-19), U9/U11 lower (DA4-11)
    for u, ce, upper in (('U8', '~CE0', 1), ('U9', '~CE0', 0), ('U10', '~CE1', 1), ('U11', '~CE1', 0)):
        b.part(u, 'AS6C4008-55PCN', 'dip32w', P4008,
               '512K x 8 SRAM 55 ns (DIP-32), %s byte, MA10=%d' % ('upper' if upper else 'lower', ce[-1] == '1'))
        b.c(u, 'VSS', 'GND'); b.c(u, 'VCC', '+5V')
        for i in range(9):
            b.c(u, 'A%d' % i, 'CA%d' % i)            # column
            b.c(u, 'A%d' % (9 + i), 'RA%d' % i)      # row
        b.c(u, 'A18', 'MA9')
        b.c(u, '~CE', ce); b.c(u, '~OE', '~OE'); b.c(u, '~WE', '~WEU' if upper else '~WEL')
        base = 12 if upper else 4
        for i in range(8):
            b.c(u, 'DQ%d' % i, 'DA%d' % (base + i))
    decoupling(b, ['U%d' % i for i in range(1, 12)], 1, 2)
    return b


# ================================================================== model 2: DRAM
def dram():
    b = Board('dram', 'J2 board, DRAM model: 16x 256K x 4 (4 rows, like the main board and ME-16)')
    connector(b)
    # buffers: the board adds 16 loads to MA/RAS/WE (32 with the main board and the ME-16);
    # every control and address line goes through the same buffer so their timing stays relative
    b.part('U1', '74ACT244', 'dip20', p244(), 'buffer MA0-7')
    b.part('U2', '74ACT244', 'dip20', p244(), 'buffer MA8-10 ~RAS ~CAS0 ~UGWE ~LGWE')
    ins = ['MA%d' % i for i in range(11)] + ['~RAS', '~CAS0', '~UGWE', '~LGWE']
    chans = [('U1', g, k) for g in '12' for k in '1234'] + [('U2', g, k) for g in '12' for k in '1234']
    b.part('RN1', '4116R-1-220', 'rn16', P4116, '8x 22 ohm isolated network (series terminations)')
    b.part('RN2', '4116R-1-220', 'rn16', P4116, '8x 22 ohm isolated network (series terminations)')
    for u in ('U1', 'U2'):
        b.power(u); b.c(u, '~1OE', 'GND'); b.c(u, '~2OE', 'GND')
    for idx, (u, g, k) in enumerate(chans):
        rn, r = ('RN1', idx + 1) if idx < 8 else ('RN2', idx - 7)
        if idx < len(ins):
            s = ins[idx]
            b.c(u, '%sA%s' % (g, k), s)
            b.c(u, '%sY%s' % (g, k), '%s_buf' % s)
            b.c(rn, r, '%s_buf' % s)
            b.c(rn, 17 - r, 'B' + s if not s.startswith('~') else '~B' + s[1:])
        else:
            b.c(u, '%sA%s' % (g, k), 'GND'); b.c(u, '%sY%s' % (g, k), 'NC_%s_%sY%s' % (u, g, k))
            b.c(rn, r, 'NC_%s_%da' % (rn, r)); b.c(rn, 17 - r, 'NC_%s_%db' % (rn, r))
    # CAS of the 4 rows: MA9/MA10 decoded with CAS0, as U9/A does for bank 1 with CAS1
    b.part('U3', '74F139', 'dip16', P139, 'row CAS decoder (74F/74ALS/74LS139)')
    b.power('U3')
    b.c('U3', '~1G', '~BCAS0'); b.c('U3', '1A', 'BMA9'); b.c('U3', '1B', 'BMA10')
    b.c('U3', '~2G', '+5V'); b.c('U3', '2A', 'GND'); b.c('U3', '2B', 'GND')
    for y in ('~2Y0', '~2Y1', '~2Y2', '~2Y3'):
        b.c('U3', y, 'NC_U3_' + y[1:])
    for r in range(4):
        b.c('U3', '~1Y%d' % r, '~CASD%d' % r)
        b.part('R%d' % (r + 1), '22', 'r', {1: '1', 2: '2'}, 'series resistor, row %d CAS' % r)
        b.c('R%d' % (r + 1), 1, '~CASD%d' % r); b.c('R%d' % (r + 1), 2, '~CASR%d' % r)
    # the DRAMs: U4 + 4*row + nibble; nibbles: DA4-7, DA8-11 (lower, ~LGWE), DA12-15, DA16-19 (upper)
    for row in range(4):
        for nib in range(4):
            u = 'U%d' % (4 + 4 * row + nib)
            base = 4 + 4 * nib
            b.part(u, 'KM44C256-70', 'dip20', PDRAM,
                   '256K x 4 DRAM 70 ns or faster (DIP-20), row %d, DA%d-%d' % (row, base, base + 3), sheet=2)
            b.c(u, 'VSS', 'GND'); b.c(u, 'VCC', '+5V')
            for i in range(9):
                b.c(u, 'A%d' % i, 'BMA%d' % i)
            b.c(u, '~RAS', '~BRAS'); b.c(u, '~CAS', '~CASR%d' % row); b.c(u, '~OE', '~CASR%d' % row)
            b.c(u, '~WE', '~BUGWE' if nib >= 2 else '~BLGWE')
            b.c(u, 'NC', 'NC_%s_5' % u)
            b.c(u, 'DQ1', 'DA%d' % (base + 3)); b.c(u, 'DQ2', 'DA%d' % (base + 2))
            b.c(u, 'DQ3', 'DA%d' % (base + 1)); b.c(u, 'DQ4', 'DA%d' % base)
    decoupling(b, ['U%d' % i for i in range(1, 20)], 1, 3)
    return b


# ================================================================== drawing (net-label style)
PITCH = 15
def draw_part(ref, p, conn, x, y):
    pins = sorted(p['pins'])
    n = len(pins)
    if n <= 2:
        return '', 0, 0
    left = pins[:(n + 1) // 2]
    right = list(reversed(pins[(n + 1) // 2:]))
    if ref.startswith('J'):
        left = [q for q in pins if q % 2 == 1]
        right = [q for q in pins if q % 2 == 0]
    rows = max(len(left), len(right))
    w, h = 120, rows * PITCH + 34
    s = ['<g font-family="DejaVu Sans Mono, monospace" font-size="9">']
    s.append('<rect x="%d" y="%d" width="%d" height="%d" fill="#fffef6" stroke="#222" stroke-width="1.4"/>' % (x, y, w, h))
    s.append('<text x="%d" y="%d" font-size="11" font-weight="bold" text-anchor="middle">%s</text>' % (x + w / 2, y + 13, escape(ref)))
    s.append('<text x="%d" y="%d" font-size="8.5" text-anchor="middle" fill="#444">%s</text>' % (x + w / 2, y + 24, escape(p['value'])))
    for side, lst in ((0, left), (1, right)):
        for i, pn in enumerate(lst):
            py = y + 36 + i * PITCH
            name = p['pins'][pn]
            net = conn.get((ref, pn))
            ov = name.startswith('~')
            nm = name[1:] if ov else name
            if side == 0:
                x0, x1, tx, anc = x - 30, x, x + 4, 'start'
                lx, la = x - 33, 'end'
            else:
                x0, x1, tx, anc = x + w, x + w + 30, x + w - 4, 'end'
                lx, la = x + w + 33, 'start'
            nc = net is None or net.startswith('NC_')
            s.append('<line x1="%d" y1="%d" x2="%d" y2="%d" stroke="#222" stroke-width="1"/>' % (x0, py, x1, py))
            s.append('<text x="%d" y="%d" font-size="7" fill="#777" text-anchor="%s">%d</text>'
                     % ((x0 + x1) / 2, py - 2, 'middle', pn))
            deco = ' text-decoration="overline"' if ov else ''
            s.append('<text x="%d" y="%d" text-anchor="%s"%s>%s</text>' % (tx, py + 3, anc, deco, escape(nm)))
            if nc:
                cx = x0 if side == 0 else x1
                s.append('<path d="M%d %d l6 6 m0 -6 l-6 6" stroke="#b00" stroke-width="1"/>' % (cx - 3, py - 3))
            else:
                col = '#b30000' if net in ('+5V',) else '#005f00' if net == 'GND' else '#0b3d91'
                ovn = net.startswith('~')
                deco = ' text-decoration="overline"' if ovn else ''
                s.append('<text x="%d" y="%d" text-anchor="%s" fill="%s"%s>%s</text>'
                         % (lx, py + 3, la, col, deco, escape(net[1:] if ovn else net)))
    s.append('</g>')
    return '\n'.join(s), w, h


def sheet_svg(b, refs, cols, title, note, W=1650, H=1160):
    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">' % (W, H, W, H),
           '<rect width="100%" height="100%" fill="white"/>',
           '<text x="24" y="34" font-family="DejaVu Sans, sans-serif" font-size="20" font-weight="bold">%s</text>' % escape(title),
           '<text x="24" y="56" font-family="DejaVu Sans, sans-serif" font-size="12" fill="#444">%s</text>' % escape(note)]
    x0, y0, colw = 70, 80, (W - 60) / cols
    colh = [y0] * cols
    placed = [(c, r) for c, col in enumerate(refs) for r in col] if isinstance(refs[0], list) else \
             [(None, r) for r in refs]
    for c, ref in placed:
        if c is None:
            c = min(range(cols), key=lambda k: colh[k])
        g, w, h = draw_part(ref, b.parts[ref], b.conn, x0 + c * colw + 40, colh[c])
        out.append(g)
        out.append('<text x="%d" y="%d" font-family="DejaVu Sans, sans-serif" font-size="9" fill="#555">%s</text>'
                   % (x0 + c * colw + 10, colh[c] + h + 14, escape(b.parts[ref]['desc'][:64])))
        colh[c] += h + 34
    out.append('</svg>')
    return '\n'.join(out)


def write_all(out):
    os.makedirs(out, exist_ok=True)
    res = {}
    for b, sheets in ((sram(), None), (dram(), None)):
        b.kicad_net(os.path.join(out, b.name + '.net'))
        b.bom(os.path.join(out, b.name + '-bom.csv'))
        res[b.name] = b
        legend = 'Same name = same net.  Overline = active low.  Red x = not connected.  Grey numbers = pin numbers.'
        if b.name == 'sram':
            refs = [['J1'], ['U1', 'U5', 'U8'], ['U2', 'U6', 'U9'], ['U3', 'U7', 'U10'], ['U4', 'U11']]
            open(os.path.join(out, 'sram-1.svg'), 'w').write(sheet_svg(b, refs, 5, b.title, legend, H=1150))
        else:
            refs1 = ['J1', 'U1', 'U2', 'RN1', 'RN2', 'U3', 'R1', 'R2', 'R3', 'R4']
            refs1 = [r for r in refs1 if len(b.parts[r]['pins']) > 2]
            open(os.path.join(out, 'dram-1.svg'), 'w').write(
                sheet_svg(b, refs1, 4, b.title + ' (1/2: connector, buffers, CAS decoder)',
                          legend + '  R1-R4: 22 ohm, CASDn -> CASRn.', H=540))
            refs2 = [['U%d' % (4 + 4 * row + n) for n in range(4)] for row in range(4)]
            open(os.path.join(out, 'dram-2.svg'), 'w').write(
                sheet_svg(b, refs2, 4, b.title + ' (2/2: the 16 DRAMs, one row per column)', legend, H=960))
    return res


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'out'
    res = write_all(out)
    for n, b in res.items():
        nets = b.check()
        print('%s: %d parts, %d nets, %d connections' % (n, len(b.parts), len([k for k in nets if not k.startswith('NC_')]), len(b.conn)))
