// sampling with the memory mod: samptest <roms> <os.img> <inst.img|-> <bank1 MB> <bank0 0/1> <loads before> <seconds>
#include "eps16.h"
extern "C" {
#include "m68k.h"
}
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
static double rms(const std::vector<float> &a) { double s = 0; for (float v : a) s += v * v; return a.empty() ? 0 : sqrt(s / a.size()); }
int main(int argc, char **argv) {
    setenv("EPS_KBD", "1", 1);
    Eps16 m;
    m.load_rom_dir(argv[1]); m.set_wave_mb(atoi(argv[4])); m.set_bank0_ram(atoi(argv[5]) != 0); m.reset();
    m.insert_disk(argv[2]);
    double t = 0, step = 0.01, ph = 0; bool feed = false;
    auto run_to = [&](double until) { for (; t < until; t += step) {
        if (feed) { std::vector<float> b; int n = 441; for (int k = 0; k < n; k++) { float v = 0.5f * (float)sin(ph); ph += 2 * M_PI * 440 / 44100; b.push_back(v); b.push_back(v); } m.feed_input(b.data(), n, 44100); }
        m.run((int64_t)(m.cpu_clock * step)); } };
    auto press = [&](int code) { m.panel.button(code, true); run_to(t + 0.1); m.panel.button(code, false); run_to(t + 0.9); printf("  [%d] |%s|\n", code, m.panel.text().c_str()); };
    auto L = [&](uint32_t a) { return (uint32_t)m.read(a, 4); };
    auto dec = [](uint32_t r) { r = (r & 0xffff0000) | ((r & 0xffff) >> 4); r = (r << 16) | (r >> 16); return r >> 4; };
    auto heap = [&]() {
        uint32_t a = L(0xaf4), end = L(0xafc); int n = 0;
        printf("   heap %06x-%06x  free %u (largest %u, %u blocks)\n", a, end, L(0xb00), L(0xb04), m.read(0xb14, 2));
        while (a < end && n++ < 40) { uint32_t s = dec(L(a)); printf("     %06x %7u %s\n", a, s & ~1u, (s & 1) ? "free" : "used"); if (!(s & ~1u)) break; a += s & ~1u; }
    };
    const int inst[8] = { 2, 8, 14, 20, 4, 34, 28, 22 };
    static Eps16 *mm = &m;
    m.on_instr = [](uint32_t pc) {
        static uint32_t ring[64]; static int rp = 0; static bool done = false;
        ring[rp++ & 63] = pc;
        uint32_t a2 = m68k_get_reg(NULL, M68K_REG_A2);
        if (!done && (a2 == 0x1654 || a2 == 0xc01654)) { done = true; printf("   A2=msg at pc %06x; before:", pc); for (int i = 0; i < 64; i++) printf(" %x", ring[(rp + i) & 63]); printf("\n   A1=%06x A6=%06x ae4=%06x af4=%06x b16=%d\n", m68k_get_reg(NULL, M68K_REG_A1), m68k_get_reg(NULL, M68K_REG_A6), (unsigned)mm->read(0xae4, 4), (unsigned)mm->read(0xaf4, 4), mm->read(0xb16, 1)); }
    };
    run_to(8);
    int loads = atoi(argv[6]);
    if (loads) { m.eject_disk(); m.insert_disk(argv[3]); run_to(10); for (int i = 0; i < loads; i++) { press(26); press(35); press(inst[i]); run_to(t + 3); } m.eject_disk(); m.insert_disk(argv[2]); run_to(t + 1); }
    heap();
    printf("RAM 3272: %04x %04x %04x\n", m.read(0x3272,2), m.read(0x3274,2), m.read(0x3276,2));
    feed = true;
    press(32); press(35); run_to(t + 2); press(inst[loads]); run_to(t + 1); press(35); run_to(t + 1);
    press(35); run_to(t + atof(argv[7])); press(33); run_to(t + 3);
    feed = false;
    heap();
    press(inst[loads]); m.audio.clear(); m.panel.key(40, 110, true); run_to(t + 0.6); printf("play sample: rms %.4f\n", rms(m.audio)); m.panel.key(40, 0, false); run_to(t + 1);
}
