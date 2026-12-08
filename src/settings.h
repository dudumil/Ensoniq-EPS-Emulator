// Front-end settings (audio, MIDI), stored as "key=value" lines in eps16.cfg.
#pragma once
#include <string>

struct Settings {
    // audio
    std::string audio_api;             // "" = first available driver
    std::string audio_out;             // device name, "" = default
    std::string audio_in;              // device name, "" = no input
    unsigned rate = 0;                 // 0 = device default
    unsigned buffer = 256;
    int in_gain_db = 12;               // the sampler input's gain (0 / 6 / 12 / 18 / 24 dB)
    int in_left = 0, in_right = 0;     // input channel (0-based) of the sampler (mono: in_right = in_left)
    int main_pair = 0;                 // output pair for the main outputs (0 = outs 1-2)
    int aux_pair[3] = { -1, -1, -1 };  // (EPS-16 Plus OEX-6: not used here)
    int oex_out[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };   // OEX-8 outputs: device channel (0-based), -1 = off, -2 = mixed into main
    // MIDI (port names, "" = none)
    std::string midi_in, midi_out;
    bool midi_in_set = false;          // false: use the first input port, like earlier versions
    int kbd_channel = 9;               // MIDI channel of the on-screen keyboard and wheels (1-16)
    bool midi_remap = true;            // MIDI In channel messages go to kbd_channel
    // window
    bool dac_tda = true;               // outputs through the TDA1541A converters (else a perfect converter)
    int colour = 0;                    // display colour, index in DISPLAY_COLOURS (display_colours.h)
    bool show_keyboard = true;         // strip with the wheels, Patch Select and the keyboard
    // SCSI drives: folder with ZuluSCSI-style images (HD0.img, CD5.iso ...); "" = the "scsi" folder
    // next to the program
    std::string scsi_dir;
    // the program's own folder, recorded at start so that the VST3 plug-in finds the same files
    std::string app_dir;
    // folder of the ROMs chosen by the user when they were not found ("" = none)
    std::string rom_dir;
    // start-up: false = the OS is loaded from the OS disk image (floppy); true = no floppy at start, the machine
    // boots from a SCSI drive
    bool boot_scsi = false;
    // FB-2 Flash Bank fitted (its contents: flashbank/fb2.bin next to the program, see FlashBank::file_for)
    bool flash_bank = false;
    // memory mod (experimental): 2 MB of RAM on the J2 connector (OTIS bank 0) instead of the FB-2
    bool bank0_ram = false;
    // fast disk access: while a file is loaded or saved (floppy, SCSI or FB-2, sequencer stopped) the machine
    // runs as fast as the computer allows, without sound (see Eps16::disk_busy)
    bool fast_disk = true;

    std::string path;                  // file the settings were loaded from / are saved to
    bool load(const std::string &file);
    bool save() const;
};
