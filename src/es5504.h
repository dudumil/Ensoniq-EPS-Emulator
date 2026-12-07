// Ensoniq ES5504 "DOC II" wavetable voice generator (EPS, EPS-M).
//
// No data sheet was at hand: the register model below is what the EPS boot ROM (EPS-M 2.41) and
// O.S. 2.49 do with the chip, read alongside the main board schematic, and it follows its successor,
// the ES5505 OTIS, wherever the EPS code shows the two agree:
//   reg 15  page: 0x00-0x18 = voice registers, 0x20-0x38 = the voice's filter storage
//   reg 14  (read) IRQ voice: bit 7 low = pending, bits 4-0 = voice; reading clears it
//   reg 13  ACT: number of voices - 1 (the frame lasts 16 clocks per voice: 10 MHz / (16 x (ACT+1)))
//   reg 12  the A/D converter (the sliders, the pedal and the sampling input, through the 4051 mux)
//   voice registers (page = voice):
//     0  CR: STOP0 STOP1 - LPE BLE IRQE DIR IRQ (bits 0-7, as the OTIS)
//     1  FC: frequency, 7.9 fixed point (words per frame)
//     2,3  START (loop start), 4,5  END (loop end), 10,11 ACC - addresses as 20.9 (hi: bits 28-16)
//     6  VOL: amplitude (16-bit)   7  K1: filter coefficient   8  K2
//     9  CA: output channel in bits 3-0 (0-7: the main outputs through the panner, 8-15: the OEX-8)
// The EPS keeps its samples back to front in memory: a voice normally runs DOWN through the
// addresses (DIR = 0) from the end of the wavesample, and loops from START back up to END.
// Sample words are 16 bits, of which the EPS uses the top 12-13.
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
    double sample_rate(double clock) const { return clock / (16.0 * (m_active + 1)); }

    // a 16-bit word of sound memory (20-bit word address)
    uint16_t (*read_sample_fn)(void *ctx, uint32_t addr) = nullptr;
    void *read_sample_ctx = nullptr;
    std::function<uint16_t()> read_adc;                            // the A/D (16-bit, left justified)
    std::function<void(bool)> irq_cb;
    bool irq_pending() const { return !(m_irqv & 0x80); }
    bool interpolate = true;
    void dump(FILE *f) const;

private:
    struct Voice {
        uint16_t control = 3;
        uint32_t freq = 0;             // 7.9
        uint32_t start = 0, end = 0;   // 20.9
        uint32_t accum = 0;
        uint16_t k1 = 0xfff0, k2 = 0;
        uint16_t vol = 0;
        uint16_t ca = 0;
        int32_t  o1n1 = 0, o2n1 = 0, o2n2 = 0, o3n1 = 0, o3n2 = 0, o4n1 = 0;
    } m_voice[32];

    int m_active = 24;
    uint8_t m_irqv = 0x80;
    uint8_t m_page = 0;
    uint16_t m_adc_latch = 0;

    void generate_voice(Voice &v, int32_t *out);
};
