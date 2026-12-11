ENSONIQ EPS EMULATOR FOR macOS (Apple Silicon and Intel) - APP, VST3 AND AUDIO UNIT
===================================================================================

The original 13-bit EPS, with the EPS-M rack panel. The app and the plug-ins are universal: they run on
Apple Silicon and on Intel Macs (macOS 11 or later). Get the packages from the release page, or from
GitHub Actions (https://github.com/dudumil/Ensoniq-EPS-Emulator/actions > "macOS" workflow > latest
green run > "Artifacts" at the bottom).

OPTION A1 - installer (EPS-Emulator-macOS-Installer.dmg)
   1. Open the .dmg, then "Install EPS Emulator". It is not signed by Apple: if macOS refuses to open it,
      right-click it > Open (or System Settings > Privacy & Security > "Open Anyway").
      Have your own ROMs and OS disk ready: before installing it asks for the two firmware files
      (.bin, the "upper" and "lower" EPROMs, in either order) and the OS disk image (.img, .hfe, .ede or
      .eda), and stops without them.
   2. It installs (the plug-ins can be left out with "Customize"):
         Applications > EPS Emulator   the app, roms/ (with your ROMs and OS disk) and scsi/, READMEs and
                                       "Uninstall EPS Emulator"
         /Library/Audio/Plug-Ins/VST3/EPS.vst3            the VST3 plug-in
         /Library/Audio/Plug-Ins/Components/EPS.component the Audio Unit (Logic Pro, GarageBand)
   3. Open the app: it and the plug-ins use the ROMs and the OS disk in Applications > EPS Emulator > roms.
   4. To remove it, open "Uninstall EPS Emulator" in that folder: it can keep your ROMs, disk images and
      settings.

OPTION A2 - portable package (EPS-Emulator-macOS-Portable.zip, nothing installed)
   1. Unzip it. The folder EPS-macOS contains:
         EPS.app                the app
         roms/                  put the ROMs and the OS disk image here
         scsi/                  SCSI disk / CD-ROM images (HD0.img, CD5.iso, ...)
         VST3/EPS.vst3          the VST3 plug-in
         AU/EPS.component       the Audio Unit (Logic Pro, GarageBand)
         README.txt, README.md, licenses/
      Keep the app, roms/ and scsi/ together in this folder: the app looks for roms/ and scsi/ next to
      itself.
   2. Remove the "downloaded from the internet" flag once (Terminal; drag the folder onto the window
      after typing the command and a space to fill in the path):
         xattr -dr com.apple.quarantine EPS-macOS
   3. Put the ROM files (eps-upper.bin and eps-lower.bin, e.g. EPSm-2_41-upper.bin / -lower.bin) and the
      OS disk (os249.img) in roms/, then open the app. If the ROMs are still not found, the app lists the
      folders it searched and offers "Choose folder...": pick the folder with the ROMs; it is remembered.
   4. Plug-ins: copy VST3/EPS.vst3 to ~/Library/Audio/Plug-Ins/VST3/ and AU/EPS.component to
      ~/Library/Audio/Plug-Ins/Components/ (Finder: Go > Go to Folder...).
      Open the app once first: the plug-ins then use the same ROMs, OS disk and scsi folder.

OPTION B - build it yourself on your Mac
   1. Install Apple's Command Line Tools (xcode-select --install) and CMake (brew install cmake, or the
      .dmg from https://cmake.org/download/).
   2. Optionally copy your ROMs and OS disk into the "roms" folder (next to this file): they are then
      bundled into the app and the plug-in.
   3. In Terminal, inside this folder:  ./build-mac.sh
      It takes a few minutes the first time (it downloads the VST3 SDK and SDL2). Results in dist/:
      EPS.app, eps16-cli, EPS-Emulator-macOS-Portable.zip and EPS-Emulator-macOS-Installer.dmg; the
      plug-ins are installed in ~/Library/Audio/Plug-Ins.

THE APP
   - The first time you use the audio input, macOS asks for microphone permission.
   - Floppy disks: drag images onto the window, or Floppy > Disk Library. Single instruments (.efe)
     too (they go on a temporary floppy). HxC / Gotek .HFE and Giebler .EDE / .EDA images work too.
   - SCSI: the "scsi" folder (HD0.img, CD5.iso, ...; the EPS itself is ID 3), images dragged onto the
     window, or SCSI > Drive Library. The EPS looks for drives when it starts: reset it after a change.
     On the EPS: CMD > System > CHANGE STORAGE DEVICE.
   - Sampling goes through a model of the EPS's converter (input filter, sample and hold, the DOC II's
     13-bit converter); the outputs through the DOC II's own converters and sample and holds.
   - OEX-8 output expander: menu OEX, each output off, mixed into Main or sent to an output of the
     audio device.
   - Fast loading and saving (Settings > Loading / saving): while a file loads or saves the EPS runs
     at full speed with the sound muted (not while the sequencer plays).

THE VST3 PLUG-IN AND THE AUDIO UNIT (instrument)
   - The VST3 appears as "EPS Emulator" in any VST3 host. Logic Pro and GarageBand use the Audio Unit
     (Instrument > AU Instruments > EPSemu > EPS Emulator). Both work the same way (the Audio Unit wraps
     the VST3).
   - Outputs: Main plus the OEX-8's outputs in pairs (OEX 1-2 ... 7-8, mixed into Main until the host
     activates them); a stereo input for sampling; MIDI In and MIDI Out.
   - Tabs at the top: Panel, Floppy disks and SCSI drives.
   - The plug-in uses the app's settings and files: to change them, open the app.

The EPS ROM and operating system are not included.
