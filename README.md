# Ensoniq EPS Emulator

![The emulator with the EPS-M front panel](docs/screenshot.png)

A hardware-level emulator of the original **Ensoniq EPS** (the 13-bit "classic" EPS, here with the
front panel of the **EPS-M** rack). It runs the original ROM and boots the original operating
system from a floppy image (tested with OS 2.49) on an emulated MC68000 at 8 MHz, ES5504 **DOC II**
voice generator, 68681 DUART, HD68450 DMA controller, WD1772 floppy controller and WD33C93 SCSI.
Nothing of the OS is faked.

It started from the [EPS-16 Plus emulator](https://github.com/dudumil/Ensoniq-EPS-16-Plus-Emulator)
and shares its front end (options, SCSI drives, disk handling).

## What works

- Booting OS 2.49 from floppy or from a SCSI hard disk; loading and saving instruments, banks,
  sequences; dropping `.img` disks and `.efe` / `.efa` files on the window (files too big for a
  floppy go on a temporary SCSI hard disk).
- The **DOC II**, written from the ICS1399 (ES5504) data sheet: 25 voices, linear interpolation,
  the 4-pole filter, linear volume, loop / bi-directional / one-shot modes, the voice interrupts the
  OS uses as a timer, the panner and its output channels.
- **Sampling** from the audio interface (or a WAV file): the DUART timer paces DMA channel 0 from the
  DOC's A/D, as on the real unit, in continue mode for samples longer than 64K words.
  Options > Sampler Input > Input level (0 to +24 dB).
- **OEX-8** output expander: menu OEX, each of its 8 outputs off, mixed into the main outputs or sent
  to an output of the audio device.
- **SCSI** (SP-2 interface): hard disk and CD-ROM images (CD-ROMs in 512-byte blocks, as the EPS reads
  them), FORMAT SCSI DRIVE, COPY OS TO SCSI DRIVE, booting from SCSI. Images go in the `scsi` folder
  (`HD0.img` ... `CD5.iso`; the EPS itself is ID 3) or are mounted from menu SCSI; the EPS looks for
  drives when it starts, so reset it after a change. On the EPS: CMD > System > CHANGE STORAGE DEVICE.
- The front panel: buttons, the data entry and volume sliders, Patch Select, the display, the
  instrument LEDs, the floppy drive; MIDI in and out; the on-screen keyboard and wheels.

Not done yet: the VST3 plug-in for this machine.

## You need your own ROM and OS disk

Put the two ROM halves (`EPSm-2_41-upper.bin` / `EPSm-2_41-lower.bin`, or `eps-upper` / `eps-lower`,
`u27` / `u26`) and an OS disk image (`eps_os249.img`) in the `roms` folder. They are not included.

## Disk Library and Drive Library

- **Floppy › Disk Library** (Ctrl+D): the floppy images of a folder drawn as 3.5" disks, with a label carrying
  the disk ID and its files (or a picture of the real label). Click one to put it in the drive.
- **SCSI › Drive Library** (Ctrl+Shift+D): the drive images of a folder drawn as hard disks, CD-ROMs (in their jewel
  case, with the cover when there is a picture of it), Zip, Jaz, SyQuest and MO disks. Click one to mount it on a
  SCSI ID (*Mount as* chooses hard disk, CD-ROM or removable); click an ID at the top to unmount it.
- Pictures of real labels and CD covers: `<image name>.png`/`.jpg` or `<disk ID>.png` next to the image, in a
  `labels` folder, or in the folder chosen in Settings › Folders.

## VST3 plug-in and Audio Unit

`plugin/` builds a VST3 instrument (and on macOS an Audio Unit, the VST3 in Steinberg's AU wrapper):
**EPS Emulator**. It uses the app's ROMs, OS disk and settings (`eps.cfg`): run the app once first.

- Outputs: Main plus the OEX-8's eight outputs in pairs (OEX 1-2 ... 7-8: mixed into Main until the host
  activates them); a stereo input for sampling; MIDI In and MIDI Out.
- The editor has tabs at the top: **Panel**, **Floppy disks** (Disk Library) and **SCSI drives** (Drive Library).
  Disks can also be dropped on the panel.
- The project keeps the volume, the disks in use, the folders chosen in the tabs and the open tab. (No save
  states yet: the EPS boots again when a project is opened.)

```sh
cmake -S plugin -B build-vst -DCMAKE_BUILD_TYPE=Release [-DVST3_SDK_ROOT=...] [-DSDL2_SOURCE_DIR=...]
cmake --build build-vst -j
```

## Building

Needs a C++17 compiler, CMake and SDL2 (or `-DEPS16_BUNDLED_SDL=ON` to build it from source).

```sh
cmake -S . -B build && cmake --build build -j     # app (eps16) and command-line version (eps16-cli)
```

Cross-compiling for Windows from Linux: see `mingw64.cmake.example`; link with `-static`
(`-DCMAKE_EXE_LINKER_FLAGS=-static`) so that the program needs no MinGW DLLs.

Panel lettering: `tools/make_panel_art.py` (FreeSans, and Microgramma D Extended Bold for
"Performance Sampler Module" and the OEX-8 title when that font is found: `MICROGRAMMA=path`);
options page font: `tools/make_ui_font.py` (`third_party/fonts/CYRVETIC.TTF`, not in the repository).
The generated headers are in `src/`.

## Credits and licences

- This program is free software under the **GNU GPL v3** (`LICENSE`).
- **Musashi** 68000 core by Karl Stenerud; **RtMidi/RtAudio** by Gary P. Scavone; **SDL2** (zlib); GNU FreeFont
  FreeSans; the 8x8 bitmap font by Daniel Hepper (public domain). Licence texts in `LICENSES/`.
- Ensoniq and EPS are trademarks of their owners. This project is not affiliated with them; the ROM
  and OS are not included.
