#include "ui_text.h"
#include "ui_font.h"
#include <vector>

namespace {
// UTF-8 -> Latin-1 code points (others mapped to something close, or '?')
std::vector<int> decode(const std::string &s) {
    std::vector<int> out;
    for (size_t i = 0; i < s.size(); ) {
        unsigned char c = (unsigned char)s[i];
        int cp, n;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c & 0xe0) == 0xc0 && i + 1 < s.size()) { cp = ((c & 0x1f) << 6) | (s[i + 1] & 0x3f); n = 2; }
        else if ((c & 0xf0) == 0xe0 && i + 2 < s.size()) { cp = ((c & 0x0f) << 12) | ((s[i + 1] & 0x3f) << 6) | (s[i + 2] & 0x3f); n = 3; }
        else if ((c & 0xf8) == 0xf0 && i + 3 < s.size()) { cp = 0x10000; n = 4; }
        else { cp = c; n = 1; }      // stray Latin-1 byte
        i += n;
        if (cp == 0x2022 || cp == 0x00b7) cp = 0xb7;
        else if (cp == 0x2013 || cp == 0x2014) cp = '-';
        else if (cp == 0x2192) cp = '>';
        else if (cp == 0x2190) cp = '<';
        else if (cp == 0x2026) { out.push_back('.'); out.push_back('.'); cp = '.'; }
        else if (cp == 0x2018 || cp == 0x2019) cp = '\'';
        else if (cp == 0x201c || cp == 0x201d) cp = '"';
        if (cp < 32 || (cp > 126 && cp < 160) || cp > 255) cp = '?';
        out.push_back(cp);
    }
    return out;
}
int index_of(int cp) { return cp < 127 ? cp - 32 : 95 + (cp - 160); }
const float SC = 0.8f;             // size of the small capitals
bool is_lower(int c) { return (c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7); }
bool is_upper(int c) { return (c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7); }
// the code points with the scale of each one
struct Ch { int cp; float k; };
std::vector<Ch> shape(const std::string &s, bool caps) {
    std::vector<int> cps = decode(s);
    std::vector<Ch> out; out.reserve(cps.size());
    // paths and file names stay as they are
    // (a backslash, a leading / or ~/, or two slashes with no space between them: a path)
    bool plain = !caps || s.find('\\') != std::string::npos || (!s.empty() && s[0] == '/') || s.rfind("~/", 0) == 0;
    for (size_t k = 0, last = std::string::npos; !plain && k < s.size(); k++) {
        if (s[k] == ' ') last = std::string::npos;
        else if (s[k] == '/') { if (last != std::string::npos) plain = true; last = k; }
    }
    bool start = true, acronym = false;
    for (size_t i = 0; i < cps.size(); i++) {
        const int c = cps[i];
        if (plain) { out.push_back({ c, 1.0f }); continue; }
        bool letter = is_lower(c) || is_upper(c);
        if (letter && start) {         // a short word written in capitals (FX, SCSI, MIDI, VFD) stays in full capitals
            size_t j = i; bool all_up = true;
            while (j < cps.size() && (is_lower(cps[j]) || is_upper(cps[j]))) { if (is_lower(cps[j])) all_up = false; j++; }
            acronym = all_up && j - i >= 2 && j - i <= 4;
        }
        int u = is_lower(c) ? c - 0x20 : c;
        out.push_back({ u, letter && !start && !acronym ? SC : 1.0f });
        start = !(letter || (c >= '0' && c <= '9') || c == '\'' || c == '.');
    }
    return out;
}
}

const UiFace *UiText::face(Face f) {
    static const UiFace *faces[N_FACES] = { &UI_SMALL, &UI_BODY, &UI_BOLD, &UI_TITLE };
    return faces[f];
}

bool UiText::init(SDL_Renderer *r) {
    R = r;
    for (int i = 0; i < N_FACES; i++) {
        const UiFace *fc = face((Face)i);
        std::vector<uint32_t> px((size_t)fc->atlas_w * fc->atlas_h);
        for (size_t k = 0; k < px.size(); k++) {
            uint8_t b = fc->alpha[k / 2];
            uint32_t a = ((k & 1) ? b >> 4 : b & 15) * 17;
            px[k] = (a << 24) | 0xffffff;
        }
        tex[i] = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, fc->atlas_w, fc->atlas_h);
        if (!tex[i]) return false;
        SDL_UpdateTexture(tex[i], nullptr, px.data(), fc->atlas_w * 4);
        SDL_SetTextureBlendMode(tex[i], SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex[i], SDL_ScaleModeLinear);
    }
    return true;
}

UiText::~UiText() { for (auto *t : tex) if (t) SDL_DestroyTexture(t); }

float UiText::line(Face f) const { return face(f)->line / 2.0f; }

float UiText::width(Face f, const std::string &s, float spacing) const {
    const UiFace *fc = face(f);
    float w = 0; int n = 0;
    for (const Ch &c : shape(s, caps)) { w += fc->glyphs[index_of(c.cp)].adv / 2.0f * c.k + spacing; n++; }
    return n ? w - spacing : 0;
}

float UiText::draw(Face f, const std::string &s, float x, float y, uint32_t rgb, float spacing, int align, uint8_t alpha) {
    const UiFace *fc = face(f);
    float w = width(f, s, spacing);
    if (align == 1) x -= w / 2; else if (align == 2) x -= w;
    SDL_SetTextureColorMod(tex[f], rgb >> 16, (rgb >> 8) & 255, rgb & 255);
    SDL_SetTextureAlphaMod(tex[f], alpha);
    float cx = x;
    const float base = y + fc->ascent / 2.0f;          // (small capitals sit on the same baseline)
    for (const Ch &c : shape(s, caps)) {
        const UiGlyph &g = fc->glyphs[index_of(c.cp)];
        if (c.cp != ' ') {
            SDL_Rect src{ g.x, g.y, g.w, g.h };
            SDL_FRect dst{ cx + g.ox / 2.0f * c.k, base + (g.oy - fc->ascent) / 2.0f * c.k, g.w / 2.0f * c.k, g.h / 2.0f * c.k };
            SDL_RenderCopyF(R, tex[f], &src, &dst);
        }
        cx += g.adv / 2.0f * c.k + spacing;
    }
    return w;
}

std::string UiText::fit(Face f, const std::string &s, float w, float spacing) const {
    if (width(f, s, spacing) <= w) return s;
    std::string t = s;
    while (!t.empty()) {
        // drop one UTF-8 character
        size_t k = t.size() - 1;
        while (k > 0 && ((unsigned char)t[k] & 0xc0) == 0x80) k--;
        t.erase(k);
        if (width(f, t + "...", spacing) <= w) return t + "...";
    }
    return "...";
}
