// Ensoniq ES5504 "DOC II" digital sound generator (EPS, EPS-M), written from the ICS1399 data sheet
// (the same chip, rebadged): 25 voices, linear interpolation, a 4-pole digital filter per voice,
// a 12-bit volume multiplying D/A, a 13-bit successive approximation A/D converter.
//
//   reg 15  PAGE: 0-24 = voice registers, 32-56 = the voice's filter storage
//   reg 14  IRQV: bit 7 = IRQ line (low = pending), bits 4-0 = voice; reading it clears it
//   reg 13  ACT: number of voices - 1; each voice takes 16 clocks (1.6 us at 10 MHz)
//   reg 12  A/D: the result in bits 15-3 (B12-B0); bit 2 reads 1
//   voice registers:
//     0  CR: STOP0 STOP1 STRT(A/D) LPE BLE IRQE DIR IRQ (bits 0-7; DIR = 1: decrementing)
//     1  FC: 6.9 fixed point, left justified (bits 15-1)
//     2,3  loop START, 4,5  loop END: high = 13 bits right justified, low = 11 bits left justified
//     6  K2   7  K1   8  VOL: 12 bits, left justified (bits 15-4)
//     9  CA: output channel (bits 3-0), LP3 (bit 4), LP4 (bit 5)
//     10,11  ACC: 13 + 16 bits = a 20.9 address
// Unused bits read back as ones.
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>

class ES5504 {
public:
    ES5504();
    void reset();

    uint16_t read(int reg);
    void     write(int reg, uint16_t data, uint16_t mask = 0xffff);

    // one pass over all active voices; out[c] = the 16 output channels
    void generate_frame(int32_t out[16]);

    int  active_voices() const { return m_active; }
    uint8_t voice_ca(int v) const { return m_voice[v & 31].ca; }
    double sample_rate(double clock) const { return clock / (16.0 * (m_active + 1)); }

    // a 16-bit word of sound memory (20-bit word address)
    uint16_t (*read_sample_fn)(void *ctx, uint32_t addr) = nullptr;
    void *read_sample_ctx = nullptr;
    std::function<int16_t()> read_adc;                             // the converter's input (signed, full scale +-32767)
    std::function<void(bool)> irq_cb;
    bool irq_pending() const { return !(m_irqv & 0x80); }
    void dump(FILE *f) const;
    bool voices_running() const;       // a voice plays: not stopped, its volume up
    void snap(struct StateIO &s);          // save states (state_io.h)

private:
    // The converters of each voice (data sheet, "ANALOG OUTPUTS"): the 12-bit volume ladder (VOLOUT,
    // about 400 uA a step) through an op amp gives the reference of the 13-bit waveform ladder
    // (SIG+ / SIG-): an analog multiplication. Each ladder's bits have small weight errors; the
    // waveform ladder's MSB is trimmed (MSB Adjust, against zero crossing distortion).
    float sig_lv[8192], vol_lv[4096];      // analog value of each code (16-bit units / 0..1)
    void make_ladders();
    struct Voice {
        uint8_t  control = 3;
        uint16_t fc = 0;               // as written (6.9 in bits 15-1)
        uint32_t start = 0, end = 0;   // 20.9 (the low 5 bits stay 0)
        uint32_t accum = 0;            // 20.9
        uint16_t k1 = 0, k2 = 0, vol = 0;
        uint8_t  ca = 0;               // channel, LP3, LP4
        int32_t  o1n1 = 0, o2n1 = 0, o2n2 = 0, o3n1 = 0, o3n2 = 0, o4n1 = 0;
    } m_voice[32];
    // a stopped voice whose filters have settled gives the same output every time: it is kept here
    // until its registers or the sample words under it change (not in the save states)
    struct Settled { bool on = false; int32_t s1 = 0, s2 = 0, out = 0; } m_settled[32];

    int m_active = 24;
    uint8_t m_irqv = 0x80;
    uint8_t m_page = 0;
    uint16_t m_adc = 0;                // the last conversion (bits 15-3)

    void generate_voice(Voice &v, int32_t *out);
};
