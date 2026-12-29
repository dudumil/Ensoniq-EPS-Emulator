// Ensoniq EPS (the original 13-bit "EPS Classic", keyboard and EPS-M rack): MC68000 @ 8 MHz,
// ES5504 DOC II, HD68440 DMAC, MC68681 DUART, WD1772 FDC, a 68HC11 keyboard / KPC processor that
// relays the front panel (keypad / display board) over DUART channel B.
//
// Memory map (main board schematic 4010007501, digital section):
//   000000-007FFF  OS RAM (bottom) - 2 x 62256 static RAM, 64 KB, the other half at FF8000-FFFFFF;
//                  the boot ROM overlaid at 0 for the reset vectors
//   200000-20001F  ES5504 DOC II
//   240000-2400FF  HD68440 DMAC
//   280000-28001F  MC68681 DUART (odd bytes): A = MIDI, B = keyboard / KPC
//   2C0000-2C0007  WD1772 FDC (odd bytes)
//   300000-3BFFFF  external devices 0-2 (the aux expansion connector: SP-2 SCSI ...)
//   580000-5FFFFF  internal sound RAM (16 x 41256: 256K words; the OS runs from it too)
//   600000-67FFFF  expansion sound RAM, 256K words (2X expander) - or 600000-7FFFFF, 1M words (4X)
//   C00000-C0FFFF  OS ROM (2 x 27256)
//   FF8000-FFFFFF  OS RAM (top)
#pragma once
#include "midi_held.h"
#include <cstdint>
#include <string>
#include <vector>
#include <deque>
#include <functional>
#include <mutex>
#include <atomic>
#include "duart.h"
#include "wd1772.h"
#include "hd63450.h"
#include "es5504.h"
#include "dac_out.h"
#include "adc_in.h"
#include "panel.h"
#include "scsi.h"

class Eps16 {
public:
    void snap(struct StateIO &s);          // save states (state_io.h)
    // Save states: the whole machine (not the ROM, not the disks: the floppy goes back in from its
    // file, the SCSI drives stay as they are). load_state() refuses a state made with other ROMs.
    std::vector<uint8_t> save_state();
    std::vector<uint8_t> save_state_raw();                     // (the same in two steps: the copy, quick,
    static std::vector<uint8_t> pack_state(const std::vector<uint8_t> &raw);   //  and the packing, done without the machine)
    bool load_state(const std::vector<uint8_t> &data, std::string *why = nullptr);
    Eps16();
    ~Eps16();
    Eps16(const Eps16 &) = delete;
    Eps16 &operator=(const Eps16 &) = delete;
    struct m68k_state *cpu68 = nullptr;     // this machine's 68000 (musashi/m68k.h)
    bool load_rom(const std::string &even, const std::string &odd);
    bool load_rom_dir(const std::string &dir);
    void set_wave_mb(int mb);              // sound memory: 1 = standard (256K words), 2 = 2X expander, 4 = 4X
    void reset();
    void run(int64_t clocks);
    uint64_t cycles() const { return total_cycles; }
    // Fast disk access: true while the floppy, a SCSI drive or the FB-2 has been written / read in the
    // last second (of the machine's time) and the sequencer is stopped (PLAY / REC off: songs keep their
    // timing). The front ends then run the machine as fast as the computer allows, without its sound, so
    // that files load and save sooner.
    bool disk_busy() const {
        // (not while a panel button is held: the OS times its auto-repeat - scrolling through the files
        // with an arrow held - with the machine's clock, which would run too fast)
        // (nor while MIDI goes out: a SysEx dump and the handshakes with the other end keep real time)
        return total_cycles - disk_clock < (uint64_t)cpu_clock && total_cycles - midi_clock >= (uint64_t)(cpu_clock / 2)
            && !seq_running() && !panel.any_held();
    }
    bool seq_running() const {               // PLAY annunciator, or REC / ODUB without STOP
        return panel.ind3[12] != 0 || ((panel.ind3[3] || panel.ind3[14]) && !panel.ind3[11]);
    }

    bool insert_disk(const std::string &path);
    void eject_disk();

    void feed_input(const float *lr, size_t frames, double rate);
    float in_peak = 0;
    float input_gain = 1.0f;               // the sampling input's gain before the A/D (Settings: Input level)

    // MIDI In. Patch Select from another Ensoniq (controller 70: 0x40 left, 0x20 right) also works the
    // Patch Select input of the panel, so that the edit pages show it (OO / *O / O* / **) as with the
    // buttons; the message still reaches the OS as MIDI
    void midi_in(uint8_t b) { duart.rx_byte(0, b); held.byte(b); watch_patch_select(b); }
    MidiHeld held;                     // the notes held by MIDI In: released when a state is loaded
    uint8_t ps_status = 0, ps_ctl = 0; int ps_got = 0;
    void watch_patch_select(uint8_t b);
    std::function<void(uint8_t)> midi_out;

    double out_rate = 44100.0;
    std::vector<float> audio;              // interleaved L/R at out_rate
    bool aux_to_main[3] = { true, true, true };
    std::vector<float> audio_aux;          // 6 channels when an output is taken out of the mix
    DacOut dac;                            // the channels' sample and holds, and the step to out_rate
    // OEX-8 outputs 1-8 (DOC II output channels 8-15): 0 = off (as without the expander), 1 = mixed
    // into the main outputs, 2 = an output of its own (audio_aux: 8 channels per frame)
    uint8_t oex_route[8] = {};
    bool aux_separate() const { for (uint8_t r : oex_route) if (r == 2) return true; return false; }
    bool fx_enabled = true;
    bool aux1_mix = true;                  // AUX 1 bus (OTIS channel 1) mixed dry into the main outputs
    bool bus_to_main[2] = { true, true };  // BUS 2 / BUS 3 reach the ESP (main mix); off = OEX-6 outputs only

    uint32_t read(uint32_t a, int sz);
    void     write(uint32_t a, uint32_t v, int sz);
    int      int_ack(int level);

    Duart   duart;
    Wd1772  fdc;
    Hd63450 dmac;
    ES5504  doc;                           // DOC II
    Panel   panel;
    Wd33c93 scsi;
    bool scsi_fitted = false;            // the SP-2 SCSI interface (WD33C93 at 300000, DMAC channel 1)

    std::vector<uint8_t> rom;
    std::vector<uint8_t> ram;              // OS RAM
    uint32_t ram_mask = 0xffff;
    // sound memory, CPU $580000-$7FFFFF as 16-bit words from $580000; wave_words of them are fitted
    static constexpr uint32_t WAVE_BASE = 0x580000;
    std::vector<uint16_t> wave;
    uint32_t wave_words = 0;

    double cpu_clock = 8000000.0;
    double doc_clock = 10000000.0;
    int esp_out_port = 1;                  // ESP serial output feeding the main DAC
    uint8_t op_pins = 0xff;                // DUART output pins
    // analog mux inputs (AN2-AN0): values 0..1023
    // (4051 inputs: Y0 pitch wheel, Y1 patch select buttons, Y2 mod wheel, Y3 volume, Y5 the data entry
    // slider, Y6 the sampling input (selected while the OS samples), Y7 the CV pedal)
    // Patch Select (Y1): the two buttons pull the input below 0 V; the OS decodes the reading against
    // -8192 / -16384 / -24576: none above, then RIGHT, LEFT, both (set_patch)
    uint8_t patch_bits = 0;                // bit 0 left, bit 1 right
    void set_patch(bool left, bool right) { patch_bits = (left ? 1 : 0) | (right ? 2 : 0); }
    enum { AN_PITCH = 0, AN_PATCH = 1, AN_MOD = 2, AN_VOLUME = 3, AN_SAMPLE_LO = 4, AN_DATA = 5, AN_SAMPLE = 6, AN_PEDAL = 7 };
    uint16_t analog[8] = { 512, 0, 0, 1023, 512, 627, 512, 1023 };

    bool trace_io = false, trace_unknown = true;
    uint32_t last_pc() const;
    // the 68000's word and long reads: RAM at once (inline), everything else through read()
    uint32_t read16(uint32_t a) {
        a &= 0xffffff;
        if ((a < 0x200000 || a >= 0xf80000) && !boot_overlay) { const uint32_t o = a & ram_mask; return (ram[o] << 8) | ram[(o + 1) & ram_mask]; }
        if (a >= WAVE_BASE && a < 0x800000) { const uint32_t w = (a - WAVE_BASE) >> 1; return w < wave_words ? wave[w] : 0xffff; }
        return read(a, 2);
    }
    uint32_t read32(uint32_t a) {
        a &= 0xffffff;
        if ((a < 0x200000 || a >= 0xf80000) && !boot_overlay) {
            const uint32_t o = a & ram_mask;
            return ((uint32_t)ram[o] << 24) | (ram[(o + 1) & ram_mask] << 16) | (ram[(o + 2) & ram_mask] << 8) | ram[(o + 3) & ram_mask];
        }
        if (a >= WAVE_BASE && a + 2 < 0x800000) { const uint32_t w = (a - WAVE_BASE) >> 1; return w + 1 < wave_words ? ((uint32_t)wave[w] << 16) | wave[w + 1] : 0xffffffff; }
        return read(a, 4);
    }
    void seed_pot_filter(uint16_t v);
    std::function<void(uint32_t)> on_instr;

private:
    uint64_t total_cycles = 0;
    uint64_t disk_clock = 0;
    uint64_t midi_clock = 0;           // last time a byte went out of MIDI Out (disk_busy)
    int samp_req = 0;                      // sampling: DMA requests from the DUART timer (SREQ)
    uint64_t in_clock = 0;                 // machine time of the last reading of the sampling input           // last time the floppy / SCSI / FB-2 was used (disk_busy)
    uint32_t disk_act = 0;
    double doc_acc = 0, duart_acc = 0;
    bool boot_overlay = true;
    bool irq_duart = false, irq_dmac = false, irq_doc = false;
    void update_ipl();
    void doc_frame();
    float next_input();
    uint64_t ser_clock = 0, ser_next = 0;  // OTIS clocks, for the serial word timing
    double esp_rate = 44643;
    std::mutex input_mx;
    std::deque<float> input;
    double input_rate = 44100, in_pos = 0;
    float in_last = 0;
    // The input filter (analog section, "INPUT FILTER"), run on the input at the computer's rate:
    // C51/R61 (1 uF, 100K: a 1.6 Hz high pass), the XR-1008 switched capacitor low pass (4th order;
    // fc = FCLK / 50, FCLK = 10 MHz / (2 (17 - L)) from the 74LS161 U37, L = CA0-CA2 of the DOC's
    // voices + AN1, which the OS sets for the sampling rate) and R64/C68 (one pole at 28 kHz before
    // U49c). Then the sample and hold (CHSTRB) takes it at the conversion's instant (the band-limited
    // value between the computer's samples, adc_in.h) and the DOC II's 13-bit converter decides it.
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run(double x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    Biquad in_flt[4];                      // XR-1008 (2 sections), RC post filter, (high pass in [3])
    int in_flt_code = -1; double in_flt_rate = 0;
    adc::Reader in_adc;                    // the filtered input between the computer's samples
    adc::Sar in_sar;                       // the DOC II A/D's 13-bit ladder
    adc::Rng in_noise{5504};
    bool in_sar_made = false;
    int16_t convert_input();               // one conversion of the sampling input
    // The input's compressor (before the sample and hold): the EPS samples companded. After sampling
    // ("DATA BEING PROCESSED") the OS expands every sample: magnitudes up to half scale through a
    // 2049-word table in the firmware, above that a straight line to full scale. The compressor is
    // the inverse of that expansion, built from the ROM at run time (no table here): in_comp[y] = the
    // compressed magnitude (0..4096) of an input magnitude y (0..4096).
    std::vector<float> in_comp;
    bool in_comp_made = false;
    void make_input_compressor();
    void design_input_filter(int code);
    double input_filter_fc() const;        // the XR-1008's cutoff now (Hz)
    int unknown_budget = 300;
    bool dskchg = false;                   // /DSKCHG pin state (true = high = no change)
    unsigned last_steps = 0;
    uint32_t io_read(uint32_t a, int sz);
    void io_write(uint32_t a, uint32_t v, int sz);
};

