I started a [Patreon](https://www.patreon.com/cw/dudumil), in case you want to support me since at the moment I have no sources of income.

# Ensoniq EPS Emulator

![The emulator with the EPS-M front panel](docs/screenshot.png)

A hardware-level emulator of the original **Ensoniq EPS** (the 13-bit "classic" EPS, here with the
front panel of the **EPS-M** rack). It runs the original ROM and boots the original operating
system from a floppy image (tested with OS 2.49) on an emulated MC68000 at 8 MHz, ES5504 **DOC II**
voice generator, 68681 DUART, HD68450 DMA controller, WD1772 floppy controller and WD33C93 SCSI.
Nothing of the OS is faked.

Available as an app for **Windows**, **macOS** (Apple Silicon and Intel) and **Linux** (x86_64), as a **VST3
instrument plug-in** for all three and as an **Audio Unit** for Logic Pro and GarageBand, with installers
(Windows and macOS) or as portable packages.

It started from the [EPS-16 Plus emulator](https://github.com/dudumil/Ensoniq-EPS-16-Plus-Emulator)
and shares its front end (settings, SCSI drives, disk pages, save states).

## What works

- Booting OS 2.49 from floppy or from a SCSI hard disk; loading and saving instruments, banks,
  sequences; dropping `.img` disks and `.efe` / `.efa` files on the window (files too big for a
  floppy go on a temporary SCSI hard disk).
- The **DOC II**, written from the ICS1399 (ES5504) data sheet: 25 voices, linear interpolation,
  the 4-pole filter, linear volume, loop / bi-directional / one-shot modes, the voice interrupts the
  OS uses as a timer, the panner and its output channels.
- **Sampling** from the audio interface (or a WAV file): the DUART timer paces DMA channel 0 from the
  DOC's A/D, as on the real unit, in continue mode for samples longer than 64K words, through the
  EPS's input compander, so samples come out clean. Settings › Input level (0 to +24 dB).
- **OEX-8** output expander: menu OEX, each of its 8 outputs off, mixed into the main outputs or sent
  to an output of the audio device.
- **SCSI** (SP-2 interface): hard disk and CD-ROM images (CD-ROMs in 512-byte blocks, as the EPS reads
  them), FORMAT SCSI DRIVE, COPY OS TO SCSI DRIVE, booting from SCSI. Images go in the `scsi` folder
  (`HD0.img` ... `CD5.iso`; the EPS itself is ID 3) or are mounted from menu SCSI; the EPS looks for
  drives when it starts, so reset it after a change. On the EPS: CMD > System > CHANGE STORAGE DEVICE.
- **Floppy Disks** and **SCSI Drives** pages (see below), **save states** (8 slots, States menu:
  Ctrl+Shift+1…8 saves, Ctrl+1…8 loads) and **Export Samples to WAV** (File menu).
- **Fast loading and saving:** while a file loads or saves the EPS runs as fast as the computer allows,
  with the sound muted meanwhile (Settings › Loading / saving).
- **MIDI In and Out**, MIDI Out at the MIDI cable's real rate.
- **Display colours** (View › Colour): besides the original, red, yellow, green, blue, pink, white,
  orange or purple.
- The front panel: buttons, the data entry and volume sliders, Patch Select, the display, the
  instrument LEDs, the floppy drive; the on-screen keyboard and wheels.

## Download

Get the latest release from the [Releases](../../releases) page. Windows and macOS have an
**installer** (with an uninstaller) and a **portable** package (a folder to unzip anywhere, nothing
installed); Linux has a portable package.

| | Installer | Portable |
|---|---|---|
| **Windows** (64-bit) | `EPS-Emulator-Windows-Setup.zip` | `EPS-Emulator-Windows-Portable.zip` |
| **macOS** (Apple Silicon and Intel, 11 or later) | `EPS-Emulator-macOS-Installer.zip` | `EPS-Emulator-macOS-Portable.zip` |
| **Linux** (x86_64, glibc 2.35 or later) | | `EPS-Emulator-Linux-x86_64.tar.gz` |

The installers ask for **your own ROMs and OS disk** (the upper and lower firmware and the OS disk
image, in either order) and copy them into the program's `roms` folder. They are not signed: on
Windows, if SmartScreen stops the installer, click *More info* › *Run anyway*; on macOS, right-click
it › **Open**. The portable packages hold `eps.exe` / `EPS.app`, the command-line version, the VST3
(and on macOS the Audio Unit) and the `roms` and `scsi` folders.

**Linux package:** unpack it anywhere (`tar xzf EPS-Emulator-Linux-x86_64.tar.gz`), copy your ROMs and OS disk
into its `roms` folder and start `./eps`. It needs a 64-bit PC with glibc 2.35 or later (Ubuntu 22.04,
Debian 12, Fedora 36...). Optional: `./install.sh` adds the program to your applications menu and the VST3
plug-in to `~/.vst3`, for you only (`./install.sh --remove` takes them away). The menus are at the top of the
window; the file and folder choosers use `zenity` or `kdialog`. More details: `README.txt` in the package.

## You need your own ROM and OS disk

Put the two ROM halves (`EPSm-2_41-upper.bin` / `EPSm-2_41-lower.bin`, or `eps-upper` / `eps-lower`,
`u27` / `u26`) and an OS disk image (`eps_os249.img`) in the `roms` folder next to the program. They
are not included.

## Floppy Disks and SCSI Drives pages

- **Floppy › Disk Library** (Ctrl+D): the floppy images of a folder drawn as 3.5" disks, with a label carrying
  the disk ID and its files (or a picture of the real label). Click one to put it in the drive.
- **SCSI › Drive Library** (Ctrl+Shift+D): the drive images of a folder drawn as hard disks, CD-ROMs (in their jewel
  case, with the cover when there is a picture of it), Zip, Jaz, SyQuest and MO disks. Click one to mount it on a
  SCSI ID (*Mount as* chooses hard disk, CD-ROM or removable); click an ID at the top to unmount it.
- Pictures of real labels and CD covers: `<image name>.png`/`.jpg` or `<disk ID>.png` next to the image, in a
  `labels` folder, or in the folder chosen in Settings › Folders.

## VST3 plug-in and Audio Unit

**EPS Emulator**, a VST3 instrument (Windows, macOS and Linux) and an Audio Unit (macOS: Logic Pro,
GarageBand; the VST3 in Steinberg's AU wrapper, it works the same way). The installers put them in
place (on Linux, `./install.sh`). It uses the app's ROMs, OS disk and settings (`eps.cfg`): run the app once first.

- Outputs: Main plus the OEX-8's eight outputs in pairs (OEX 1-2 ... 7-8: mixed into Main until the host
  activates them); a stereo input for sampling; MIDI In and MIDI Out.
- The editor has tabs at the top: **Panel**, **Floppy disks** (Disk Library) and **SCSI drives** (Drive Library).
  Disks can also be dropped on the panel.
- **Computer keyboard:** click the plug-in's window, then use the app's keys. The other keys and Ctrl / Cmd
  shortcuts are left to the host; **Keyboard: on / off** at the top right gives all the keys back to it.
- **Each project keeps its own machine:** the whole machine (memory, disks, settings) is saved with the
  project, with the folders chosen in the tabs, and on reopening it carries on exactly where it was.

To build it:

```sh
cmake -S plugin -B build-vst -DCMAKE_BUILD_TYPE=Release [-DVST3_SDK_ROOT=...] [-DSDL2_SOURCE_DIR=...]
cmake --build build-vst -j
```

## Building

Needs a C++17 compiler, CMake and SDL2 (or `-DEPS16_BUNDLED_SDL=ON` to build it from source).

```sh
cmake -S . -B build && cmake --build build -j     # app (eps) and command-line version (eps-cli)
```

Cross-compiling for Windows from Linux: see `mingw64.cmake.example`; link with `-static`
(`-DCMAKE_EXE_LINKER_FLAGS=-static`) so that the program needs no MinGW DLLs.

On macOS, `./build-mac.sh` builds the app, the VST3 and the Audio Unit and makes both packages. The
Windows packages are made by `installer/windows/package.sh`; `.github/workflows/windows.yml` shows the
whole cross-compiled build. The Linux package
is made by `installer/linux/package.sh` (`.github/workflows/linux.yml` lists the libraries it needs).

Panel and page lettering: `tools/make_panel_art.py` and `tools/make_ui_font.py` (GNU FreeSans); the
generated headers are in `src/`.

## Credits and licences

- This program is free software under the **GNU GPL v3** (`LICENSE`).
- **Musashi** 68000 core by Karl Stenerud; **RtMidi/RtAudio** by Gary P. Scavone; **SDL2** (zlib); **VST3 SDK**
  (MIT) and **VSTGUI** (BSD-3-Clause) by Steinberg; the macOS Audio Unit is built with Apple's
  **AudioUnitSDK** (Apache 2.0); the Windows installer is made with **NSIS**; GNU FreeFont FreeSans; the
  8x8 bitmap font by Daniel Hepper (public domain). Licence texts in `LICENSES/`.
- Ensoniq and EPS are trademarks of their owners. This project is not affiliated with them; the ROM
  and OS are not included.
