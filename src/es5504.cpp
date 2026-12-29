#include "es5504.h"
#include "state_io.h"
#include "adc_in.h"
#include <algorithm>
#include <cmath>

namespace {
enum : uint8_t {
    CR_STOP0 = 0x01, CR_STOP1 = 0x02, CR_STRT = 0x04, CR_LPE = 0x08, CR_BLE = 0x10,
    CR_IRQE = 0x20, CR_DIR = 0x40, CR_IRQ = 0x80,
    CR_STOPMASK = CR_STOP0 | CR_STOP1,
};
constexpr uint32_t ACC_MASK = (1u << 29) - 1;
constexpr int FRAC = 9;

// the data sheet's one-pole sections; K is the 12-bit coefficient (bits 15-4)
//   low pass:  Yn = K (Xn - Yn-1) + Yn-1          (K / 4096)
//   high pass: Yn = Xn - Xn-1 + K Yn-1            (K / 8192 + 0.5: "an offset of .5 has been added")
inline int32_t lowpass(int32_t x, uint16_t k, int32_t y1) {
    return ((int32_t)(k >> 4) * (x - y1) / 4096) + y1;
}
inline int32_t highpass(int32_t x, uint16_t k, int32_t y1, int32_t x1) {
    return x - x1 + ((int32_t)(k >> 4) * y1) / 8192 + y1 / 2;
}
inline int32_t clamp16(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
}

ES5504::ES5504() { make_ladders(); reset(); }

void ES5504::make_ladders() {
    adc::Rng r(1399);
    double es[13], ev[12];
    for (int attempt = 0; attempt < 2000; attempt++) {      // waveform: worst step within 0.3 - 0.8 LSB
        for (int j = 0; j < 13; j++) es[j] = 0.12 * std::sqrt(std::ldexp(1.0, j - 5)) * r.normal();
        double sum = 0; for (int j = 0; j < 12; j++) sum += es[j];
        es[12] = sum + 0.05 * r.normal();                   // (MSB Adjust)
        double worst = 0; sum = 0;
        for (int k = 1; k < 13; k++) { sum += es[k - 1]; worst = std::max(worst, std::fabs(es[k] - sum)); }
        if (worst >= 0.3 && worst <= 0.8) break;
    }
    for (int j = 0; j < 12; j++) ev[j] = 0.12 * std::sqrt(std::ldexp(1.0, j - 5)) * r.normal();
    const double mid = 4096 + es[12];
    for (int c = 0; c < 8192; c++) {                        // c: offset binary (0x1000 = 0)
        double v = 0;
        for (int j = 0; j < 13; j++) if (c & (1 << j)) v += std::ldexp(1.0, j) + es[j];
        sig_lv[c] = (float)((v - mid) * 8.0);
    }
    for (int c = 0; c < 4096; c++) {
        double v = 0;
        for (int j = 0; j < 12; j++) if (c & (1 << j)) v += std::ldexp(1.0, j) + ev[j];
        vol_lv[c] = (float)(std::max(v, 0.0) / 4096.0);
    }
}

void ES5504::reset() {
    for (Settled &t : m_settled) t.on = false;
    for (auto &v : m_voice) v = Voice{};
    m_active = 24; m_irqv = 0x80; m_page = 0; m_adc = 0;
}

void ES5504::generate_voice(Voice &v, int32_t *out) {
    uint32_t acc = v.accum & ACC_MASK;
    // fetch S1 at the accumulator and S2 at accumulator + 1; SF = S1 + ACCfr (S2 - S1)
    const uint32_t a = acc >> FRAC;
    const int32_t s1 = (int16_t)read_sample_fn(read_sample_ctx, a & 0xfffff);
    const int32_t s2 = (int16_t)read_sample_fn(read_sample_ctx, (a + 1) & 0xfffff);
    Settled &still = m_settled[&v - m_voice];
    const bool stopped = (v.control & CR_STOPMASK) != 0;
    if (stopped && still.on && s1 == still.s1 && s2 == still.s2) out[v.ca & 15] += still.out;
    else {
        const Voice before = v;
        int32_t s = s1 + (((s2 - s1) * (int32_t)(acc & ((1 << FRAC) - 1))) >> FRAC);

        // four cascaded one-pole filters: 1 and 2 low pass (K1); 3 and 4 by LP3 / LP4
        s = lowpass(s, v.k1, v.o1n1); v.o1n1 = s;
        s = lowpass(s, v.k1, v.o2n1); v.o2n2 = v.o2n1; v.o2n1 = s;
        const bool lp3 = v.ca & 0x10, lp4 = v.ca & 0x20;
        if (lp3) s = lowpass(s, v.k1, v.o3n1);
        else if (lp4) s = lowpass(s, v.k2, v.o3n1);
        else s = highpass(s, v.k2, v.o3n1, v.o2n2);
        v.o3n2 = v.o3n1; v.o3n1 = s;
        if (lp4) s = lowpass(s, v.k2, v.o4n1);
        else s = highpass(s, v.k2, v.o4n1, v.o3n2);
        v.o4n1 = s;
        s = clamp16(s);
        // the volume D/A is the reference of the waveform D/A: an analog multiplication
        // (the waveform ladder takes the upper 13 bits of the filtered sample)
        const int32_t y = (int32_t)lrintf(sig_lv[((s >> 3) + 4096) & 8191] * vol_lv[v.vol >> 4]);
        out[v.ca & 15] += y;
        still.on = stopped && v.o1n1 == before.o1n1 && v.o2n1 == before.o2n1 && v.o2n2 == before.o2n2 &&
                   v.o3n1 == before.o3n1 && v.o3n2 == before.o3n2 && v.o4n1 == before.o4n1;
        still.s1 = s1; still.s2 = s2; still.out = y;
    }

    // address generation: add FC; past the loop end (the loop start when decrementing) the voice
    // stops, or the remainder is added to the other end of the loop (bi-directional: turns round)
    const int64_t fc = v.fc >> 1;
    int64_t ac = acc, st = v.start, en = v.end;
    if (v.control & CR_STOPMASK) {
        // a stopped voice keeps computing its next address (it is only not stored), and interrupts
        // whenever that is at or past the loop end (the start when decrementing), "regardless of the
        // state of the loop mode bits": the EPS times its sampling with a stopped voice whose
        // accumulator sits past its end - one interrupt per voice cycle
        if (v.control & CR_IRQE) {
            const bool hit = (v.control & CR_DIR) ? ac - fc <= st : ac + fc >= en;
            if (hit) v.control |= CR_IRQ;
        }
        return;
    }
    if (!(v.control & CR_DIR)) {
        ac += fc;
        if (ac >= en) {
            if (v.control & CR_IRQE) v.control |= CR_IRQ;
            if (!(v.control & CR_LPE)) { v.control |= CR_STOP0; ac = en; }
            else if (v.control & CR_BLE) { ac = en - (ac - en); v.control |= CR_DIR; }
            else ac = st + (ac - en);
        }
    } else {
        ac -= fc;
        if (ac <= st) {
            if (v.control & CR_IRQE) v.control |= CR_IRQ;
            if (!(v.control & CR_LPE)) { v.control |= CR_STOP0; ac = st; }
            else if (v.control & CR_BLE) { ac = st + (st - ac); v.control &= ~CR_DIR; }
            else ac = en - (st - ac);
        }
    }
    v.accum = (uint32_t)ac & ACC_MASK;
}

void ES5504::generate_frame(int32_t out[16]) {
    int32_t acc[16] = {};
    for (int n = 0; n <= m_active && n < 25; n++) {
        Voice &v = m_voice[n];
        generate_voice(v, acc);
        if ((v.control & CR_IRQ) && (m_irqv & 0x80)) {   // (further requests wait in their CR)
            m_irqv = n & 0x1f;
            if (irq_cb) irq_cb(true);
        }
    }
    for (int i = 0; i < 16; i++) out[i] = acc[i];
}

void ES5504::write(int reg, uint16_t data, uint16_t mask) {
    reg &= 15;
    auto merge = [&](uint16_t old) { return (uint16_t)((old & ~mask) | (data & mask)); };
    if (reg == 15) { m_page = (uint8_t)merge(m_page) & 0x3f; return; }
    if (reg == 13) { m_active = merge((uint16_t)m_active) & 0x1f; return; }
    if (reg == 12) { m_adc = merge(m_adc) & 0xfff8; return; }   // (test mode: the ladder written directly)
    if (reg == 14) return;
    Voice &v = m_voice[m_page & 0x1f];
    m_settled[m_page & 0x1f].on = false;
    if (m_page < 0x20) {
        switch (reg) {
        case 0: v.control = (uint8_t)merge(v.control); break;
        case 1: v.fc = merge(v.fc) & 0xfffe; break;
        case 2: v.start = ((uint32_t)(merge(v.start >> 16) & 0x1fff) << 16) | (v.start & 0xffff); break;
        case 3: v.start = (v.start & 0x1fff0000) | (merge(v.start & 0xffff) & 0xffe0); break;
        case 4: v.end = ((uint32_t)(merge(v.end >> 16) & 0x1fff) << 16) | (v.end & 0xffff); break;
        case 5: v.end = (v.end & 0x1fff0000) | (merge(v.end & 0xffff) & 0xffe0); break;
        case 6: v.k2 = merge(v.k2) & 0xfff0; break;
        case 7: v.k1 = merge(v.k1) & 0xfff0; break;
        case 8: v.vol = merge(v.vol) & 0xfff0; break;
        case 9: v.ca = (uint8_t)(merge(v.ca) & 0x3f); break;
        case 10: v.accum = ((uint32_t)(merge(v.accum >> 16) & 0x1fff) << 16) | (v.accum & 0xffff); break;
        case 11: v.accum = (v.accum & 0x1fff0000) | merge(v.accum & 0xffff); break;
        }
    } else {
        auto s16 = [&](int32_t old) { return (int32_t)(int16_t)merge((uint16_t)old); };
        switch (reg) {
        case 1: v.o4n1 = s16(v.o4n1); break;
        case 2: v.o3n2 = s16(v.o3n2); break;
        case 3: v.o3n1 = s16(v.o3n1); break;
        case 4: v.o2n2 = s16(v.o2n2); break;
        case 5: v.o2n1 = s16(v.o2n1); break;
        case 6: v.o1n1 = s16(v.o1n1); break;
        }
    }
}

uint16_t ES5504::read(int reg) {
    reg &= 15;
    if (reg == 15) return 0xffc0 | m_page;
    if (reg == 13) return 0xffe0 | m_active;
    if (reg == 12) {
        // a conversion of the A/D input: 13 bits, two's complement, in bits 15-3; bit 2 reads 1
        if (read_adc) m_adc = (uint16_t)read_adc() & 0xfff8;
        return m_adc | 0x0004;
    }
    if (reg == 14) {
        uint16_t r = 0xff60 | m_irqv;
        if (!(m_irqv & 0x80)) {
            m_voice[m_irqv & 0x1f].control &= ~CR_IRQ;   // reading the vector clears the voice's IRQ bit
            m_irqv = 0x80;
            if (irq_cb) irq_cb(false);
            for (int n = 0; n <= m_active && n < 25; n++)  // a stacked request from another voice
                if (m_voice[n].control & CR_IRQ) { m_irqv = n; if (irq_cb) irq_cb(true); break; }
        }
        return r;
    }
    const Voice &v = m_voice[m_page & 0x1f];
    if (m_page < 0x20) {
        switch (reg) {
        case 0: return 0xff00 | v.control;
        case 1: return v.fc | 1;
        case 2: return 0xe000 | ((v.start >> 16) & 0x1fff);
        case 3: return (v.start & 0xffe0) | 0x1f;
        case 4: return 0xe000 | ((v.end >> 16) & 0x1fff);
        case 5: return (v.end & 0xffe0) | 0x1f;
        case 6: return v.k2 | 0xf;
        case 7: return v.k1 | 0xf;
        case 8: return v.vol | 0xf;
        case 9: return 0xffc0 | v.ca;
        case 10: return 0xe000 | ((v.accum >> 16) & 0x1fff);
        case 11: return v.accum & 0xffff;
        }
        return 0xffff;
    }
    switch (reg) {
    case 1: return (uint16_t)v.o4n1;
    case 2: return (uint16_t)v.o3n2;
    case 3: return (uint16_t)v.o3n1;
    case 4: return (uint16_t)v.o2n2;
    case 5: return (uint16_t)v.o2n1;
    case 6: return (uint16_t)v.o1n1;
    }
    return 0xffff;
}

bool ES5504::voices_running() const {
    for (int n = 0; n <= m_active && n < 25; n++) {
        const Voice &v = m_voice[n];
        if (!(v.control & CR_STOPMASK) && (v.vol)) return true;
    }
    return false;
}

void ES5504::dump(FILE *f) const {
    fprintf(f, "DOC II active=%d page=%02x irqv=%02x\n", m_active, m_page, m_irqv);
    for (int n = 0; n <= m_active && n < 25; n++) {
        const Voice &v = m_voice[n];
        if (v.control & 3) continue;
        fprintf(f, " v%02d cr=%02x fc=%04x start=%05x end=%05x acc=%05x.%03x vol=%03x k1=%03x k2=%03x ca=%02x\n", n, v.control,
                v.fc, v.start >> 9, v.end >> 9, v.accum >> 9, v.accum & 511, v.vol >> 4, v.k1 >> 4, v.k2 >> 4, v.ca);
    }
}

// ------------------------------------------------------------------ save states
void ES5504::snap(StateIO &s) {
    s.tag("DOC2");
    s(m_voice, m_active, m_irqv, m_page, m_adc);
    for (Settled &t : m_settled) t.on = false;
}
