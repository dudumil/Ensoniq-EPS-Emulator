#!/usr/bin/env python3
"""Small 68000 assembler (the subset the memory mod needs), in Musashi's syntax:
   move.l  $af8.w, D0     cmpa.l  #$600000, A0     jsr     $c0bac8.l     bne     label
Two passes; branches are always 16-bit (Bcc.w) and absolute operands take the size written
(.w / .l), so instruction sizes never depend on labels.
   NAME = expr        constant
   label:             label
   .org expr          start address (one per file)
   .long / .word / .byte expr[, ...]
Usage: as68.py src.s out.bin [listing]"""
import re, sys

SZ = {'b': 0, 'w': 1, 'l': 2}
COND = {'ra': 0, 'sr': 1, 'hi': 2, 'ls': 3, 'cc': 4, 'hs': 4, 'cs': 5, 'lo': 5, 'ne': 6, 'eq': 7, 'vc': 8, 'vs': 9,
        'pl': 10, 'mi': 11, 'ge': 12, 'lt': 13, 'gt': 14, 'le': 15}

class Err(Exception):
    pass

def split_ops(s):
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch == '(':
            depth += 1
        elif ch == ')':
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur.strip()); cur = ''
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out

class Asm:
    def __init__(self):
        self.sym = {}
        self.pass2 = False

    def val(self, e):
        e = e.strip()
        toks = re.findall(r'\$[0-9a-fA-F]+|\d+|[A-Za-z_.][A-Za-z0-9_.]*|[-+*()<>|&~]+', e)
        py = ''
        for t in toks:
            if t.startswith('$'):
                py += str(int(t[1:], 16))
            elif t[0].isdigit():
                py += t
            elif re.match(r'[A-Za-z_.]', t):
                if t in self.sym:
                    py += str(self.sym[t])
                elif self.pass2:
                    raise Err('undefined symbol ' + t)
                else:
                    py += '0'
            else:
                py += t
        return eval(py)

    def reg(self, s):
        s = s.strip().upper()
        if s == 'SP':
            s = 'A7'
        m = re.fullmatch(r'([DA])([0-7])', s)
        return (m.group(1), int(m.group(2))) if m else None

    def ea(self, s, size):
        """(mode, reg, extension words list of (value, bytes))"""
        s = s.strip()
        r = self.reg(s)
        if r:
            return (0 if r[0] == 'D' else 1, r[1], [])
        m = re.fullmatch(r'\((A[0-7]|SP)\)', s, re.I)
        if m:
            return (2, self.reg(m.group(1))[1], [])
        m = re.fullmatch(r'\((A[0-7]|SP)\)\+', s, re.I)
        if m:
            return (3, self.reg(m.group(1))[1], [])
        m = re.fullmatch(r'-\((A[0-7]|SP)\)', s, re.I)
        if m:
            return (4, self.reg(m.group(1))[1], [])
        m = re.fullmatch(r'\((.+),\s*(A[0-7]|SP)\)', s, re.I)
        if m:
            d = self.val(m.group(1))
            if self.pass2 and not -32768 <= d <= 32767:
                raise Err('displacement out of range')
            return (5, self.reg(m.group(2))[1], [(d & 0xffff, 2)])
        if s.startswith('#'):
            v = self.val(s[1:])
            return (7, 4, [(v & 0xffffffff, 4)] if size == 2 else [(v & 0xffff, 2)] if size == 1 else [(v & 0xff, 2)])
        m = re.fullmatch(r'(.+)\.([wl])', s, re.I)
        if m:
            v = self.val(m.group(1))
            if m.group(2).lower() == 'w':
                if self.pass2 and not (v < 0x8000 or v >= 0xff8000):
                    raise Err('address not reachable as .w: ' + s)
                return (7, 0, [(v & 0xffff, 2)])
            return (7, 1, [(v & 0xffffffff, 4)])
        raise Err('bad operand ' + s)

    def regmask(self, s):
        regs = []
        for part in s.split('/'):
            if '-' in part:
                a, b = part.split('-')
                ra, rb = self.reg(a), self.reg(b)
                for i in range(ra[1], rb[1] + 1):
                    regs.append((ra[0], i))
            else:
                regs.append(self.reg(part))
        mask = 0
        for t, n in regs:
            mask |= 1 << (n + (8 if t == 'A' else 0))
        return mask

    def inst(self, op, args, pc):
        m = re.fullmatch(r'([a-z]+)(?:\.([bwl]))?', op)
        name, sz = m.group(1), m.group(2)
        s = SZ.get(sz, 1)
        A = split_ops(args) if args else []
        words = []

        def emit_ea(e):
            for v, n in e[2]:
                words.append((v, n))

        def eafield(e):
            return (e[0] << 3) | e[1]

        if name in ('rts', 'nop', 'rte'):
            return [({'rts': 0x4e75, 'nop': 0x4e71, 'rte': 0x4e73}[name], 2)]
        if name == 'trap':
            return [(0x4e40 | self.val(A[0][1:]), 2)]
        if name == 'swap':
            return [(0x4840 | self.reg(A[0])[1], 2)]
        if name == 'moveq':
            v = self.val(A[0][1:])
            return [(0x7000 | (self.reg(A[1])[1] << 9) | (v & 0xff), 2)]
        if name[0] == 'b' and name[1:] in COND and name not in ('bset', 'bclr', 'btst'):
            target = self.val(A[0])
            disp = target - (pc + 2)
            if self.pass2 and not -32768 <= disp <= 32767:
                raise Err('branch out of range')
            return [(0x6000 | (COND[name[1:]] << 8), 2), (disp & 0xffff, 2)]
        if name in ('jsr', 'jmp', 'lea', 'pea'):
            e = self.ea(A[0], 2)
            base = {'jsr': 0x4e80, 'jmp': 0x4ec0, 'pea': 0x4840}[name] if name != 'lea' else 0x41c0 | (self.reg(A[1])[1] << 9)
            words.append((base | eafield(e), 2)); emit_ea(e); return words
        if name in ('clr', 'tst'):
            e = self.ea(A[0], s)
            words.append(({'clr': 0x4200, 'tst': 0x4a00}[name] | (s << 6) | eafield(e), 2)); emit_ea(e); return words
        if name in ('move', 'movea'):
            src, dst = self.ea(A[0], s), self.ea(A[1], s)
            code = {0: 1, 2: 2, 1: 3}[s]
            words.append(((code << 12) | (dst[1] << 9) | (dst[0] << 6) | eafield(src), 2)); emit_ea(src); emit_ea(dst); return words
        if name == 'movem':
            if A[1].startswith('-('):          # regs -> -(An): mask reversed
                mask = self.regmask(A[0]); rev = int('{:016b}'.format(mask)[::-1], 2)
                e = self.ea(A[1], s)
                return [(0x4880 | ((1 if s == 2 else 0) << 6) | eafield(e), 2), (rev, 2)]
            if re.match(r'[DA][0-7]', A[0].strip(), re.I):   # regs -> memory (control modes): mask in normal order
                mask = self.regmask(A[0]); e = self.ea(A[1], s)
                words.append((0x4880 | ((1 if s == 2 else 0) << 6) | eafield(e), 2)); words.append((mask, 2)); emit_ea(e); return words
            e = self.ea(A[0], s); mask = self.regmask(A[1])
            words.append((0x4c80 | ((1 if s == 2 else 0) << 6) | eafield(e), 2)); words.append((mask, 2)); emit_ea(e); return words
        if name in ('cmp', 'add', 'sub', 'and', 'or') and self.reg(A[1]) and self.reg(A[1])[0] == 'D':
            e = self.ea(A[0], s)
            base = {'cmp': 0xb000, 'add': 0xd000, 'sub': 0x9000, 'and': 0xc000, 'or': 0x8000}[name]
            words.append((base | (self.reg(A[1])[1] << 9) | (s << 6) | eafield(e), 2)); emit_ea(e); return words
        if name in ('cmpa', 'adda', 'suba'):
            e = self.ea(A[0], s)
            base = {'cmpa': 0xb000, 'adda': 0xd000, 'suba': 0x9000}[name]
            words.append((base | (self.reg(A[1])[1] << 9) | ((7 if s == 2 else 3) << 6) | eafield(e), 2)); emit_ea(e); return words
        if name in ('cmpi', 'addi', 'subi', 'andi', 'ori'):
            v = self.val(A[0][1:]); e = self.ea(A[1], s)
            base = {'cmpi': 0x0c00, 'addi': 0x0600, 'subi': 0x0400, 'andi': 0x0200, 'ori': 0x0000}[name]
            words.append((base | (s << 6) | eafield(e), 2))
            words.append(((v & 0xffffffff), 4) if s == 2 else ((v & 0xffff), 2) if s == 1 else ((v & 0xff), 2)); emit_ea(e); return words
        if name in ('addq', 'subq'):
            q = self.val(A[0][1:]); e = self.ea(A[1], s)
            words.append((0x5000 | ((q & 7) << 9) | ((1 if name == 'subq' else 0) << 8) | (s << 6) | eafield(e), 2)); emit_ea(e); return words
        if name in ('lsl', 'lsr', 'asl', 'asr'):
            r = self.reg(A[1])[1]
            dr = 1 if name[2] == 'l' else 0; typ = 1 if name[0] == 'l' else 0
            cr = self.reg(A[0])
            if cr:                              # count in a data register
                return [(0xe000 | (cr[1] << 9) | (dr << 8) | (s << 6) | 0x20 | (typ << 3) | r, 2)]
            n = self.val(A[0][1:])
            return [(0xe000 | ((n & 7) << 9) | (dr << 8) | (s << 6) | (typ << 3) | r, 2)]
        if name in ('btst', 'bchg', 'bclr', 'bset') and A[0].startswith('#'):
            n = self.val(A[0][1:]); e = self.ea(A[1], 0)
            words.append((0x0800 | ({'btst': 0, 'bchg': 1, 'bclr': 2, 'bset': 3}[name] << 6) | eafield(e), 2)); words.append((n, 2)); emit_ea(e); return words
        if name == 'exg':
            a, b = self.reg(A[0]), self.reg(A[1])
            if a[0] == 'D' and b[0] == 'D':
                return [(0xc140 | (a[1] << 9) | b[1], 2)]
            if a[0] == 'A' and b[0] == 'A':
                return [(0xc148 | (a[1] << 9) | b[1], 2)]
            if a[0] == 'A':
                a, b = b, a
            return [(0xc188 | (a[1] << 9) | b[1], 2)]
        raise Err('unknown instruction ' + op + ' ' + args)

    def run(self, lines):
        for p in (1, 2):
            self.pass2 = p == 2
            pc = None; out = bytearray(); listing = []
            for ln, raw in enumerate(lines, 1):
                line = raw.split(';')[0].rstrip()
                if not line.strip():
                    continue
                try:
                    m = re.match(r'\s*([A-Za-z_.][A-Za-z0-9_.]*)\s*=\s*(.+)', line)
                    if m:
                        self.sym[m.group(1)] = self.val(m.group(2)); continue
                    m = re.match(r'\s*([A-Za-z_.][A-Za-z0-9_.]*):\s*(.*)', line)
                    if m:
                        self.sym[m.group(1)] = pc; line = m.group(2)
                        if not line.strip():
                            continue
                    parts = line.strip().split(None, 1)
                    op = parts[0].lower(); args = parts[1] if len(parts) > 1 else ''
                    if op == '.org':
                        pc = self.val(args); start = pc; continue
                    if op in ('.long', '.word', '.byte'):
                        n = {'.long': 4, '.word': 2, '.byte': 1}[op]
                        data = [(self.val(a) & ((1 << (8 * n)) - 1), n) for a in split_ops(args)]
                    else:
                        data = self.inst(op, args, pc)
                    b = bytearray()
                    for v, n in data:
                        b += v.to_bytes(n, 'big')
                    listing.append((pc, b.hex(), line.strip()))
                    out += b; pc += len(b)
                except Err as e:
                    raise SystemExit('line %d: %s\n  %s' % (ln, e, raw))
        if len(out) & 1:
            out += b'\0'
        return start, bytes(out), listing

if __name__ == '__main__':
    src = open(sys.argv[1]).read().splitlines()
    a = Asm(); start, out, listing = a.run(src)
    open(sys.argv[2], 'wb').write(out)
    if len(sys.argv) > 3:
        with open(sys.argv[3], 'w') as f:
            f.write('start %06x size %d\n' % (start, len(out)))
            for pc, h, t in listing:
                f.write('%06x %-24s %s\n' % (pc, h, t))
            for k, v in sorted(a.sym.items(), key=lambda x: x[1] if x[1] is not None else 0):
                f.write('%-20s %06x\n' % (k, v if v is not None else 0))
    print('start %06x, %d bytes' % (start, len(out)))
