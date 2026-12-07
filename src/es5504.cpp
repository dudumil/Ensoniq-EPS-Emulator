#include "es5504.h"

namespace {
enum : uint16_t {
    CR_STOP0 = 0x0001, CR_STOP1 = 0x0002, CR_LPE = 0x0008, CR_BLE = 0x0010,
    CR_IRQE = 0x0020, CR_DIR = 0x0040, CR_IRQ = 0x0080,
    CR_STOPMASK = CR_STOP0 | CR_STOP1,
};
constexpr uint32_t ACC_MASK = (1u << 29) - 1;
constexpr int FRAC = 9;

// one-pole low pass, K a 12-bit coefficient left justified in 16 bits: Yn = K (Xn - Yn-1) + Yn-1
inline int32_t lowpass(int32_t x, uint16_t k, int32_t y1) {
    return ((int32_t)(k >> 4) * (x - y1) / 4096) + y1;
}
inline int32_t clamp16(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
}

ES5504::ES5504() { reset(); }

void ES5504::reset() {
    for (auto &v : m_voice) v = Voice{};
    m_active = 24; m_irqv = 0x80; m_page = 0; m_adc_latch = 0;
}

void ES5504::generate_voice(Voice &v, int32_t *out) {
    uint32_t acc = v.accum & ACC_MASK;
    const bool stopped = (v.control & CR_STOPMASK) != 0;
    const uint32_t a = acc >> FRAC;
    int32_t s = (int16_t)read_sample_fn(read_sample_ctx, a & 0xfffff);
    if (interpolate) {
        // the next sample in the direction of travel
        const uint32_t b = (v.control & CR_DIR) ? a + 1 : a - 1;
        const int32_t s2 = (int16_t)read_sample_fn(read_sample_ctx, b & 0xfffff);
        int32_t frac = acc & ((1 << FRAC) - 1);
        if (!(v.control & CR_DIR)) frac = ((1 << FRAC) - frac) & ((1 << FRAC) - 1);
        if (frac) s = s + (((s2 - s) * frac) >> FRAC);
    }
    // two-pole low pass (K1)
    s = lowpass(s, v.k1, v.o1n1); v.o1n1 = s;
    s = lowpass(s, v.k1, v.o2n1); v.o2n2 = v.o2n1; v.o2n1 = s;
    s = clamp16(s);
    out[v.ca & 15] += (int32_t)(((int64_t)s * v.vol) >> 16);
    if (stopped) return;

    // address generation: DIR = 0 runs down through memory (the EPS's normal direction)
    int64_t ac = acc, st = v.start, en = v.end;
    if (v.control & CR_DIR) {
        ac += v.freq;
        if (ac >= en) {
            if (v.control & CR_IRQE) v.control |= CR_IRQ;
            if (!(v.control & CR_LPE)) { v.control |= CR_STOP0; ac = en; }
            else if (v.control & CR_BLE) { ac = en - (ac - en); v.control &= ~CR_DIR; }
            else ac = st + (ac - en);
        }
    } else {
        ac -= v.freq;
        if (ac <= st) {
            if (v.control & CR_IRQE) v.control |= CR_IRQ;
            if (!(v.control & CR_LPE)) { v.control |= CR_STOP0; ac = st; }
            else if (v.control & CR_BLE) { ac = st + (st - ac); v.control |= CR_DIR; }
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
        if ((v.control & CR_IRQ) && (m_irqv & 0x80)) {
            m_irqv = n & 0x1f;
            v.control &= ~CR_IRQ;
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
    if (reg == 12) { m_adc_latch = merge(m_adc_latch); return; }
    if (reg == 14) return;
    Voice &v = m_voice[m_page & 0x1f];
    if (m_page < 0x20) {
        switch (reg) {
        case 0: v.control = merge(v.control) & 0x00ff; break;
        case 1: v.freq = merge((uint16_t)v.freq); break;
        case 2: v.start = ((uint32_t)(merge(v.start >> 16) & 0x1fff) << 16) | (v.start & 0xffff); break;
        case 3: v.start = (v.start & 0x1fff0000) | merge(v.start & 0xffff); break;
        case 4: v.end = ((uint32_t)(merge(v.end >> 16) & 0x1fff) << 16) | (v.end & 0xffff); break;
        case 5: v.end = (v.end & 0x1fff0000) | merge(v.end & 0xffff); break;
        case 6: v.vol = merge(v.vol); break;
        case 7: v.k1 = merge(v.k1) & 0xfff0; break;
        case 8: v.k2 = merge(v.k2) & 0xfff0; break;
        case 9: v.ca = merge(v.ca); break;
        case 10: v.accum = ((uint32_t)(merge(v.accum >> 16) & 0x1fff) << 16) | (v.accum & 0xffff); break;
        case 11: v.accum = (v.accum & 0x1fff0000) | merge(v.accum & 0xffff); break;
        }
    } else {
        auto s16 = [&](int32_t old) { return (int32_t)(int16_t)merge((uint16_t)old); };
        switch (reg) {
        case 0: v.control = merge(v.control) & 0x00ff; break;
        case 1: v.o4n1 = s16(v.o4n1); break;
        case 2: v.o3n1 = s16(v.o3n1); break;
        case 3: v.o3n2 = s16(v.o3n2); break;
        case 4: v.o2n1 = s16(v.o2n1); break;
        case 5: v.o2n2 = s16(v.o2n2); break;
        case 6: v.o1n1 = s16(v.o1n1); break;
        }
    }
}

uint16_t ES5504::read(int reg) {
    reg &= 15;
    if (reg == 15) return m_page;
    if (reg == 13) return m_active;
    if (reg == 12) return read_adc ? read_adc() : 0;
    if (reg == 14) {
        uint16_t r = m_irqv;
        if (!(m_irqv & 0x80)) { m_irqv = 0x80; if (irq_cb) irq_cb(false); }
        return r;
    }
    const Voice &v = m_voice[m_page & 0x1f];
    if (m_page < 0x20) {
        switch (reg) {
        case 0: return v.control | 0xf000;
        case 1: return (uint16_t)v.freq;
        case 2: return (v.start >> 16) & 0x1fff;
        case 3: return v.start & 0xffff;
        case 4: return (v.end >> 16) & 0x1fff;
        case 5: return v.end & 0xffff;
        case 6: return v.vol;
        case 7: return v.k1;
        case 8: return v.k2;
        case 9: return v.ca;
        case 10: return (v.accum >> 16) & 0x1fff;
        case 11: return v.accum & 0xffff;
        }
        return 0;
    }
    switch (reg) {
    case 0: return v.control | 0xf000;
    case 1: return (uint16_t)v.o4n1;
    case 2: return (uint16_t)v.o3n1;
    case 3: return (uint16_t)v.o3n2;
    case 4: return (uint16_t)v.o2n1;
    case 5: return (uint16_t)v.o2n2;
    case 6: return (uint16_t)v.o1n1;
    }
    return 0;
}

void ES5504::dump(FILE *f) const {
    fprintf(f, "DOC II active=%d page=%02x irqv=%02x\n", m_active, m_page, m_irqv);
    for (int n = 0; n <= m_active && n < 25; n++) {
        const Voice &v = m_voice[n];
        if (v.control & 3) continue;
        fprintf(f, " v%02d cr=%02x fc=%04x start=%05x end=%05x acc=%05x.%03x vol=%04x k1=%04x k2=%04x ca=%04x\n", n, v.control,
                v.freq, v.start >> 9, v.end >> 9, v.accum >> 9, v.accum & 511, v.vol, v.k1, v.k2, v.ca);
    }
}
