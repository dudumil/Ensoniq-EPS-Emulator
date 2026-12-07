// Memory mod test: load an instrument into all 8 slots and play each one.
// b1test <roms> <os.img> <inst.img> <bank1 MB> <bank0 RAM 0/1>
#include "eps16.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
static double rms(const std::vector<float> &a) { double s = 0; for (float v : a) s += v * v; return a.empty() ? 0 : sqrt(s / a.size()); }
int main(int argc, char **argv) {
    setenv("EPS_KBD", "1", 1);
    Eps16 m;
    if (!m.load_rom_dir(argv[1])) { printf("no ROM\n"); return 1; }
    m.set_wave_mb(atoi(argv[4]));
    m.set_bank0_ram(atoi(argv[5]) != 0);
    m.reset();
    m.insert_disk(argv[2]);
    double t = 0, step = 0.01;
    auto run_to = [&](double until) { for (; t < until; t += step) m.run((int64_t)(m.cpu_clock * step)); };
    auto press = [&](int code) { m.panel.button(code, true); run_to(t + 0.1); m.panel.button(code, false); run_to(t + 0.9); };
    auto L = [&](uint32_t a) { return (uint32_t)m.read(a, 4); };
    auto dec = [](uint32_t r) { r = (r & 0xffff0000) | ((r & 0xffff) >> 4); r = (r << 16) | (r >> 16); return r >> 4; };
    auto heap = [&]() {
        uint32_t a = L(0xaf4), end = L(0xafc); int n = 0;
        printf("   heap %06x-%06x  free total %u (largest %u, %u blocks)  base $AE4=%06x\n", a, end, L(0xb00), L(0xb04), m.read(0xb14, 2), L(0xae4));
        while (a < end && n++ < 40) { uint32_t s = dec(L(a)); printf("     %06x %7u %s\n", a, s & ~1u, (s & 1) ? "free" : "used"); if ((s & ~1u) == 0) { printf("     (size 0!)\n"); break; } a += s & ~1u; }
    };
    run_to(8); m.eject_disk(); m.insert_disk(argv[3]); run_to(10);
    printf("boot: |%s|\n", m.panel.text().c_str());
    heap();
    const int inst[8] = { 2, 8, 14, 20, 4, 34, 28, 22 };
    for (int i = 0; i < 8; i++) {
        press(26); press(35); press(inst[i]); run_to(t + 4);
        printf("load %d: |%s|\n", i + 1, m.panel.text().c_str());
        if (strstr(m.panel.text().c_str(), "ERROR") || strstr(m.panel.text().c_str(), "MEMORY")) { press(36); }
    }
    heap();
    if (argc > 6) {                             // zero every instrument's data, then reload slots 8 (bank 1) and 2 (bank 0): only those two may sound
        auto sum = [&](uint32_t a, uint32_t n) { uint64_t x = 0; for (uint32_t i = 0; i < n; i += 2) x += m.read(a + i, 2); return x; };
        // every instrument block (the 199168-byte ones), found by walking the heap
        std::vector<uint32_t> blk;
        { auto L = [&](uint32_t a) { return (uint32_t)m.read(a, 4); };
          auto dec = [](uint32_t r) { r = (r & 0xffff0000) | ((r & 0xffff) >> 4); r = (r << 16) | (r >> 16); return r >> 4; };
          for (uint32_t a = L(0xaf4), end = L(0xafc); a < end;) { uint32_t z = dec(L(a)); if (!(z & ~1u)) break; if (!(z & 1) && (z & ~1u) == 199168) blk.push_back(a); a += z & ~1u; } }
        for (uint32_t b : blk) { for (uint32_t i = 0x2000; i < 0x30000; i += 2) m.write(b + i, 0, 2); }
        printf("zeroed data of the instrument blocks: sums"); for (uint32_t b : blk) printf(" %llu", (unsigned long long)sum(b + 0x2000, 0x2e000)); printf("\n");
        for (int i : { 7, 1 }) {
            press(inst[i]); printf("sel %d: |%s|\n", i + 1, m.panel.text().c_str());
            press(26); printf("  load: |%s|\n", m.panel.text().c_str());
            press(35); printf("  enter: |%s|\n", m.panel.text().c_str());
            press(inst[i]); run_to(t + 1);
            printf("reload %d: |%s|\n", i + 1, m.panel.text().c_str());
            for (int k = 0; k < 3 && strchr(m.panel.text().c_str(), '?'); k++) { press(35); run_to(t + 1); printf("   yes: |%s|\n", m.panel.text().c_str()); }
            run_to(t + 4); printf("   then: |%s|\n", m.panel.text().c_str());
        }
        heap();
        printf("sums after reloads:"); for (uint32_t b : blk) printf(" %llu", (unsigned long long)sum(b + 0x2000, 0x2e000)); printf("\n");
    }
    for (int i = 0; i < 8; i++) {
        press(inst[i]); run_to(t + 0.5);
        m.audio.clear(); m.panel.key(40, 110, true); run_to(t + 0.6); double r = rms(m.audio); m.panel.key(40, 0, false); run_to(t + 1);
        printf("play %d: rms %.4f  |%s|\n", i + 1, r, m.panel.text().c_str());
    }
}
