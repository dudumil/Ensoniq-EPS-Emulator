#!/usr/bin/env python3
"""Logic-level check of the two J2 boards, run on the netlists from boards.py.

The main board's side is played as the DRAM controller does it: ~RAS falls with the row address on
MA0-8, ~CAS0 falls with the column, MA9/MA10 pick one of 4 rows of 256K words, ~UGWE/~LGWE low
before ~CAS0 (early write) with the data on DA4-19. Refresh cycles (RAS only, and CAS before RAS),
accesses to bank 1 (~CAS0 high) and byte writes are mixed in, then everything is read back.
Each chip is a simple behavioural model; the wiring is the netlist's. Timing is not modelled.

  python3 sim.py           (both models; exit status 1 on a mismatch)
"""
import random, sys
from collections import defaultdict
import boards

def bits(prefix, n, v):
    return {'%s%d' % (prefix, i): (v >> i) & 1 for i in range(n)}


class Sim:
    def __init__(self, b):
        self.b = b
        self.netpins = defaultdict(list)
        for (ref, pin), net in b.conn.items():
            self.netpins[net].append((ref, pin))
        self.val = defaultdict(int)          # net -> 0/1 (resolved)
        self.ext = {}                        # nets driven by the main board
        self.state = defaultdict(dict)       # per-chip memory / latch state
        self.mem = {r: {} for r, p in b.parts.items() if p['value'].startswith(('AS6C', 'KM44'))}
        self.prev = {}
        self.conflicts = 0

    def pin(self, ref, name):
        pins = self.b.parts[ref]['pins']
        num = [n for n, s in pins.items() if s == name][0]
        return self.b.conn.get((ref, num))

    def get(self, ref, name):
        n = self.pin(ref, name)
        if n is None or n.startswith('NC_'):
            return 1
        if n == 'GND':
            return 0
        if n == '+5V':
            return 1
        return self.val[n]

    def step(self):
        self.settle()
        for ref, p in self.b.parts.items():       # edge-triggered parts, then settle again
            self.edges(ref, p['value'])
        self.settle()

    def settle(self):
        """evaluate every chip until no net changes; an undriven DA line reads as noise"""
        for _ in range(50):
            drive = defaultdict(list)
            for n, v in self.ext.items():
                drive[n].append(v)
            for ref, p in self.b.parts.items():
                for n, v in self.eval(ref, p['value']):
                    if n and not n.startswith('NC_'):
                        drive[n].append(v)
            new = {}
            for n, vs in drive.items():
                if len(vs) > 1 and len(set(vs)) > 1:
                    self.conflicts += 1
                new[n] = vs[0]
            changed = any(self.val.get(n) != v for n, v in new.items())
            for n, v in new.items():
                self.val[n] = v
            for i in range(4, 20):
                if 'DA%d' % i not in new:
                    self.val['DA%d' % i] = random.getrandbits(1)
            if not changed:
                break

    # ---- combinational / level parts: return [(net, value)] they drive
    def eval(self, ref, v):
        g, o = self.get, []
        if v.endswith('573'):
            st = self.state[ref]
            for i in range(8):
                if g(ref, 'LE'):
                    st[i] = g(ref, 'D%d' % i)
                o.append((self.pin(ref, 'Q%d' % i), st.get(i, 0)))
        elif v.endswith('244'):
            for grp in '12':
                if not g(ref, '~%sOE' % grp):
                    for k in '1234':
                        o.append((self.pin(ref, '%sY%s' % (grp, k)), g(ref, '%sA%s' % (grp, k))))
        elif v.endswith('139'):
            for h in '12':
                sel = g(ref, h + 'A') | (g(ref, h + 'B') << 1)
                for y in range(4):
                    o.append((self.pin(ref, '~%sY%d' % (h, y)), 0 if (not g(ref, '~%sG' % h) and sel == y) else 1))
        elif v.endswith('32'):
            for k in '1234':
                o.append((self.pin(ref, k + 'Y'), g(ref, k + 'A') | g(ref, k + 'B')))
        elif v.endswith('10'):
            for k in '123':
                o.append((self.pin(ref, k + 'Y'), 0 if (g(ref, k + 'A') and g(ref, k + 'B') and g(ref, k + 'C')) else 1))
        elif v.startswith('4116R'):
            for i in range(1, 9):                     # a resistor: copy the driven side to the other
                a, b2 = self.b.conn.get((ref, i)), self.b.conn.get((ref, 17 - i))
                if a and not a.startswith('NC_'):
                    o.append((b2, self.val[a]))
        elif v == '22':
            o.append((self.b.conn[(ref, 2)], self.val[self.b.conn[(ref, 1)]]))
        elif v.startswith('AS6C'):
            if not g(ref, '~CE') and not g(ref, '~OE') and g(ref, '~WE'):
                d = self.mem[ref].get(self.sram_addr(ref), 0)
                o += [(self.pin(ref, 'DQ%d' % i), (d >> i) & 1) for i in range(8)]
        elif v.startswith('KM44'):
            st = self.state[ref]
            if not g(ref, '~CAS') and not g(ref, '~RAS') and not g(ref, '~OE') and g(ref, '~WE') and st.get('read'):
                d = self.mem[ref].get((st['row'], st['col']), 0)
                o += [(self.pin(ref, 'DQ%d' % (i + 1)), (d >> i) & 1) for i in range(4)]
        return o

    def sram_addr(self, ref):
        return sum(self.get(ref, 'A%d' % i) << i for i in range(19))

    def edges(self, ref, v):
        g = self.get
        if v.startswith('AS6C'):
            # write while ~CE and ~WE are low (level: the last value before ~WE rises is kept)
            if not g(ref, '~CE') and not g(ref, '~WE'):
                self.mem[ref][self.sram_addr(ref)] = sum(g(ref, 'DQ%d' % i) << i for i in range(8))
        elif v.startswith('KM44'):
            st = self.state[ref]
            ras, cas = g(ref, '~RAS'), g(ref, '~CAS')
            pr, pc = st.get('ras', 1), st.get('cas', 1)
            a = sum(g(ref, 'A%d' % i) << i for i in range(9))
            if pr and not ras:
                st['row'] = a
                st['cbr'] = not cas                      # CAS already low: CBR refresh
            if pc and not cas and not ras and not st.get('cbr'):
                st['col'] = a
                if not g(ref, '~WE'):                     # early write
                    st['read'] = False
                    self.mem[ref][(st['row'], a)] = sum(g(ref, 'DQ%d' % (i + 1)) << i for i in range(4))
                else:
                    st['read'] = True
            if cas:
                st['read'] = False
            st['ras'], st['cas'] = ras, cas

    # ---- the main board's side
    def idle(self):
        self.ext = {'~RAS': 1, '~CAS0': 1, '~UGWE': 1, '~LGWE': 1}
        self.ext.update(bits('MA', 11, 0))
        self.step()

    def cycle(self, word_addr, data=None, lanes=(1, 1)):
        """one access to bank 0: word_addr 0..0xFFFFF; data None = read; lanes = (upper, lower)"""
        row, col, sel = (word_addr >> 9) & 0x1ff, word_addr & 0x1ff, word_addr >> 18
        e = self.ext
        e.update(bits('MA', 9, row)); e['MA9'], e['MA10'] = sel & 1, sel >> 1
        self.step()
        e['~RAS'] = 0; self.step()
        e.update(bits('MA', 9, col))
        if data is not None:
            e['~UGWE'], e['~LGWE'] = 1 - lanes[0], 1 - lanes[1]
            # only the lanes written are driven (the main board's own DRAMs, OE tied to CAS like
            # these, drive the other lane in a byte write)
            for i in range(16):
                if lanes[0 if i >= 8 else 1]:
                    e['DA%d' % (4 + i)] = (data >> i) & 1
        self.step()
        e['~CAS0'] = 0; self.step()
        got = None
        if data is None:
            got = sum(self.val['DA%d' % (4 + i)] << i for i in range(16))
        e['~CAS0'] = 1; self.step()
        e['~RAS'] = 1; e['~UGWE'] = e['~LGWE'] = 1
        for i in range(4, 20):
            e.pop('DA%d' % i, None)
        self.step()
        return got

    def refresh_ras_only(self, row):
        self.ext.update(bits('MA', 9, row)); self.step()
        self.ext['~RAS'] = 0; self.step(); self.ext['~RAS'] = 1; self.step()

    def refresh_cbr(self):
        self.ext['~CAS0'] = 0; self.step(); self.ext['~RAS'] = 0; self.step()
        self.ext['~RAS'] = 1; self.step(); self.ext['~CAS0'] = 1; self.step()

    def bank1_access(self, word_addr):
        """an access to bank 1 (CAS1 on the main board): RAS toggles, ~CAS0 stays high"""
        self.ext.update(bits('MA', 9, word_addr & 0x1ff)); self.step()
        self.ext['~RAS'] = 0; self.step(); self.ext['~RAS'] = 1; self.step()


def run(b, n=600, seed=1):
    random.seed(seed)
    s = Sim(b)
    s.idle()
    model = {}
    addrs = random.sample(range(1 << 20), n)
    addrs += [0, 0x3ffff, 0x40000, 0x7ffff, 0x80000, 0xbffff, 0xc0000, 0xfffff]   # row edges
    for a in addrs:
        d = random.getrandbits(16)
        s.cycle(a, d); model[a] = d
        r = random.random()
        if r < 0.15:
            s.refresh_ras_only(random.getrandbits(9))
        elif r < 0.25:
            s.refresh_cbr()
        elif r < 0.35:
            s.bank1_access(random.getrandbits(20))
    # byte writes
    for a in random.sample(addrs, 60):
        up = random.random() < 0.5
        d = random.getrandbits(16)
        s.cycle(a, d, (1, 0) if up else (0, 1))
        model[a] = (model[a] & 0x00ff) | (d & 0xff00) if up else (model[a] & 0xff00) | (d & 0x00ff)
    bad = 0
    for a in addrs:
        got = s.cycle(a)
        if got != model[a]:
            bad += 1
            if bad <= 5:
                print('  %s: word %05x wrote %04x read %04x' % (b.name, a, model[a], got))
    print('%s: %d words written (incl. %d byte writes), refresh and bank-1 cycles mixed in: %d wrong, %d bus conflicts'
          % (b.name, len(addrs), 60, bad, s.conflicts))
    return bad == 0 and s.conflicts == 0


if __name__ == '__main__':
    ok = all([run(boards.sram()), run(boards.dram())])
    sys.exit(0 if ok else 1)
