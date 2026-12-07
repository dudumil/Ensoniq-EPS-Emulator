#!/usr/bin/env python3
"""Apply the memory mod: apply.py <rom dir in> <os130.img in> <memmod.bin> <memmod.lst> <out dir>
Writes eps16plus-u28.bin / eps16plus-u27.bin (even / odd bytes) and os130.img to <out dir>."""
import os, re, sys

rin, osin, binf, lst, out = sys.argv[1:6]
e = open(os.path.join(rin, 'eps16plus-u28.bin'), 'rb').read()
o = open(os.path.join(rin, 'eps16plus-u27.bin'), 'rb').read()
rom = bytearray(b for p in zip(e, o) for b in p)
code = open(binf, 'rb').read()
sym = {}
for line in open(lst):
    m = re.match(r'([A-Za-z_][A-Za-z0-9_]*)\s+([0-9a-f]{6})$', line.strip())
    if m:
        sym[m.group(1)] = int(m.group(2), 16)
BASE = 0xc00000
start = 0xc1a000

def at(a):
    return a - BASE

def expect(a, hexbytes):
    got = bytes(rom[at(a):at(a) + len(hexbytes) // 2]).hex()
    if got != hexbytes:
        raise SystemExit('ROM %06x: expected %s, found %s (not the v1.x ROM this was made for?)' % (a, hexbytes, got))

# the free space must be free
assert all(b == 0xff for b in rom[at(start):at(start) + len(code)]), 'ROM space not free'
rom[at(start):at(start) + len(code)] = code

def jmp(a, target, op=0x4ef9):
    rom[at(a):at(a) + 6] = op.to_bytes(2, 'big') + target.to_bytes(4, 'big')

expect(0xc09304, '610005a442b8'); jmp(0xc09304, sym['new_init'])
expect(0xc093fc, '610001e8b2b8'); jmp(0xc093fc, sym['new_alloc'])
expect(0xc09604, 'b1fc00000000'); jmp(0xc09604, sym['new_free'])
expect(0xc0971a, '48e7634e2238'); jmp(0xc0971a, sym['new_grow'])
expect(0xc0ac1e, 'b1f80ae8672e'); jmp(0xc0ac1e, sym['del_end'], 0x4eb9)
# "under $600000 = flash" -> "under the heap's base ($AE4) = flash"
for a, an in ((0xc09284, 0), (0xc0a15a, 0), (0xc0a852, 5), (0xc0abe6, 1)):
    op = 0xb1fc | (an << 9)
    expect(a, '%04x00600000' % op)
    rom[at(a):at(a) + 6] = (op - 4).to_bytes(2, 'big') + bytes.fromhex('0ae44e71')   # cmpa.l $ae4.w, An / nop

os.makedirs(out, exist_ok=True)
open(os.path.join(out, 'eps16plus-u28.bin'), 'wb').write(bytes(rom[0::2]))
open(os.path.join(out, 'eps16plus-u27.bin'), 'wb').write(bytes(rom[1::2]))

img = bytearray(open(osin, 'rb').read())
for ram, an in ((0x2f6c, 1), (0x3134, 6), (0x3272, 1), (0x792d0, 1)):
    off = ram - 0x200 if ram < 0x8000 else ram - 0x70200
    op = 0xb1fc | (an << 9)
    got = bytes(img[off:off + 6]).hex()
    if got != '%04x00600000' % op:
        raise SystemExit('OS %05x: expected cmpa.l #$600000, found %s' % (ram, got))
    img[off:off + 6] = (op - 4).to_bytes(2, 'big') + bytes.fromhex('0ae44e71')
# the same check in the OS's overlays (code loaded into RAM $E000- when a page needs it): image offsets
for off, an in ((0x126c2, 3), (0x13624, 1), (0x15624, 1)):
    op = 0xb1fc | (an << 9)
    got = bytes(img[off:off + 6]).hex()
    if got != '%04x00600000' % op:
        raise SystemExit('OS image %05x: expected cmpa.l #$600000, found %s' % (off, got))
    img[off:off + 6] = (op - 4).to_bytes(2, 'big') + bytes.fromhex('0ae44e71')
open(os.path.join(out, 'os130.img'), 'wb').write(bytes(img))
print('ROM: %d bytes of code at %06x; entries patched; OS: 7 checks patched' % (len(code), start))
