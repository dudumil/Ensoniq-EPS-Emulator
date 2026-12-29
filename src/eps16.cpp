// Ensoniq EPS-16 Plus machine glue (see eps16.h for the memory map).
#include "state_io.h"
#include "u8file.h"
#include "eps16.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <mutex>

#define DBG(name) ([]() { static const bool f = getenv(#name) != nullptr; return f; }())
extern "C" {
#include "m68k.h"
}

static std::atomic<Eps16 *> dasm_machine{ nullptr };
#define MACHINE(u) static_cast<Eps16 *>(u)

extern "C" {
unsigned int m68k_read_memory_8(void *u, unsigned int a) { return MACHINE(u)->read(a, 1); }
unsigned int m68k_read_memory_16(void *u, unsigned int a) { return MACHINE(u)->read16(a); }
unsigned int m68k_read_memory_32(void *u, unsigned int a) { return MACHINE(u)->read32(a); }
void m68k_write_memory_8(void *u, unsigned int a, unsigned int v) { MACHINE(u)->write(a, v, 1); }
void m68k_write_memory_16(void *u, unsigned int a, unsigned int v) { MACHINE(u)->write(a, v, 2); }
void m68k_write_memory_32(void *u, unsigned int a, unsigned int v) { MACHINE(u)->write(a, v, 4); }
// (the disassembler is only used by the command-line tool, which has one machine)
unsigned int m68k_read_disassembler_8(unsigned int a) { return dasm_machine.load()->read(a, 1); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return dasm_machine.load()->read(a, 2); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return dasm_machine.load()->read(a, 4); }
int asr_int_ack(void *u, int level) { return MACHINE(u)->int_ack(level); }
void asr_reset_instr(void) {}
void asr_instr_hook(void *u, unsigned int pc) { if (MACHINE(u)->on_instr) MACHINE(u)->on_instr(pc); }
}

Eps16::~Eps16() {
    m68k_destroy(cpu68);
    Eps16 *me = this;
    dasm_machine.compare_exchange_strong(me, nullptr);
}

Eps16::Eps16() {
    dasm_machine = this;
    {   // (the first 68000 builds the core's opcode table)
        static std::mutex mx;
        std::lock_guard<std::mutex> g(mx);
        cpu68 = m68k_create(this);
    }
    ram.assign(0x10000, 0);
    set_wave_mb(1);
    duart.xtal = 5000000.0;           // X1 = 10 MHz / 2 (sequencer timer: 2500 x 2 / 5 MHz = 1 ms)
    duart.ip2_hz = 800000.0;          // IP2 = the 68000 E clock (8 MHz / 10)
    duart.baud[0] = duart.baud[1] = 31250.0;   // IP3/IP4 = 500 kHz (/16)
    duart.ip = 0x7f;
    duart.irq = [this](bool s) { irq_duart = s; update_ipl(); };
    duart.tx = [this](int ch, uint8_t b) {
        if (ch == 0) { midi_clock = total_cycles; if (midi_out) midi_out(b); }
        else {
            if (panel.log) fprintf(stderr, "[PANEL %.4f pc=%06x] %02x %c\n", total_cycles / cpu_clock, last_pc(), b, (b >= 0x20 && b < 0x7f) ? b : '.');
            panel.rx_from_cpu(b);
        }
    };
    duart.op_changed = [this](uint8_t opr) {
        uint8_t pins = ~opr;
        uint8_t old = op_pins; op_pins = pins;
        fdc.side = (pins & 0x02) ? 1 : 0;          // SSEL pin high = side 1
        if (DBG(EPS_DBG_OP) && old != pins) fprintf(stderr, "OP pins %02x pc=%06x t=%.4f\n", pins, last_pc(), total_cycles / cpu_clock);
    };
    panel.rack = !getenv("EPS_KBD");
    panel.eps = true;
    panel.send = [this](uint8_t b) { if (panel.log) fprintf(stderr, "[PANEL->CPU %.4f] %02x\n", total_cycles / cpu_clock, b); duart.rx_byte(1, b); };
    doc.irq_cb = [this](bool s) {
        if (s && DBG(EPS_DBG_DOCIRQ)) { static uint64_t n = 0, last = 0; n++; uint64_t sec = (uint64_t)(total_cycles / cpu_clock); if (sec != last) { fprintf(stderr, "DOCIRQ %llu/s\n", (unsigned long long)n); n = 0; last = sec; } }
        irq_doc = s; update_ipl(); };
    doc.read_sample_ctx = this;
    doc.read_sample_fn = [](void *ctx, uint32_t addr) -> uint16_t {
        // DOC II word addresses run from CPU $600000 (the sound RAM the OS sizes from there)
        const Eps16 *m = (const Eps16 *)ctx;
        const uint32_t w = addr + 0x40000;
        return w < m->wave_words ? m->wave[w] : 0;
    };
    // the DOC II's A/D, through the 4051 mux (AN0-AN2 = OP6, OP4, OP5): two's complement, full scale
    // +-32767; the sliders and the pedal give 0..+full scale, the sampling input is centred on 0
    doc.read_adc = [this]() -> int16_t {
        int sel = ((op_pins >> 6) & 1) | (((op_pins >> 4) & 1) << 1) | (((op_pins >> 5) & 1) << 2);
        // the sampling input is on two of the mux's inputs (X4 and X6): at the lower sampling rates the
        // OS needs AN1 for the input filter's clock (U37) and samples with AN1 low - channel 4
        if (sel == AN_SAMPLE || sel == AN_SAMPLE_LO) {
            return convert_input();
        }
        if (sel == AN_PATCH) {
            static const int16_t lv[4] = { 0, -20480, -12288, -28672 };   // none, left, right, both
            return lv[patch_bits & 3];
        }
        const uint16_t v = analog[sel] & 0x3ff;
        if (DBG(EPS_DBG_POT)) fprintf(stderr, "ADC %.4f op=%02x sel=%d -> %d pc=%06x\n", total_cycles / cpu_clock, op_pins, sel, v, last_pc());
        // the sliders and the pedal sit between 0 V and the negative reference: the OS reads them as
        // negative conversions. Data entry and volume: -(D2 + $A00) scaled, full at about -28800 (and clamped);
        // pedal: D2 + $5C00 scaled (0 at -23552, full at about -3400), below -28672 = no pedal
        if (sel == AN_DATA || sel == AN_VOLUME) return (int16_t)-(2304 + v * 29);   // (the top goes past full scale: the OS clamps, and averages the readings)
        if (sel == AN_PEDAL) return v >= 1023 ? (int16_t)-30000 : (int16_t)(-23800 + v * 20);
        return (int16_t)(v << 5);
    };
    dmac.mem_r8 = [this](uint32_t a) { return (uint8_t)read(a, 1); };
    dmac.mem_w8 = [this](uint32_t a, uint8_t v) { write(a, v, 1); };
    dmac.mem_r16 = [this](uint32_t a) { return (uint16_t)read(a, 2); };
    dmac.mem_w16 = [this](uint32_t a, uint16_t v) { write(a, v, 2); };
    // Sampling: the OS puts the DUART's counter/timer on OP3 (SREQ, OPCR = 04), which through Q3 is
    // the DMAC's channel 0 request: one transfer per timer period - the DOC II's A/D register into
    // the sound memory - at the sampling rate the OS set the timer to
    duart.ct_out = [this](bool level) {
        if (level && (duart.output_config() & 0x0c) == 0x04 && dmac.active(0)) {
            samp_req++;
        }
    };
    dmac.irq_cb = [this](bool s) { irq_dmac = s; update_ipl(); };
    fdc.drq_cb = [this](bool s) { dmac.set_req(0, s); };
    fdc.irq_cb = [this](bool s) { dmac.set_pcl(0, !s); };    // INTRQ -> Q1 -> /PCL0
    scsi.irq_cb = [this](bool s) { dmac.set_pcl(1, !s); };   // (assumed) WD33C93 INTRQ -> /PCL1
    if (DBG(EPS_DBG_FDC)) fdc.log = true;
    if (DBG(EPS_DBG_DMA)) dmac.log = true;
    if (DBG(EPS_DBG_SCSI)) scsi.log = true;
    if (DBG(EPS_DBG_PANEL)) panel.log = true;
    if (getenv("EPS_NOFX")) fx_enabled = false;
    if (getenv("EPS_NOAUX1")) aux1_mix = false;
    if (getenv("EPS_SLOWDISK")) fdc.fast = false;
    if (const char *e = getenv("EPS_AN")) { int i = 0; for (const char *p = e; *p && i < 8; i++) { analog[i] = atoi(p); p = strchr(p, ','); if (!p) break; p++; } }
    if (const char *e = getenv("EPS_ESPOUT")) esp_out_port = atoi(e);
}

void Eps16::set_wave_mb(int mb) {
    (void)mb; wave_words = 0x140000;   // (for now: the internal RAM and a 4X expander, $580000-$7FFFFF)
    wave.assign(wave_words, 0);
}

bool Eps16::load_rom(const std::string &even, const std::string &odd) {
    in_comp_made = false;                    // (the input compressor comes from the ROM)
    FILE *fe = u8fopen(even.c_str(), "rb"), *fo = u8fopen(odd.c_str(), "rb");
    if (!fe || !fo) { if (fe) fclose(fe); if (fo) fclose(fo); return false; }
    std::vector<uint8_t> e(0x8000), o(0x8000);
    size_t ne = fread(e.data(), 1, e.size(), fe), no = fread(o.data(), 1, o.size(), fo);
    fclose(fe); fclose(fo);
    if (ne != no || ne == 0) return false;
    rom.resize(ne * 2);
    for (size_t i = 0; i < ne; i++) { rom[i * 2] = e[i]; rom[i * 2 + 1] = o[i]; }
    // The two EPROMs given the wrong way round (the high one as the low one - dumps are not named
    // the same everywhere): the 68000 would fetch its reset vector byte-swapped and never start.
    // When only the other order gives a valid reset vector, the files are swapped here.
    auto vector_ok = [](const std::vector<uint8_t> &r) {
        if (r.size() < 8) return false;
        const uint32_t ssp = (uint32_t)r[0] << 24 | r[1] << 16 | r[2] << 8 | r[3], pc = (uint32_t)r[4] << 24 | r[5] << 16 | r[6] << 8 | r[7];
        return !(ssp & 1) && !(pc & 1) && pc < 0x1000000 && pc != 0;
    };
    if (!vector_ok(rom)) {
        std::vector<uint8_t> sw(rom.size());
        for (size_t i = 0; i < ne; i++) { sw[i * 2] = o[i]; sw[i * 2 + 1] = e[i]; }
        if (!vector_ok(sw)) { fprintf(stderr, "ROM: %s / %s is not a valid ROM pair\n", even.c_str(), odd.c_str()); rom.clear(); return false; }
        rom.swap(sw);
        fprintf(stderr, "ROM: the two files are the wrong way round - used swapped\n");
    }
    return true;
}

// The "upper" EPROM (U27) holds the even (high) bytes, the "lower" one (U26) the odd bytes.
bool Eps16::load_rom_dir(const std::string &dir) {
    static const char *pairs[][2] = {
        { "EPSm-2_41-upper.bin", "EPSm-2_41-lower.bin" },
        { "eps-upper.bin", "eps-lower.bin" },
        { "eps_hi.bin", "eps_lo.bin" },
        { "u27.bin", "u26.bin" },
    };
    for (auto &p : pairs)
        if (load_rom(dir + "/" + p[0], dir + "/" + p[1])) return true;
    return false;
}

void Eps16::reset() {
    held.clear();
    duart.reset();
    dmac.reset();
    fdc.reset();
    doc.reset();
    panel.reset();
    scsi.reset();
    // the WD33C93 interrupts once its own reset is complete: INTRQ -> /PCL1 sets PCT in
    // DMAC channel 1, which is how the boot ROM detects that the SCSI option is fitted
    if (scsi_fitted) scsi.raise(0x00);
    op_pins = 0xff;
    boot_overlay = true;
    irq_duart = irq_dmac = irq_doc = false;
    m68k_set_cpu_type(cpu68, M68K_CPU_TYPE_68000);
    m68k_pulse_reset(cpu68);
    total_cycles = 0; disk_clock = 0;
}

// The OS keeps a state block per slider (A2): state word, filtered value (+6) and a hysteresis
// window (+8 high, +10 low); a reading outside the window for a few scans counts as "the slider
// moved". The block starts zeroed, so the very first scans after boot saw the slider's resting
// position as a movement and the data entry slider jumped the selection (e.g. the file on the
// LOAD page) to wherever it sits. When the block is still untouched, seed the filter and the window
// with the current reading, as if the slider had been resting there: only a real move fires.
// Recognised by the code that reads the A/D:  move.w $200012,D2 / add.w (6,A2),D2 / roxr.w #1,D2.
void Eps16::seed_pot_filter(uint16_t v) {
    const uint32_t pc = last_pc();
    if (read(pc, 2) != 0x3439 || read(pc + 2, 2) != 0x0020 || read(pc + 4, 2) != 0x0012 ||
        read(pc + 6, 2) != 0xd46a || read(pc + 8, 2) != 0x0006 || read(pc + 10, 2) != 0xe252) return;
    const uint32_t a2 = m68k_get_reg(cpu68, M68K_REG_A2), a3 = m68k_get_reg(cpu68, M68K_REG_A3);
    if (a2 >= ram.size() || read(a2, 2) || read(a2 + 6, 2) || read(a2 + 8, 2) || read(a2 + 10, 2)) return;
    const int raw = (int16_t)(uint16_t)(v << 6), w = (int16_t)read(a3 + 2, 2);
    write(a2 + 6, (uint16_t)raw, 2);
    write(a2 + 8, (uint16_t)std::min(raw + w, 0x7fff), 2);
    write(a2 + 10, (uint16_t)std::max(raw - w, -0x8000), 2);
}

uint32_t Eps16::last_pc() const { return m68k_get_reg(cpu68, M68K_REG_PPC); }

// interrupt levels: DUART 3, DMAC 2 (both vectored), DOC II 1 (autovector)
void Eps16::update_ipl() {
    int l = irq_duart ? 3 : irq_dmac ? 2 : irq_doc ? 1 : 0;
    m68k_set_irq(cpu68, l);
}

int Eps16::int_ack(int level) {
    if (level == 3 && irq_duart) return duart.ivr_value();
    if (level == 2 && irq_dmac) { int v = dmac.irq_vector(); if (v >= 0) return v; }
    return M68K_INT_ACK_AUTOVECTOR;
}

uint32_t Eps16::io_read(uint32_t a, int sz) {
    if (sz == 4) return (io_read(a, 2) << 16) | io_read(a + 2, 2);
    uint32_t page = a & 0xfe0000;
    uint8_t v8 = 0xff;
    switch (page) {
    case 0x200000: {
        uint16_t v = doc.read((a >> 1) & 15);
        if (trace_io) fprintf(stderr, "DOC R %02x = %04x pc=%06x\n", (a >> 1) & 15, v, last_pc());
        return sz == 2 ? v : (a & 1) ? (v & 0xff) : (v >> 8);
    }
    case 0x240000: {
        uint32_t v = sz == 2 ? (dmac.read(a & 0xfe) << 8) | dmac.read((a & 0xfe) | 1) : dmac.read(a & 0xff);
        if (trace_io) fprintf(stderr, "DMAC R %06x = %x pc=%06x\n", a, v, last_pc());
        return v;
    }
    case 0x280000: v8 = duart.read((a >> 1) & 15); break;
    case 0x2c0000: v8 = fdc.read((a >> 1) & 3); break;
    case 0x300000:
        if (!scsi_fitted) return sz == 1 ? 0xff : 0xffff;
        v8 = scsi.read((a >> 1) & 1); break;
    case 0x340000:
        if (!scsi_fitted) return sz == 1 ? 0xff : 0xffff;
        v8 = scsi.dma_read(); break;
    default:
        if (trace_unknown && unknown_budget > 0) { unknown_budget--; fprintf(stderr, "?? R%d %06x pc=%06x\n", sz * 8, a, last_pc()); }
        return sz == 1 ? 0xff : 0xffff;
    }
    if (trace_io) fprintf(stderr, "IO R %06x = %02x pc=%06x\n", a, v8, last_pc());
    return sz == 1 ? ((a & 1) ? v8 : 0xff) : (0xff00 | v8);
}

void Eps16::io_write(uint32_t a, uint32_t v, int sz) {
    if (sz == 4) { io_write(a, v >> 16, 2); io_write(a + 2, v & 0xffff, 2); return; }
    uint32_t page = a & 0xfe0000;
    if (trace_io && page != 0x200000) fprintf(stderr, "IO W%d %06x = %x pc=%06x\n", sz * 8, a, v, last_pc());
    switch (page) {
    case 0x200000:
        if (trace_io) fprintf(stderr, "DOC W %02x = %04x pc=%06x\n", (a >> 1) & 15, v, last_pc());
        if (DBG(EPS_DBG_VOL)) { int r = (a >> 1) & 15; fprintf(stderr, "V %.5f p%02x r%d %04x sz%d pc=%06x sr=%04x\n", total_cycles / cpu_clock, doc.read(15), r, v, sz, last_pc(), m68k_get_reg(cpu68, M68K_REG_SR)); }
        if (sz == 2) doc.write((a >> 1) & 15, v);
        else if (a & 1) doc.write((a >> 1) & 15, v & 0xff, 0x00ff);
        else doc.write((a >> 1) & 15, (v & 0xff) << 8, 0xff00);
        return;
    case 0x240000:
        if (sz == 2) { dmac.write(a & 0xfe, v >> 8); dmac.write((a & 0xfe) | 1, v & 0xff); }
        else dmac.write(a & 0xff, v);
        return;
    }
    if (sz == 1 && !(a & 1)) return;          // 8-bit devices sit on D7-D0
    uint8_t b = v & 0xff;
    switch (page) {
    case 0x280000: duart.write((a >> 1) & 15, b); return;
    case 0x2c0000: fdc.write((a >> 1) & 3, b); return;
    case 0x300000: if (scsi_fitted) scsi.write((a >> 1) & 1, b); return;
    case 0x340000: if (scsi_fitted) scsi.dma_write(b); return;
    }
    if (trace_unknown && unknown_budget > 0) { unknown_budget--; fprintf(stderr, "?? W%d %06x = %x pc=%06x\n", sz * 8, a, v, last_pc()); }
}


uint32_t Eps16::read(uint32_t a, int sz) {
    a &= 0xffffff;
    if (a < 0x200000 || a >= 0xf80000) {
        if (boot_overlay && a < 8) {             // the reset vectors
            uint32_t v = 0; for (int i = 0; i < sz; i++) v = (v << 8) | rom[a + i];
            return v;
        }
        uint32_t o = a & ram_mask;
        if (sz == 1) return ram[o];
        if (sz == 2) return (ram[o] << 8) | ram[(o + 1) & ram_mask];
        return ((uint32_t)ram[o] << 24) | (ram[(o + 1) & ram_mask] << 16) | (ram[(o + 2) & ram_mask] << 8) | ram[(o + 3) & ram_mask];
    }
    if (a >= 0xc00000 && a < 0xc40000) {
        boot_overlay = false;
        uint32_t m = (uint32_t)rom.size() - 1, o = a & m;
        if (sz == 1) return rom[o];
        if (sz == 2) return (rom[o] << 8) | rom[(o + 1) & m];
        return ((uint32_t)rom[o] << 24) | (rom[(o + 1) & m] << 16) | (rom[(o + 2) & m] << 8) | rom[(o + 3) & m];
    }
    if (a >= WAVE_BASE && a < 0x800000) {
        if (sz == 4) return (read(a, 2) << 16) | read(a + 2, 2);
        const uint32_t w = (a - WAVE_BASE) >> 1;
        const uint16_t v = w < wave_words ? wave[w] : 0xffff;
        return sz == 2 ? v : (a & 1) ? (v & 0xff) : (v >> 8);
    }
    return io_read(a, sz);
}

void Eps16::write(uint32_t a, uint32_t v, int sz) {
    a &= 0xffffff;
    if (a < 0x200000 || a >= 0xf80000) {
        uint32_t o = a & ram_mask;
        if (sz == 1) ram[o] = v;
        else if (sz == 2) { ram[o] = v >> 8; ram[(o + 1) & ram_mask] = v; }
        else { ram[o] = v >> 24; ram[(o + 1) & ram_mask] = v >> 16; ram[(o + 2) & ram_mask] = v >> 8; ram[(o + 3) & ram_mask] = v; }
        return;
    }
    if (a >= 0xc00000 && a < 0xc40000) return;
    if (a >= WAVE_BASE && a < 0x800000) {
        if (sz == 4) { write(a, v >> 16, 2); write(a + 2, v & 0xffff, 2); return; }
        const uint32_t w = (a - WAVE_BASE) >> 1;
        if (w >= wave_words) return;
        if (DBG(EPS_DBG_WW)) { static uint32_t lastpc = 0; uint32_t pc = last_pc(); if (pc != lastpc) { lastpc = pc; fprintf(stderr, "WW %.4f %06x = %04x pc=%06x\n", total_cycles / cpu_clock, a, v & 0xffff, pc); } }
        if (sz == 2) wave[w] = v;
        else if (a & 1) wave[w] = (wave[w] & 0xff00) | (v & 0xff);
        else wave[w] = (wave[w] & 0x00ff) | ((v & 0xff) << 8);
        return;
    }
    io_write(a, v, sz);
}

// ------------------------------------------------------------------ audio
void Eps16::feed_input(const float *lr, size_t frames, double rate) {
    std::lock_guard<std::mutex> g(input_mx);
    input_rate = rate;
    for (size_t i = 0; i < frames; i++) input.push_back(0.5f * (lr[i * 2] + lr[i * 2 + 1]));
    size_t maxs = (size_t)(rate * 0.25);
    while (input.size() > maxs) input.pop_front();
}

// the filter clock code: U37 is loaded with CA0-CA2 (the DOC's channel lines: the OS gives all the
// voices the same low bits while it samples) and AN1 (DUART OP4)
static int fclk_code(const ES5504 &doc, uint8_t op_pins) { return (doc.voice_ca(0) & 7) | (((op_pins >> 4) & 1) << 3); }

double Eps16::input_filter_fc() const {
    const int L = fclk_code(doc, op_pins);
    return 10e6 / (2.0 * (17 - L)) / 50.0;
}

void Eps16::design_input_filter(int code) {
    in_flt_code = code; in_flt_rate = input_rate;
    const double fs = input_rate;
    auto lowpass = [&](Biquad &q, double f0, double Q) {          // bilinear, prewarped at f0
        f0 = std::min(f0, fs * 0.49);
        const double k = std::tan(M_PI * f0 / fs), n = 1.0 / (1.0 + k / Q + k * k);
        q.b0 = k * k * n; q.b1 = 2 * q.b0; q.b2 = q.b0;
        q.a1 = 2 * (k * k - 1) * n; q.a2 = (1 - k / Q + k * k) * n;
    };
    const double fc = 10e6 / (2.0 * (17 - code)) / 50.0;           // XR-1008: fclk / 50
    lowpass(in_flt[0], fc, 0.5412);                                // 4th order Butterworth
    lowpass(in_flt[1], fc, 1.3066);
    // R64 / C68 / R65 into U49c's inverting input (R67 10K feedback, R68 the link to it): C60 sits
    // on the virtual ground, so one pole, R64 || R65 with C68 (28 kHz), against the clock ripple
    {
        const double f0 = std::min(1.0 / (2 * M_PI * 2550.0 * 2200e-12), fs * 0.49);
        const double k = std::tan(M_PI * f0 / fs);
        in_flt[2].b0 = k / (1 + k); in_flt[2].b1 = in_flt[2].b0; in_flt[2].b2 = 0;
        in_flt[2].a1 = (k - 1) / (k + 1); in_flt[2].a2 = 0;
    }
    // C51 / R61: first order high pass at 1.6 Hz
    const double k = std::tan(M_PI * (1.0 / (2 * M_PI * 1e-6 * 100e3)) / fs);
    in_flt[3].b0 = 1 / (1 + k); in_flt[3].b1 = -in_flt[3].b0; in_flt[3].b2 = 0;
    in_flt[3].a1 = (k - 1) / (k + 1); in_flt[3].a2 = 0;
}

float Eps16::next_input() {
    // the input as it is at this moment of the machine's time (the A/D is read by the VU meter and
    // by the DMA at the OS's sampling rate: each reading takes the filtered input where it has got to)
    std::lock_guard<std::mutex> g(input_mx);
    const int code = fclk_code(doc, op_pins);
    if (code != in_flt_code || input_rate != in_flt_rate) {           // (keeps the filters' state)
        Biquad keep[4]; for (int i = 0; i < 4; i++) keep[i] = in_flt[i];
        design_input_filter(code);
        for (int i = 0; i < 4; i++) { in_flt[i].z1 = keep[i].z1; in_flt[i].z2 = keep[i].z2; }
    }
    const double dt = (total_cycles - in_clock) / cpu_clock;
    in_clock = total_cycles;
    in_pos += input_rate * (dt > 0.1 ? 0.1 : dt);
    while (in_pos >= 1.0 && !input.empty()) {
        in_last = input.front(); input.pop_front(); in_pos -= 1.0;
        float a = std::fabs(in_last); if (a > in_peak) in_peak = a;
        double y = in_flt[3].run(in_last);
        for (int i = 0; i < 3; i++) y = in_flt[i].run(y);
        in_adc.push((float)y);
    }
    if (in_pos >= 1.0) in_pos = 0;           // starved: hold the last value
    in_adc.design(0.46, 0.08, 96.0);         // (the band of the computer's input: nothing is lost)
    float v = 0;
    in_adc.read(in_pos, &v);
    return v;
}

void Eps16::make_input_compressor() {
    in_comp_made = true;
    in_comp.clear();
    // the expansion table: the run of 2049 non-decreasing words from 0, in steps of at most 8 (half
    // scale = 2048 in, about 1680 out), the longest one in the firmware
    auto word = [&](size_t i) { return (int)((rom[i] << 8) | rom[i + 1]); };
    size_t best = 0, best_at = 0, run = 0;
    for (size_t i = 2; i + 1 < rom.size(); i += 2) {
        const int d = word(i) - word(i - 2);
        run = (d >= 0 && d <= 8) ? run + 1 : 0;
        if (run > best) { best = run; best_at = i - run * 2; }
    }
    if (best < 2048 || word(best_at) != 0) { fprintf(stderr, "EPS: no input expansion table in the ROM (the input is not companded)\n"); return; }
    std::vector<double> e(4097);                     // the OS's expansion, magnitude in -> out (13-bit units)
    for (int m = 0; m <= 2048; m++) e[m] = word(best_at + 2 * m);
    const double slope = (4095.0 - e[2048]) / 2047.0, off = e[2048] - 2048.0 * slope;   // (to full scale)
    for (int m = 2049; m <= 4096; m++) e[m] = m * slope + off;
    // its inverse (where several inputs give one output: their middle), sampled at 0..4096
    std::vector<double> ys, ms;
    for (int m = 0; m <= 4096; ) {
        int k = m; while (k + 1 <= 4096 && e[k + 1] == e[m]) k++;
        ys.push_back(e[m]); ms.push_back(0.5 * (m + k)); m = k + 1;
    }
    ms[0] = 0;
    in_comp.resize(4097);
    size_t j = 0;
    for (int y = 0; y <= 4096; y++) {
        while (j + 2 < ys.size() && ys[j + 1] < y) j++;
        const double t = ys[j + 1] > ys[j] ? (y - ys[j]) / (ys[j + 1] - ys[j]) : 0;
        in_comp[y] = (float)std::clamp(ms[j] + t * (ms[j + 1] - ms[j]), 0.0, 4096.0);
    }
}

int16_t Eps16::convert_input() {
    // The DOC II's A/D (ICS1399 data sheet): a 13-bit R-2R ladder (A/D Iout, about 200 uA a step) into
    // an op amp virtual ground, an external comparator (A/D CMP) and the successive approximation
    // logic, 1.6 us a bit; the held input stays put meanwhile. The data sheet gives no linearity: a
    // plain ladder, no MSB trim, its worst step within an LSB. Noise about a third of an LSB.
    if (!in_sar_made) {
        in_sar.make(13, 5504, [](int j) { return 0.12 * std::sqrt(std::ldexp(1.0, j - 5)); }, 0.3, 0.9, false);
        in_sar_made = true;
    }
    if (!in_comp_made) make_input_compressor();
    double v = std::clamp((double)next_input() * input_gain, -1.0, 1.0);
    if (!in_comp.empty()) {                          // the compressor
        const double y = std::fabs(v) * 4096.0;
        const int i = std::min((int)y, 4095);
        const double c = in_comp[i] + (y - i) * (in_comp[i + 1] - in_comp[i]);
        v = std::copysign(c / 4096.0, v);
    }
    v += (0.3 / 4096.0) * in_noise.normal();
    return (int16_t)(in_sar.convert(std::clamp(v, -1.0, 1.0)) << 3);
}

// One DOC II frame. Output channels 0-7 reach the main outputs through the panner: CA0-CA2 switch
// three resistors (16K, 8.2K, 3.9K: weights 1, 2, 4) between the left (bit low) and the right (bit
// high) summing amplifiers (pan 0 = left). CA3 inhibits the panner: channels 8-15 are for the OEX-8 expander only
// (channel 8 + n = OEX-8 output n + 1; silent without it - the OS also parks its idle voices on
// channel 9).
void Eps16::doc_frame() {
    int32_t ch[16];
    esp_rate = doc.sample_rate(doc_clock);     // (the rate the sampling input is read at: one A/D reading per frame)
    doc.generate_frame(ch);
    double l = 0, r = 0;
    for (int c = 0; c < 8; c++) {
        if (!ch[c]) continue;
        const double wr = ((c & 1) + 2 * ((c >> 1) & 1) + 4 * ((c >> 2) & 1)) / 7.0;
        r += ch[c] * wr; l += ch[c] * (1.0 - wr);
    }
    for (int o = 0; o < 8; o++)               // OEX-8 outputs mixed into the main outputs (centre)
        if (oex_route[o] == 1 && ch[8 + o]) { l += ch[8 + o] * 0.5; r += ch[8 + o] * 0.5; }
    if (op_pins & 0x04) l = r = 0;          // OP2: MUTE (pin high = muted)
    // the volume slider sets the DOC II's D/A reference (VREF): an analog volume, before the outputs
    const float vol = (analog[AN_VOLUME] & 0x3ff) / 1023.0f;
    const float k = vol / 65536.0f;         // (the analog gain: room for several voices on one channel)
    float cur[DacOut::CH] = { (float)l * k, (float)r * k };
    for (int o = 0; o < 8; o++) cur[2 + o] = oex_route[o] == 2 ? ch[8 + o] * k : 0.0f;
    dac.push(cur, aux_separate(), doc.sample_rate(doc_clock), out_rate, audio, audio_aux);
}

// ------------------------------------------------------------------ disk
bool Eps16::insert_disk(const std::string &path) {
    if (fdc.has_disk()) fdc.save();
    bool ok = fdc.load(path);
    dskchg = false;                         // /DSKCHG stays low until the next step pulse
    return ok;
}

void Eps16::eject_disk() { fdc.eject(); dskchg = false; }

void Eps16::run(int64_t clocks) {
    int64_t target = total_cycles + clocks;
    m68k_set_hook(cpu68, on_instr ? 1 : 0);
    while ((int64_t)total_cycles < target) {
        int c = m68k_execute(cpu68, 16);
        if (samp_req > 0) {                      // (a sampling request from SREQ: one transfer)
            samp_req--;
            dmac.set_req(0, true); c += dmac.run(64); dmac.set_req(0, false);
        }
        if (dmac.active(0) || dmac.active(1)) c += dmac.run(64);
        total_cycles += c;
        fdc.run(c);
        if (scsi_fitted) dmac.set_req(1, scsi.dreq());
        duart_acc += c * (duart.xtal / cpu_clock);
        if (duart_acc >= 16) { duart.run(duart_acc); duart_acc = 0; }
        doc_acc += c * (doc_clock / cpu_clock);
        double frame_clocks = 16.0 * (doc.active_voices() + 1);
        while (doc_acc >= frame_clocks) { doc_acc -= frame_clocks; doc_frame(); }
        // drive status inputs
        duart.set_ip(0, fdc.has_disk());    // DSTAT: high = disk in the drive (the other way round from the EPS-16 Plus)
        if (fdc.step_count != last_steps) { last_steps = fdc.step_count; if (fdc.has_disk()) dskchg = true; }
        duart.set_ip(1, !dskchg);           // DSK CH: high after a disk change until the head steps (inverted on the EPS)
    }
    const uint32_t act = fdc.activity + scsi.activity.load(std::memory_order_relaxed);
    if (act != disk_act) { disk_act = act; disk_clock = total_cycles; }
}

void Eps16::watch_patch_select(uint8_t b) {
    if (b >= 0xf8) return;                                  // realtime bytes keep the running status
    if (b & 0x80) { ps_status = b; ps_got = 0; return; }
    if ((ps_status & 0xf0) != 0xb0) return;
    if (ps_got == 0) { ps_ctl = b; ps_got = 1; return; }
    ps_got = 0;                                             // (running status: the next pair)
    if (ps_ctl == 70) set_patch((b & 0x40) != 0, (b & 0x20) != 0);
}

// ------------------------------------------------------------------ save states
static uint64_t rom_id(const std::vector<uint8_t> &rom) {
    uint64_t h = 1469598103934665603ull; for (uint8_t b : rom) h = (h ^ b) * 1099511628211ull; return h;
}

void Eps16::snap(StateIO &s) {
    s.tag("EPS ");
    std::vector<uint8_t> cpu(m68k_state_size());
    if (s.saving) m68k_state_save(cpu68, cpu.data());
    s(cpu);
    if (!s.saving && s.ok && cpu.size() == m68k_state_size()) m68k_state_load(cpu68, cpu.data());
    s.part(duart); s.part(fdc); s.part(dmac); s.part(doc); s.part(panel); s.part(scsi);
    s.tag("MEM ");
    s(ram, wave);
    if (!s.saving) { ram_mask = (uint32_t)ram.size() - 1; wave_words = (uint32_t)wave.size(); }
    s(esp_out_port, op_pins, analog, patch_bits, total_cycles, disk_clock, midi_clock, samp_req, in_clock, doc_acc, duart_acc);
    s(boot_overlay, irq_duart, irq_dmac, irq_doc, ser_clock, ser_next, esp_rate, in_pos, in_last, dskchg, last_steps);
    s(ps_status, ps_ctl, ps_got, in_flt, in_flt_code, in_flt_rate);
    s.part(dac);
    s.tag("END ");
    if (!s.saving)        // (the drives' activity counters are not in the state: a change would count as disk activity)
        disk_act = fdc.activity + scsi.activity.load(std::memory_order_relaxed);
}

std::vector<uint8_t> Eps16::save_state_raw() {
    StateIO s; s.saving = true;
    s.out.reserve(ram.size() + wave.size() * 2 + (1 << 20));
    uint64_t id = rom_id(rom); s(id);
    std::string disk = fdc.has_disk() ? fdc.path : std::string(); s(disk);
    snap(s);
    s.tag("HELD"); s.part(held);          // (after the end: older versions do not read it)
    return std::move(s.out);
}
std::vector<uint8_t> Eps16::pack_state(const std::vector<uint8_t> &raw) { return StateIO::pack(raw, "EPS"); }
std::vector<uint8_t> Eps16::save_state() { return pack_state(save_state_raw()); }

bool Eps16::load_state(const std::vector<uint8_t> &data, std::string *why) {
    auto fail = [&](const char *w) { if (why) *why = w; return false; };
    std::vector<uint8_t> raw;
    if (!StateIO::unpack(data, "EPS", raw)) return fail("not an EPS save state (or a damaged one)");
    StateIO s; s.saving = false; s.p = raw.data(); s.e = raw.data() + raw.size();
    uint64_t id = 0; std::string disk; s(id, disk);
    if (!s.ok) return fail("damaged save state");
    if (id != rom_id(rom)) return fail("the save state was made with other ROMs");
    // the floppy: the one of the state goes back in from its file (unless it is in already)
    bool missing = false;
    if (!disk.empty() && (!fdc.has_disk() || fdc.path != disk)) missing = !insert_disk(disk);
    else if (disk.empty() && fdc.has_disk()) eject_disk();
    StateIO before; before.saving = true; snap(before);
    snap(s);
    if (!s.ok) {           // half of it may be in: the machine goes back to what it was, and restarts
        StateIO b; b.saving = false; b.p = before.out.data(); b.e = b.p + before.out.size();
        snap(b); reset();
        return fail("damaged save state, or one made on another kind of computer (the machine was restarted)");
    }
    // the notes that were held when the state was made: nobody holds them any more
    held.clear();
    if (s.p < s.e) { s.tag("HELD"); s.part(held); if (!s.ok) held.clear(); }
    else if (doc.voices_running()) held.assume_all();
    for (uint8_t b : held.release()) duart.rx_byte(0, b);
    if (why) *why = missing ? "the disk " + disk + " was not found: the drive is empty" : std::string();
    return true;
}
