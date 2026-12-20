// Rack front panel drawing - see rack_ui.h.
#include "rack_ui.h"
#include "panel_art.h"
#include "panel.h"
#include "vfd.h"
#include "hq_scale.h"
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <algorithm>

namespace {
// colours of the printed legends (see tools/make_panel_art.py)
const uint32_t LEGEND_COLOUR[4] = { 0xd2d3d5, 0xd8b25a, 0x3f9bd0, 0xa7a9ad };
const uint32_t BG = 0x101112;

uint32_t mix(uint32_t a, uint32_t b, float t) {
    auto ch = [&](int s) { float x = ((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t; return (uint32_t)(x + 0.5f) << s; };
    return ch(16) | ch(8) | ch(0);
}
// small deterministic noise
uint32_t hash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }
float rnd(uint32_t x) { return (hash(x) & 0xffff) / 65535.0f; }
}

RackUI::~RackUI() {
    if (plate) SDL_DestroyTexture(plate);
    if (plate_px) SDL_DestroyTexture(plate_px);
    for (auto *t : legend_px) if (t) SDL_DestroyTexture(t);
    if (glow) SDL_DestroyTexture(glow);
    for (auto *t : legend) if (t) SDL_DestroyTexture(t);
    free_hq();
}

bool RackUI::init(SDL_Renderer *r) {
    R = r;
    // ---- buttons (panel button index, rectangle measured in photo pixels)
    auto add = [&](int idx, float x0, float y0, float x1, float y1) {
        buttons.push_back({ idx, PU(x0), PV(y0), (x1 - x0) * PSCALE, (y1 - y0) * PSCALE });
    };
    const float cx[3] = { 120, 147.5f, 175 }, ry[4] = { 358, 389.5f, 421, 453 };
    const int par[12] = { 13, 18, 19, 24, 25, 30, 31, 36, 37, 32, 12, 7 };   // Env1..Layer, Sample, Track(0), Effect
    for (int i = 0; i < 12; i++) add(par[i], cx[i % 3], ry[i / 3], cx[i % 3] + 27, ry[i / 3] + 11.5f);
    add(PATCH_L, 120, 501, 147.5f, 519);                     // Patch Select left (analog input AN1, not a panel button)
    add(PATCH_R, 175, 501, 202.5f, 519);                     // Patch Select right
    // mode buttons in line with the instrument buttons below (Load/Cmd/Edit over 1-3, Inst..Effects over 5-8)
    const int mode[3] = { 26, 6, 5 };                        // Load, Cmd, Edit
    for (int i = 0; i < 3; i++) add(mode[i], 257.5f + 27.5f * i, 454, 283.5f + 27.5f * i, 465.5f);
    const int mode2[4] = { 15, 21, 27, 9 };                  // Inst, Seq/Song, System/MIDI, Effects
    for (int i = 0; i < 4; i++) add(mode2[i], 257.5f + 27.5f * (4 + i), 454, 283.5f + 27.5f * (4 + i), 465.5f);
    const int trk[8] = { 2, 8, 14, 20, 4, 34, 28, 22 };
    for (int i = 0; i < 8; i++) add(trk[i], 257.5f + 27.5f * i, 501, 283.5f + 27.5f * i, 519);
    add(3, 534, 358, 561, 369.5f);                              // Record
    add(23, 562.5f, 358, 589.5f, 369.5f);                       // Stop/Cont
    add(29, 591, 358, 618, 369.5f);                             // Play
    add(10, 562.5f, 420, 589.5f, 432);                       // up
    add(16, 535, 452.5f, 561.5f, 465);                       // left
    add(11, 563, 452.5f, 589.5f, 465);                       // down
    add(17, 591, 452.5f, 617.5f, 465);                       // right
    add(33, 535, 501, 561.5f, 519);                       // No/Cancel
    add(35, 590, 501, 616.5f, 519);                       // Yes/Enter

    // ---- brushed anodised faceplate (with the rack ears and their slots cut out)
    const int tw = (int)std::ceil(PW * K * 2), th = (int)std::ceil(PH * K * 2);
    const float ts = tw / PW;                                // texels per panel unit
    std::vector<uint32_t> px((size_t)tw * th);
    std::vector<float> rowv(th);
    for (int y = 0; y < th; y++) rowv[y] = (rnd(y * 7919u) - 0.5f) * 0.9f + (rnd(y / 3 * 104729u) - 0.5f) * 0.6f;
    for (int y = 0; y < th; y++) {
        float v = y / ts;                                    // panel units from the top
        for (int x = 0; x < tw; x++) {
            float u = x / ts + 85;
            bool ear = u < 178 || u > 1860;
            float base = ear ? 40.0f : 36.0f;
            // fine horizontal brushing: a slowly varying streak per row plus a little grain
            float streak = rowv[y] * 3.0f + (rnd(y * 131u + (x >> 5) * 977u) - 0.5f) * 1.2f;
            float grain = (rnd(x * 2654435761u ^ (y * 40503u)) - 0.5f) * 2.0f;
            float l = base + streak + grain;
            // bevels: lit top edge, dark bottom edge, groove between ears and panel
            if (v < 2.5f) l += 26 * (1 - v / 2.5f);
            if (v > PH - 3) l -= 14;
            if (std::fabs(u - 178) < 2.2f || std::fabs(u - 1860) < 2.2f) l -= 12;
            if (std::fabs(u - 181) < 1.2f || std::fabs(u - 1863) < 1.2f) l += 8;
            int c = std::clamp((int)l, 0, 255);
            uint32_t a = 255;
            // rack mounting slots (two per ear)
            const float hx[2] = { 120, 1920 }, hy[2] = { 305, 523 };
            for (float ex : hx) for (float ey : hy) {
                float dx = (u - ex) / 21.0f, dy = (v + 155 - ey) / 12.5f;
                float d = std::fabs(dx) > 0.45f ? std::sqrt((std::fabs(dx) - 0.45f) * (std::fabs(dx) - 0.45f) / (0.55f * 0.55f) + dy * dy) : std::fabs(dy);
                if (d < 1.0f) a = 0;
                else if (d < 1.25f) c = std::max(0, c - 10);
            }
            px[(size_t)y * tw + x] = (a << 24) | (uint32_t)(c << 16) | (uint32_t)(c << 8) | (uint32_t)(c + 2 > 255 ? 255 : c + 2);
        }
    }
    plate = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, tw, th);
    if (!plate) return false;
    SDL_UpdateTexture(plate, nullptr, px.data(), tw * 4);
    SDL_SetTextureBlendMode(plate, SDL_BLENDMODE_BLEND);
    plate_cpu = px; plate_tw = tw; plate_th = th;

    // ---- soft round glow for the LEDs
    const int gs = 32;
    std::vector<uint32_t> g(gs * gs);
    for (int y = 0; y < gs; y++) for (int x = 0; x < gs; x++) {
        float dx = (x + 0.5f) / gs * 2 - 1, dy = (y + 0.5f) / gs * 2 - 1, d = std::sqrt(dx * dx + dy * dy);
        float a = d >= 1 ? 0 : (1 - d) * (1 - d);
        g[y * gs + x] = ((uint32_t)(a * 255) << 24) | 0xffffff;
    }
    glow = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, gs, gs);
    if (!glow) return false;
    SDL_UpdateTexture(glow, nullptr, g.data(), gs * 4);
    SDL_SetTextureBlendMode(glow, SDL_BLENDMODE_ADD);

    // ---- legends
    for (const PanelLegend &l : PANEL_LEGENDS) {
        std::vector<uint32_t> a((size_t)l.tw * l.th);
        for (size_t k = 0; k < a.size(); k++) {
            uint8_t b = PANEL_LEGEND_ALPHA[l.offset + k / 2];
            uint32_t v = ((k & 1) ? b >> 4 : b & 15) * 17;
            a[k] = (v << 24) | 0xffffff;
        }
        SDL_Texture *t = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, l.tw, l.th);
        if (!t) return false;
        SDL_UpdateTexture(t, nullptr, a.data(), l.tw * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        uint32_t c = LEGEND_COLOUR[l.colour & 3];
        SDL_SetTextureColorMod(t, c >> 16, (c >> 8) & 255, c & 255);
        legend.push_back(t);
    }
    return true;
}

// The faceplate and the legends scaled once to the pixel size they are drawn at (the software
// renderer then copies them without scaling: much faster, and a clipped copy gives the same
// pixels as a whole one, which the plug-in editor's partial redraws need).
static SDL_Texture *scaled_copy(SDL_Renderer *R, SDL_Texture *src, int w, int h) {
    if (w <= 0 || h <= 0) return nullptr;
    SDL_Texture *t = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!t) return nullptr;
    SDL_BlendMode bm; SDL_GetTextureBlendMode(src, &bm);
    Uint8 cr, cg, cb; SDL_GetTextureColorMod(src, &cr, &cg, &cb);
    SDL_SetRenderTarget(R, t);
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(R, 0, 0, 0, 0);
    SDL_RenderClear(R);
    SDL_SetTextureBlendMode(src, SDL_BLENDMODE_NONE); SDL_SetTextureColorMod(src, 255, 255, 255);
    SDL_RenderCopy(R, src, nullptr, nullptr);
    SDL_SetTextureBlendMode(src, bm); SDL_SetTextureColorMod(src, cr, cg, cb);
    SDL_SetRenderTarget(R, nullptr);
    SDL_SetTextureBlendMode(t, bm); SDL_SetTextureColorMod(t, cr, cg, cb);
    return t;
}
bool RackUI::prescale(VfdRenderer &vfd) {
    const SDL_FRect w = prect(227.5f, 362.5f, 506.5f, 425);                 // (the scale draw() uses for the VFD)
    if (!vfd.prescale((w.w - 34 * K) / VfdRenderer::WIDTH)) return false;
    auto px_rect = [](const SDL_FRect &f) { return SDL_Rect{ (int)f.x, (int)f.y, (int)f.w, (int)f.h }; };
    plate_dst = px_rect(SDL_FRect{ X(85), Y(155), PW * K, PH * K });
    plate_px = scaled_copy(R, plate, plate_dst.w, plate_dst.h);
    if (!plate_px) return false;
    size_t i = 0;
    for (const PanelLegend &l : PANEL_LEGENDS) {
        SDL_Rect d = px_rect(SDL_FRect{ X(l.x), Y(l.y), l.w * K, l.h * K });
        SDL_Texture *t = scaled_copy(R, legend[i++], d.w, d.h);
        if (!t) return false;
        legend_px.push_back(t); legend_dst.push_back(d);
    }
    return true;
}

// ------------------------------------------------------------------ primitives
void RackUI::fill(const SDL_FRect &r, uint32_t c, uint8_t a) {
    SDL_SetRenderDrawBlendMode(R, a == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(R, c >> 16, (c >> 8) & 255, c & 255, a);
    SDL_RenderFillRectF(R, &r);
}
void RackUI::vgrad(const SDL_FRect &r, uint32_t top, uint32_t bot) {
    int n = std::max(1, (int)std::ceil(r.h));
    for (int i = 0; i < n; i++) {
        float y0 = r.y + r.h * i / n, y1 = r.y + r.h * (i + 1) / n;
        fill({ r.x, y0, r.w, y1 - y0 }, mix(top, bot, (i + 0.5f) / n));
    }
}
void RackUI::circle(float cx, float cy, float rad, uint32_t c) {
    int n = std::max(2, (int)std::ceil(rad * 2));
    for (int i = 0; i < n; i++) {
        float y = -rad + (i + 0.5f) * 2 * rad / n, hw = std::sqrt(std::max(0.0f, rad * rad - y * y));
        fill({ cx - hw, cy + y - rad / n, 2 * hw, 2 * rad / n }, c);
    }
}
void RackUI::line(float x1, float y1, float x2, float y2, uint32_t c) {
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(R, c >> 16, (c >> 8) & 255, c & 255, 255);
    SDL_RenderDrawLineF(R, X(x1), Y(y1), X(x2), Y(y2));
}
void RackUI::led(float cx, float cy, float w, float h, uint32_t on_colour, bool on) {
    SDL_FRect r = rect(cx - w / 2, cy - h / 2, w, h);
    fill({ r.x - K * 1.5f, r.y - K * 1.5f, r.w + K * 3, r.h + K * 3 }, 0x0a0a0b);   // bezel
    if (!on) { vgrad(r, mix(on_colour, 0x000000, 0.80f), mix(on_colour, 0x000000, 0.88f)); return; }
    vgrad(r, mix(on_colour, 0xffffff, 0.35f), on_colour);
    float gw = w * 3.2f * K, gh = h * 4.5f * K;
    SDL_FRect g{ X(cx) - gw / 2, Y(cy) - gh / 2, gw, gh };
    SDL_SetTextureColorMod(glow, on_colour >> 16, (on_colour >> 8) & 255, on_colour & 255);
    SDL_SetTextureAlphaMod(glow, 150);
    SDL_RenderCopyF(R, glow, nullptr, &g);
}
void RackUI::button(const Btn &b, bool pressed) {
    SDL_FRect r = rect(b.x, b.y, b.w, b.h);
    float d = pressed ? K * 1.2f : 0;
    fill({ r.x - K, r.y - K, r.w + 2 * K, r.h + 3.5f * K }, 0x060607);            // recess and shadow
    SDL_FRect f{ r.x, r.y + d, r.w, r.h };
    // EPS-M caps: light grey Load, Cmd, Edit, Sample and Keybd Range; mid grey Patch Selects, the
    // instrument buttons, Cancel and Enter; black for the rest (keypad, sequencer, modes, cursor)
    const bool light = b.idx == 26 || b.idx == 6 || b.idx == 5 || b.idx == 7 || b.idx == 32;
    const bool mid = b.idx == PATCH_L || b.idx == PATCH_R || b.idx == 33 || b.idx == 35 ||
                     b.idx == 2 || b.idx == 8 || b.idx == 14 || b.idx == 20 || b.idx == 4 || b.idx == 34 || b.idx == 28 || b.idx == 22;
    if (light) {
        vgrad(f, pressed ? 0x55575b : 0x6e7074, pressed ? 0x444649 : 0x56585c);
        fill({ f.x, f.y, f.w, K * 1.3f }, pressed ? 0x606266 : 0x8a8c90);
    } else if (mid) {
        vgrad(f, pressed ? 0x37393c : 0x48494d, pressed ? 0x2a2b2e : 0x36373a);
        fill({ f.x, f.y, f.w, K * 1.3f }, pressed ? 0x44464a : 0x606266);
    } else {
        vgrad(f, pressed ? 0x1f2022 : 0x313236, pressed ? 0x141516 : 0x1b1c1e);
        fill({ f.x, f.y, f.w, K * 1.3f }, pressed ? 0x2a2b2e : 0x4a4c51);             // lit top edge
    }
    fill({ f.x, f.y + f.h - K * 1.6f, f.w, K * 1.6f }, 0x0e0f10);                 // lower edge
    fill({ f.x, f.y, K, f.h }, 0x26272a);
    fill({ f.x + f.w - K, f.y, K, f.h }, 0x111214);
}
RackUI::Slider RackUI::slider(float cx, float top, float bot) const {
    return { X(cx - 28), Y(top), 56 * K, (bot - top) * K };
}
void RackUI::slider_knob(float cx, float top, float bot, float val) {
    // slot
    SDL_FRect s = rect(cx - 6, top - 22, 12, bot - top + 44);   // the knob never sticks out of the slot
    fill({ s.x - K, s.y - K, s.w + 2 * K, s.h + 2 * K }, 0x2a2b2e);
    fill(s, 0x030303);
    // cap
    float cy = bot - (bot - top) * std::clamp(val, 0.0f, 1.0f);
    SDL_FRect c = rect(cx - 27, cy - 20, 54, 40);
    fill({ c.x, c.y + K * 2, c.w, c.h + K * 2 }, 0x050505);
    vgrad(c, 0x3a3b3f, 0x141517);
    fill({ c.x, c.y, c.w, K * 1.4f }, 0x5a5c61);
    SDL_FRect mid = rect(cx - 22, cy - 1.6f, 44, 3.2f);
    fill(mid, 0xe8e8e8);
}

// ------------------------------------------------------------------ hit testing
int RackUI::button_at(int x, int y) const {
    for (const Btn &b : buttons) {
        SDL_FRect r = rect(b.x - 2, b.y - 2, b.w + 4, b.h + 4);
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return b.idx;
    }
    return -1;
}
RackUI::Area RackUI::area_at(int x, int y) const {
    auto in = [&](SDL_FRect r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; };
    if (in(prect(33, 418, 63, 472))) return POWER;
    if (in(prect(725, 356.5f, 735, 405.5f))) return EJECT;
    if (in(prect(681.5f, 352.5f, 737.5f, 540))) return DRIVE;
    return NONE;
}

// ------------------------------------------------------------------ the panel
void RackUI::draw(const RackState &s, VfdRenderer &vfd) {
    const Panel &p = *s.panel;
    const bool blink = (s.ticks / 250) & 1;
    // faceplate
    SDL_FRect pl{ X(85), Y(155), PW * K, PH * K };
    if (plate_px) SDL_RenderCopy(R, plate_px, nullptr, &plate_dst);
    else SDL_RenderCopyF(R, plate_hq ? plate_hq : plate, nullptr, &pl);
    // screw heads in the ear slots are not drawn: the slots show what is behind the rack

    // ---- power switch, phones jack, volume
    {   // rocker switch
        SDL_FRect o = prect(35, 420, 61, 470);
        fill({ o.x - K * 2, o.y - K * 2, o.w + K * 4, o.h + K * 4 }, 0x2c2d30);
        fill(o, 0x060606);
        SDL_FRect top = prect(37.5f, 422.5f, 58.5f, 445), bot = prect(37.5f, 445, 58.5f, 467.5f);
        if (s.power_held) { vgrad(top, 0x1a1b1d, 0x222326); vgrad(bot, 0x2a2b2e, 0x101113); }
        else { vgrad(top, 0x3a3b3f, 0x202124); vgrad(bot, 0x141516, 0x0c0c0d); }
        fill(prect(37.5f, 444.5f, 58.5f, 445.2f), 0x050505);
    }
    {
        float jx = X(PU(49)), jy = Y(PV(509));
        circle(jx, jy, 17 * K, 0x6f7175);
        circle(jx, jy, 14 * K, 0xa9abb0);
        circle(jx, jy, 10 * K, 0x2a2b2d);
        circle(jx, jy, 7 * K, 0x020202);
    }
    slider_knob(VOL_X, VOL_TOP, VOL_BOT, s.volume);

    // ---- buttons
    for (const Btn &b : buttons) button(b, s.held && s.held[b.idx & 63]);

    // ---- instrument LEDs (bicolour): red = loaded, amber = selected. A blinking LED (e.g. the
    //      instrument being loaded) is lit while the blinking annunciators on the display are dark
    const bool led_blink = !blink;
    for (int i = 0; i < 8; i++) {
        int r = p.ind[i] % 3, yl = p.ind[8 + i] % 3;
        bool ron = r == 1 || (r == 2 && led_blink), yon = yl == 1 || (yl == 2 && led_blink);
        // the LED over the button: loaded (red); the yellow one in the button: selected
        led(PU(270.5f + 27.5f * i), PV(489), 13, 9, 0xff2a1a, ron);
        static const int trk[8] = { 2, 8, 14, 20, 4, 34, 28, 22 };
        const bool pr = s.held && s.held[trk[i]];
        led(PU(270.5f + 27.5f * i), PV(504.5f) + (pr ? 1.2f : 0), 13, 9, 0xffd21e, yon);   // (the same size as the loaded LEDs)
    }
    // the EPS-M's rules: one orange line under each section name
    {
        auto rule = [&](float x0, float x1, float y) { fill(prect(x0, y - 0.7f, x1, y + 0.7f), accent_); };
        rule(120, 251, 533.6f);                                // Patch Selects
        rule(257.5f, 529, 533.6f);                             // Instrument . Tracks
        rule(535, 672.5f, 533.6f);                             // Data Entry
        rule(534, 672.5f, 382.2f);                             // Sequencer
        // Loaded / Selected: thin lines to the first LED and down beside the last button
        const uint32_t W = 0xc9cacd;
        fill(prect(255.2f, 484.6f, 255.7f, 489.4f), W); fill(prect(255.2f, 488.9f, 265.5f, 489.4f), W);
        fill(prect(478.6f, 484.6f, 479.1f, 504.75f), W); fill(prect(476.8f, 504.25f, 479.1f, 504.75f), W);   // (to the selected LEDs)
    }
    // arrow triangles (solid white) above / beside the cursor buttons
    auto tri = [&](float x1, float y1, float x2, float y2, float x3, float y3) {
        x1 = PU(x1); x2 = PU(x2); x3 = PU(x3); y1 = PV(y1); y2 = PV(y2); y3 = PV(y3);
        SDL_Color c{ 0xe4, 0xe5, 0xe7, 255 };
        SDL_Vertex v[3] = { { { X(x1), Y(y1) }, c, {0, 0} }, { { X(x2), Y(y2) }, c, {0, 0} }, { { X(x3), Y(y3) }, c, {0, 0} } };
        SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_NONE);
        SDL_RenderGeometry(R, nullptr, v, 3, nullptr, 0);
    };
    tri(576, 411.5f, 571.5f, 416.5f, 580.5f, 416.5f);      // up
    tri(576, 448, 571.5f, 443, 580.5f, 443);               // down
    tri(542.5f, 443.5f, 547.5f, 439, 547.5f, 448);         // left
    tri(607.5f, 443.5f, 602.5f, 439, 602.5f, 448);         // right

    // ---- display window: smoked glass with the VFD behind it
    {
        SDL_FRect w = prect(227.5f, 362.5f, 506.5f, 425);
        fill({ w.x - K * 2, w.y - K * 2, w.w + K * 4, w.h + K * 4 }, 0x2b2c2f);
        fill(w, 0x030405);
        float vs = (w.w - 34 * K) / VfdRenderer::WIDTH;
        float vh = VfdRenderer::HEIGHT * vs;
        vfd.draw(p, w.x + 17 * K, w.y + (w.h - vh) / 2, s.ticks, vs, false);
        SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
        for (int i = 0; i < 12; i++) {
            SDL_SetRenderDrawColor(R, 255, 255, 255, (Uint8)(10 - i * 0.8f));
            SDL_FRect h{ w.x, w.y + i * w.h / 24, w.w, w.h / 24 };
            SDL_RenderFillRectF(R, &h);
        }
    }

    // ---- data entry slider
    slider_knob(DATA_X, DATA_TOP, DATA_BOT, s.data);

    // ---- floppy drive (mounted vertically), as on the EPS: a black bezel with a wide recess at the
    //      top, the narrow slot running down from it to a flared notch at the bottom, the tall eject
    //      button beside the recess and a small framed window for the LED under it
    {
        fill(prect(680.5f, 351.5f, 738.5f, 541), 0x18191c);                 // bezel edge
        vgrad(prect(681.3f, 352.3f, 737.7f, 540.2f), 0x161719, 0x111214);   // bezel (textured black plastic)
        // the recess at the top
        fill(prect(685.6f, 356.8f, 723.8f, 405.2f), 0x232427);
        vgrad(prect(686.2f, 357.4f, 723.2f, 404.6f), 0x050506, 0x0b0b0c);
        vgrad(prect(692.7f, 358.5f, 708.1f, 404.6f), 0x1b1c1f, 0x141517);   // (the door flap over the slot)
        // the slot
        fill(prect(692.2f, 404.6f, 708.6f, 536.5f), 0x222326);
        vgrad(prect(692.8f, 404.6f, 708.0f, 536.0f), 0x0a0a0b, 0x0d0d0e);
        fill(prect(694.4f, 404.6f, 706.6f, 529.6f), 0x030303);              // the opening
        fill(prect(694.4f, 529.6f, 706.6f, 535.6f), 0x2a2b2f);              // the flared notch at the bottom
        fill(prect(694.4f, 529.6f, 706.6f, 530.3f), 0x3a3b40);
        if (s.disk) {   // the edge of the disk, from the top of the door flap down (grey, as in the other emulators)
            vgrad(prect(696.0f, 358.5f, 705.0f, 528.5f), 0x8f9196, 0x6c6e72);
            fill(prect(696.0f, 358.5f, 697.0f, 528.5f), 0xb0b2b6);
        }
        // eject button: as tall as the recess, a little apart from it, rounded at the top
        fill(prect(725.2f, 356.8f, 735.0f, 405.2f), 0x050506);
        vgrad(prect(725.8f, 358.0f, 734.4f, 404.6f), 0x2a2b2f, 0x18191b);
        fill(prect(726.6f, 357.4f, 733.6f, 358.0f), 0x2a2b2f);
        fill(prect(725.8f, 358.4f, 726.6f, 404.6f), 0x3c3d42);              // lit left edge
        // the LED window, with a light frame
        fill(prect(725.9f, 414.8f, 730.2f, 426.4f), 0x7a7c80);
        fill(prect(726.6f, 415.5f, 729.5f, 425.7f), 0x0a0a0a);
        led(PU(728.05f), PV(420.6f), 5, 22, 0xffa020, s.drive_busy);
    }

    // ---- SCSI activity LED over the floppy drive (as on the EPS-16 Plus and ASR-10 emulators): blinks
    //      while the bus is in use, slowly while reading (4 Hz) and fast while writing (10 Hz)
    last_scsi_lit = scsi_led(s);
    led(PU(709.5f), PV(337), 14, 8, 0xff2a1a, last_scsi_lit);

    // ---- legends
    int i = 0;
    for (const PanelLegend &l : PANEL_LEGENDS) {
        SDL_FRect d{ X(l.x), Y(l.y), l.w * K, l.h * K };
        if (i < (int)legend_px.size()) { SDL_RenderCopy(R, legend_px[i], nullptr, &legend_dst[i]); i++; }
        else { SDL_RenderCopyF(R, i < (int)legend_hq.size() && legend_hq[i] ? legend_hq[i] : legend[i], nullptr, &d); i++; }
    }
    (void)BG;
}

// the SCSI LED's state at s.ticks (and its timing state brought up to date)
bool RackUI::scsi_led(const RackState &s) {
    const uint32_t HOLD = 300, READ_PERIOD = 250, WRITE_PERIOD = 100;   // ms
    {
        if (!scsi_seen_init) { scsi_seen = s.scsi_activity; scsi_wseen = s.scsi_writes; scsi_seen_init = true; }
        if (s.scsi_activity != scsi_seen) {
            if (!scsi_hit || (uint32_t)(s.ticks - scsi_seen_t) >= HOLD) scsi_start_t = s.ticks;   // a new burst: on at once
            scsi_seen = s.scsi_activity; scsi_seen_t = s.ticks; scsi_hit = true;
        }
        if (s.scsi_writes != scsi_wseen) { scsi_wseen = s.scsi_writes; scsi_write_t = s.ticks; }
    }
    const bool scsi_busy = scsi_hit && (uint32_t)(s.ticks - scsi_seen_t) < HOLD;
    const bool scsi_writing = scsi_busy && (uint32_t)(s.ticks - scsi_write_t) < HOLD;
    const uint32_t scsi_period = scsi_writing ? WRITE_PERIOD : READ_PERIOD;
    return scsi_busy && (uint32_t)(s.ticks - scsi_start_t) % scsi_period < scsi_period / 2;
}

// ------------------------------------------------------------------ what to redraw
// The parts of the panel that look different in state b than in state a, as window-pixel
// rectangles (with room for the glows): the plug-in editor redraws only those.
void RackUI::changed_regions(const RackState &a, const RackState &b, std::vector<SDL_Rect> &out) {
    auto addf = [&](const SDL_FRect &r) {
        const int x0 = (int)std::floor(r.x) - 2, y0 = (int)std::floor(r.y) - 2;
        out.push_back({ x0, y0, (int)std::ceil(r.x + r.w) + 2 - x0, (int)std::ceil(r.y + r.h) + 2 - y0 });
    };
    auto add = [&](float x, float y, float w, float h) { addf(rect(x, y, w, h)); };
    auto addp = [&](float x0, float y0, float x1, float y1) { addf(prect(x0, y0, x1, y1)); };
    const Panel &p = *a.panel, &q = *b.panel;
    const bool blink_flip = ((a.ticks / 250) & 1) != ((b.ticks / 250) & 1);
    // display: text, attributes, annunciators, bar graph, and the blink phase when something blinks
    bool disp = memcmp(p.disp, q.disp, Panel::COLS) || memcmp(p.attr, q.attr, Panel::COLS) || memcmp(p.ind2, q.ind2, 16)
                || memcmp(p.ind3, q.ind3, 16) || p.meter != q.meter || p.meter_a != q.meter_a || p.meter_peak != q.meter_peak;
    if (!disp && blink_flip) {
        for (int i = 0; i < 16 && !disp; i++) disp = q.ind2[i] % 3 == 2 || q.ind3[i] % 3 == 2;
        for (int i = 0; i < Panel::COLS && !disp; i++) disp = (q.attr[i] & 4) != 0;
    }
    if (disp) addp(222, 357, 512, 431);
    // instrument LEDs
    bool leds = memcmp(p.ind, q.ind, 16) != 0;
    if (!leds && blink_flip) for (int i = 0; i < 16 && !leds; i++) leds = q.ind[i] % 3 == 2;
    if (leds) addp(258, 477, 476, 521);   // (the LEDs over the instrument buttons and in them)
    // power switch, sliders
    if (a.power_held != b.power_held) addp(31, 416, 65, 474);
    if (a.volume != b.volume) add(VOL_X - 32, VOL_TOP - 30, 64, VOL_BOT - VOL_TOP + 62);
    if (a.data != b.data) add(DATA_X - 32, DATA_TOP - 30, 64, DATA_BOT - DATA_TOP + 62);
    // buttons
    for (const Btn &bt : buttons) {
        const bool ha = a.held && a.held[bt.idx & 63], hb = b.held && b.held[bt.idx & 63];
        if (ha != hb) add(bt.x - 3, bt.y - 3, bt.w + 6, bt.h + 9);
    }
    // floppy drive (its LED's glow reaches past it), SCSI LED
    if (a.disk != b.disk || a.drive_busy != b.drive_busy) addp(678, 349, 742, 544);
    if (scsi_led(b) != last_scsi_lit) addp(697, 327, 722, 347);   // (as last drawn)
}

// ------------------------------------------------------------------ copies at the window's pixel size
void RackUI::free_hq() {
    if (plate_hq) SDL_DestroyTexture(plate_hq);
    plate_hq = nullptr;
    for (auto *t : legend_hq) if (t) SDL_DestroyTexture(t);
    legend_hq.clear();
}

uint32_t RackUI::legend_colour(int i) const {
    Uint8 r = 255, g = 255, b = 255;
    if (i < (int)legend.size() && legend[i]) SDL_GetTextureColorMod(legend[i], &r, &g, &b);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

void RackUI::set_pixel_scale(float ps) {
    if (!R || ps <= 0 || std::fabs(ps - hq_ps) < 0.002f) return;
    hq_ps = ps;
    free_hq();
    plate_hq = hq_texture(R, plate_cpu.data(), plate_tw, plate_th, (int)std::lround(PW * K * ps), (int)std::lround(PH * K * ps));
    int i = 0;
    for (const PanelLegend &l : PANEL_LEGENDS) {
        std::vector<uint32_t> a((size_t)l.tw * l.th);
        for (size_t k = 0; k < a.size(); k++) {
            uint8_t b = PANEL_LEGEND_ALPHA[l.offset + k / 2];
            uint32_t v = ((k & 1) ? b >> 4 : b & 15) * 17;
            a[k] = (v << 24) | 0xffffff;
        }
        SDL_Texture *t = hq_texture(R, a.data(), l.tw, l.th, (int)std::lround(l.w * K * ps), (int)std::lround(l.h * K * ps));
        if (t) { uint32_t c = legend_colour(i); SDL_SetTextureColorMod(t, c >> 16, (c >> 8) & 255, c & 255); }
        legend_hq.push_back(t);
        i++;
    }
}
