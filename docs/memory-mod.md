# EPS-16 Plus memory mod: 4 MB of sample memory (notes)

Personal research notes (local branch only). Addresses: ROM = boot ROM U27/U28 at `$C00000`,
OS = OS 1.30 from `os130.img` as it sits in RAM after booting.

## Hardware

- OTIS (ES5505): 20-bit word address and one bank-select bit (control register bit 2, `BS`)
  = 2 banks x 1M words = **4 MB maximum**. No more without another sound chip.
- Bank 1 = `$600000-$7FFFFF`: 4 rows of 256K words. The 74LS139 U9/A decodes MA9/MA10 with CAS1:
  1Y0/1Y1 = the main board's two rows, 1Y2/1Y3 = ECAS2/ECAS3 for the 2X Memory Expander (J1).
- MA9 = LA18 (OTIS) or A19 (CPU), MA10 = LA19 or A20 (U10, 74HCT253): not multiplexed
  row/column, they only pick the row.
- Bank 0 = `$400000-$5FFFFF`, CAS0, only to **J2 "Non Volatile Memory Expansion"** (50 pins),
  where the FB-1/FB-2 flash board sits. J2 has MA0-MA10, CAS0, RAS, UCWE, LCWE, DA0-DA15,
  D0, DTACK, EXTCS2, RES, +5V. The SP-2 SCSI board uses J3, not J2.
- The mod: 2 MB on J2, decoded like bank 1 (4 rows of 256K words from MA9/MA10 + CAS0).
  Proposed with SRAM: 2x 74HC373 (row on RAS, column on CAS, as the FB-2 does), 74HC139,
  4x AS6C4008 (512K x 8, 5 V). The FB-2 can no longer be fitted.

## What already works with the stock OS

- Voice start, OS `$07B91C-$07B99A`: the OTIS start address = CPU address << 8, and
  `btst #29,D0 / bne / bclr #2,D6` clears BS when the CPU address is under `$600000`.
  Samples in bank 0 play with no change (checked in the emulator: tests/bank0_ram_test.cpp).
- With RAM on J2 the ROM does not take it for a flash board, and the OS boots normally.

## Memory manager (ROM, all reached through the OS's RAM jump table)

The jump table is part of the OS file (os130.img offset `$8478` = RAM `$78678`, entries at
`$FF8660...`): the OS can point any entry at code of its own. The ROM calls these routines only
through the table (except the init at boot, `$C08E62 bsr $C09304`).

| entry | ROM | what |
|---|---|---|
| `$8660` | `$C09304` | init: probe size (`$C093BA`), heap = one free block |
| `$8666` | `$C0934A` | leave an instrument's sub-heap |
| `$866C` | `$C09370` | enter an instrument's sub-heap (block + `$290`) |
| `$8672` | `$C093FC` | allocate D1 bytes for handle A1 (compacts if needed) |
| `$8678` | `$C09604` | free block A0 (A0 = 0: only recount the free memory) |
| `$867E` | `$C0971A` | grow a block (moves the following blocks up) |
| `$8684` | `$C09854` | shrink a block |
| `$868A/$8690/$8696` | `$C098AA/D0/B4` | undo log of moved blocks |

- Heap variables: `$AE4` memory base (`$600000`), `$AF8` size (`$100000`/`$200000`, minus `$200`),
  `$AF4` heap start, `$AFC` heap end, `$B00` total free, `$B04` largest free, `$B14` free in
  512-byte blocks, `$B16` = 1 inside an instrument's sub-heap (saved/restored with `$AE4-$AF0`).
- Block header (first long): size in bytes, stored as `lsl.l #4 / swap / lsl.w #4`
  (decoded `lsr.w #4 / swap / lsr.l #4`); decoded bit 0 (raw bit 20) = free. Second long =
  the handle (master pointer) that holds the block's address: blocks move, the OS keeps handles.
- Sizes are rounded to 512 bytes in the main heap, 16 bytes in a sub-heap.
- Allocation: total free < size → error `$38`; largest free < size → **compaction**
  (`$C09444-$C09550`: every used block after a free one is copied down and its handle updated).
- An instrument (with its layers and WaveSamples) is one block of the main heap.
- Top of bank 1 (`$7FF800-$7FFFFF`) is used by the ROM for buffers (outside the heap).

## The "flash" checks (address under `$600000` = flash: read-only, never freed)

- ROM: `$C09284` (in `$C09282`, entry `$A8FA`), `$C0A15A` (in `$C0A0B0`, entry `$AB9E`),
  `$C0A852` (in `$C0A840`, entry `$86E8`), `$C0ABE6` (in `$C0ABDE`, entry `$8824`).
- OS: `$2F6C`, `$3134` (sets `$BEE7` "is flash"), `$3272`, `$792D0`.

## The patch (step 3, done): `tools/memmod/`

It went in the **boot ROM** in the end (free space `$C19EBE-$C1FFFF`, code at `$C1A000`, about
1.1 KB), not the OS file: the ROM's memory manager is where the routines are.

- One heap from `$400200` to the end of bank 1, with a fixed **wall** block `$5FFE00-$600200`
  (used, its own master pointer at `$400000`), so no block spans the two banks.
  `$400000-$4001FF` holds the mod's variables (the tasks' stacks are too small for the wrappers).
- init (`$C09304` → `new_init`): stock init, then a RAM test on the 4 rows of J2; no RAM → stock.
- alloc / free / grow (`$C093FC`, `$C09604`, `$C0971A`): the ROM routine runs on one side of the
  wall at a time (`$AF4/$AFC/$AE8` set to that side), then the free memory of both sides is
  added up into `$B00` (total), `$B04` (largest), `$B14`. A new block goes to the side with more
  free memory; if it does not fit there: "memory full" (an instrument is at most ~2 MB).
- delete instrument (`$C0AC1E`): the loop that slides the blocks down stops at the wall too.
- shrink and the sub-heap entries need no change (they work inside one block).
- The **11 "flash" checks** (`cmpa.l #$600000,An`) become `cmpa.l $AE4.w,An` (the heap's base:
  `$600000` stock, `$400000/$400200` with the mod): 4 in the ROM, 4 in the OS's resident code
  and 3 in its overlays (OS image offsets `$126C2`, `$13624`, `$15624`, code loaded at RAM
  `$E000-` when a page needs it; the one at `$126C2` gave "CANT EDIT FLASH SOUND" on sampling).
- `as68.py` (a small 68000 assembler) builds `memmod.s`; `apply.py` patches a dump of the v1.x
  ROM (U28 even / U27 odd) and `os130.img`, checking the bytes it replaces first.

```
python3 as68.py memmod.s memmod.bin memmod.lst
python3 apply.py <dir with eps16plus-u28.bin/-u27.bin> os130.img memmod.bin memmod.lst out/
```

Tested in the emulator (`b1test.cpp`, `samptest.cpp`, built against `libeps16core.a`):

- mod ROM, no RAM on J2: as stock (heap at `$600000`, sampling works);
- 1 MB + 2 MB on J2: 8 x CLASSIC PAD load (stock stops at 5), all play; delete + reload frees
  and reuses blocks on both sides; a sample can take all of bank 0 (2 MB) and plays;
- 2 MB + 2 MB (4 MB): 7 instruments spread over both banks, then a 1.5 MB sample in bank 1.

Not done: the FB-2 flash menus must not be used with the mod (they would send flash commands
to the RAM). On Rev A-C boards J2 pin 38 has its trace cut (service manual).

## First design notes


One heap from `$400000` to `$7FFE00` with a fixed **wall block** across `$600000` (used, no
handle), so that no block ever spans the two banks:

1. init: find the RAM on J2 (write/read test at `$400000` and `$500000`), base `$400000`,
   free block `$400000-$5FFE00`, wall `$5FFE00-$600200`, free block `$600200-$7FFE00`;
2. compaction and grow/shrink treat the wall as a fixed edge (never moved, nothing moved across);
3. allocation: after a compaction, the largest free block (one side of the wall) must hold the
   request, otherwise error `$38` (an instrument can be at most ~2 MB);
4. the 8 flash checks compare with the wall's state: under `$600000` is RAM when the mod is fitted;
5. the free memory shown leaves out the wall.

All of it goes in the OS file: patched copies of the routines, and the jump table pointed at them.
OS file layout: img `$0000-` → RAM `$0200-`, img `$7E00-` → RAM `$78000-`. RAM `$7FE0-$78010` is
the sequencer's memory at boot: the room for the new code has to be taken there or found in
the OS file.

## Step 4: the J2 boards (`tools/memmod/hw/`)

Two designs, both for 1M x 16 in bank 0 on J2 (the FlashBank connector), described as netlists
in `boards.py` (checked; KiCad netlists for Pcbnew, BOMs and schematic sheets in `out/`):

- **SRAM**: 4x AS6C4008-55 (512K x 8, DIP-32). Row latched on ~RAS and column on ~CAS0
  (4x 74ACT573); pair select from MA10 with ~RAS (74ACT139); ~WE = ~xGWE OR ~CAS0 (74ACT32);
  ~OE = NAND(CAS0, ~UGWE, ~LGWE) (74ACT10). Ignores RAS-only and CBR refresh and bank-1 cycles.
  Read data comes ~65 ns after ~CAS0 (the column is needed first): the OTIS cycle must be measured.
- **DRAM**: 16x 256K x 4 (DIP-20), the main board / ME-16 circuit: 4 rows, row CAS from a 74F139
  (MA9/MA10 with ~CAS0) through 22 ohm, ~OE tied to the row's CAS, ~WE = ~UGWE / ~LGWE; MA, RAS,
  CAS0 and the WEs buffered by 2x 74ACT244 (+22 ohm) for the extra 16 loads. Refreshed by the main
  board's RAS-only refresh.
- `sim.py` runs both netlists at logic level (random word and byte writes, refresh cycles, bank-1
  cycles, read back): no errors, no bus conflicts; deliberate wiring faults are caught.
- `doc.py` makes the notes PDF (Portuguese): J2 pinout, design, timing, BOMs, schematics, the
  checks to make on the real machine (meter on J2's power/ground pins first; Rev A-C pin 38 cut).
