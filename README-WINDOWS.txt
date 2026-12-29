ENSONIQ EPS EMULATOR FOR WINDOWS (the original 13-bit EPS, with the EPS-M rack panel)
====================================================================================

THIS SOFTWARE IS FREE AND OPEN SOURCE. IF YOU PAID FOR IT, YOU WERE SCAMMED
AND SHOULD DEMAND YOUR MONEY BACK.

Requires Windows 10 or 11 (64-bit). No DLLs needed.

INSTALLER OR PORTABLE
   EPS-Emulator-Windows-Setup.exe asks for your ROMs (the upper and lower
   firmware, .bin) and OS disk image (.img, .hfe, .ede or .eda), copies them into
   the program's roms folder (where the program and the VST3 plug-in find them)
   and does not go on without them. It installs the program in
   C:\Program Files\EPS Emulator (its roms and scsi folders are made writable
   for you), the VST3 plug-in in C:\Program Files\Common Files\VST3 (optional),
   Start menu shortcuts and a desktop shortcut. Uninstall with Settings > Apps
   or the Start menu: it asks whether to keep your ROMs, disk images and
   settings.
   EPS-Emulator-Windows-Portable.zip is the same program in a folder: unzip it
   anywhere, nothing is installed (delete the folder to remove it).
   Windows may warn that the installer or the program is from an unknown
   publisher (they are not signed): "More info" > "Run anyway".

1. Copy into the "roms" folder (next to eps.exe):
     eps-upper.bin    (the "upper" EPROM, e.g. EPSm-2_41-upper.bin)
     eps-lower.bin    (the "lower" EPROM, e.g. EPSm-2_41-lower.bin)
     os249.img        (OS 2.49 floppy disk image)
   The two ROM files the other way round also work (the emulator swaps them).

2. Double-click eps.exe. With no other disk it uses the OS disk in roms
   (or, if there is no os249.img, the only disk image in the folder).
   You see "LOADING SYSTEM" and then "NO INSTRUMENTS".

LOADING AN INSTRUMENT
   Insert the disk (drag the .img onto the window, or Floppy > Disk Library),
   press LOAD, choose the file with the arrows, then an instrument button.

SAMPLING
   Choose the audio input in Settings (Sampler input). The sampling input goes
   through a model of the EPS's own converter: the input filter of the main
   board, the sample and hold and the 13-bit converter inside the DOC II.

OUTPUTS
   The outputs go through the DOC II's own converters (each voice's 13-bit
   waveform converter with its 12-bit volume converter) and the channels'
   sample and holds. The OEX-8 output expander: menu OEX, each of its 8 outputs
   off, mixed into the main outputs or sent to an output of the audio device.

SETTINGS (menu Settings)
   Audio driver (WASAPI, DirectSound, ASIO or SDL), output, sample rate and
   buffer; sampler input; MIDI In / Out; SCSI drives; folders (floppy images,
   SCSI drive images, label pictures and CD covers). Each field opens a list
   with all the choices (click, or Enter); Arrows/Tab move between fields,
   A applies, Esc closes. If there are audio dropouts, increase the buffer.

FLOPPY DISKS
   Drag an .img file onto the window (= inserting the disk), or use
   Floppy > Disk Library (the images of a folder drawn as 3.5" disks: click one
   to put it in the drive). Single instruments (.efe): drag them onto the
   window; they are put on a temporary disk that goes into the drive.
   HxC / Gotek .HFE and Giebler .EDE / .EDA images work too; changes are written
   back in the same format.

SCSI
   Put images in the "scsi" folder (HD0.img = disk on ID 0, CD5.iso = CD on
   ID 5; the EPS itself is ID 3), drag them onto the window or use
   SCSI > Drive Library. The EPS looks for drives when it starts: reset it after
   a change. To use them: CMD > System > CHANGE STORAGE DEVICE. An empty file is
   formatted with FORMAT SCSI DRIVE. Saves go straight to the image.

FAST LOADING AND SAVING
   While a file is loaded or saved the EPS runs as fast as the computer allows,
   with the sound muted meanwhile. While the sequencer plays or records it stays
   at real speed. Settings > Loading / saving: "Fast" (default) or real speed.

ROMS NOT FOUND
   If the ROMs are not found, eps.exe lists the folders it searched and offers
   "Choose folder...": pick the folder with the ROM files; it is remembered.

COMMAND LINE OPTIONS
   eps.exe --list-audio          list audio drivers and devices
   eps.exe --list-midi           list MIDI ports
   eps.exe --no-scsi             no SCSI option
   eps.exe other.img             boot with another disk
   eps-cli.exe                   version without a window (tests, WAV recording)

VST3 PLUG-IN (VST3 folder)
   1. (The installer does this.) Copy the whole VST3\EPS.vst3 folder to
        C:\Program Files\Common Files\VST3
   2. Open eps.exe once: the plug-in then uses the same files (ROMs and OS
      disk from the roms folder, scsi folder) and the app's settings.
   3. In the host, rescan plug-ins and open "EPS Emulator".
   - Outputs: Main plus the OEX-8's outputs in pairs (OEX 1-2 ... 7-8, mixed
     into Main until the host activates them); a stereo input for sampling.
   - Tabs at the top: Panel, Floppy disks and SCSI drives.

The EPS ROM and operating system are not included.
Component licenses are in the "licenses" folder. ASIO support uses the
Steinberg ASIO SDK (available under GPLv3), so this program is GPLv3.
ASIO and VST are registered trademarks of Steinberg Media Technologies GmbH.
The plug-in uses the VST3 SDK (MIT license), VSTGUI (BSD-3-Clause license)
and SDL2 (zlib license). The panel lettering is rendered from GNU FreeSans
(GPLv3 with the font exception).
