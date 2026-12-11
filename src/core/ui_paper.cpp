// SPDX-License-Identifier: MIT
#include "ui_paper.h"
#include "math_util.h"

#include <stdio.h>

namespace mm {

namespace {

// Clean, high-legibility 5x7 ASCII font (32..126) with true mixed-case support for Kindle Book View!
static const uint8_t kFont5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x00,0x00,0x5F,0x00,0x00}, // '!'
    {0x00,0x07,0x00,0x07,0x00}, // '"'
    {0x14,0x7F,0x14,0x7F,0x14}, // '#'
    {0x24,0x2A,0x7F,0x2A,0x12}, // '$'
    {0x23,0x13,0x08,0x64,0x62}, // '%'
    {0x36,0x49,0x55,0x22,0x50}, // '&'
    {0x00,0x05,0x03,0x00,0x00}, // '''
    {0x00,0x1C,0x22,0x41,0x00}, // '('
    {0x00,0x41,0x22,0x1C,0x00}, // ')'
    {0x14,0x08,0x3E,0x08,0x14}, // '*'
    {0x08,0x08,0x3E,0x08,0x08}, // '+'
    {0x00,0x50,0x30,0x00,0x00}, // ','
    {0x08,0x08,0x08,0x08,0x08}, // '-'
    {0x00,0x60,0x60,0x00,0x00}, // '.'
    {0x20,0x10,0x08,0x04,0x02}, // '/'
    {0x3E,0x51,0x49,0x45,0x3E}, // '0'
    {0x00,0x42,0x7F,0x40,0x00}, // '1'
    {0x42,0x61,0x51,0x49,0x46}, // '2'
    {0x21,0x41,0x45,0x4B,0x31}, // '3'
    {0x18,0x14,0x12,0x7F,0x10}, // '4'
    {0x27,0x45,0x45,0x45,0x39}, // '5'
    {0x3C,0x4A,0x49,0x49,0x30}, // '6'
    {0x01,0x71,0x09,0x05,0x03}, // '7'
    {0x36,0x49,0x49,0x49,0x36}, // '8'
    {0x06,0x49,0x49,0x29,0x1E}, // '9'
    {0x00,0x36,0x36,0x00,0x00}, // ':'
    {0x00,0x56,0x36,0x00,0x00}, // ';'
    {0x08,0x14,0x22,0x41,0x00}, // '<'
    {0x14,0x14,0x14,0x14,0x14}, // '='
    {0x00,0x41,0x22,0x14,0x08}, // '>'
    {0x02,0x01,0x51,0x09,0x06}, // '?'
    {0x32,0x49,0x79,0x41,0x3E}, // '@'
    {0x7E,0x11,0x11,0x11,0x7E}, // 'A'
    {0x7F,0x49,0x49,0x49,0x36}, // 'B'
    {0x3E,0x41,0x41,0x41,0x22}, // 'C'
    {0x7F,0x41,0x41,0x22,0x1C}, // 'D'
    {0x7F,0x49,0x49,0x49,0x41}, // 'E'
    {0x7F,0x09,0x09,0x09,0x01}, // 'F'
    {0x3E,0x41,0x49,0x49,0x7A}, // 'G'
    {0x7F,0x08,0x08,0x08,0x7F}, // 'H'
    {0x00,0x41,0x7F,0x41,0x00}, // 'I'
    {0x20,0x40,0x41,0x3F,0x01}, // 'J'
    {0x7F,0x08,0x14,0x22,0x41}, // 'K'
    {0x7F,0x40,0x40,0x40,0x40}, // 'L'
    {0x7F,0x02,0x0C,0x02,0x7F}, // 'M'
    {0x7F,0x04,0x08,0x10,0x7F}, // 'N'
    {0x3E,0x41,0x41,0x41,0x3E}, // 'O'
    {0x7F,0x09,0x09,0x09,0x06}, // 'P'
    {0x3E,0x41,0x51,0x21,0x5E}, // 'Q'
    {0x7F,0x09,0x19,0x29,0x46}, // 'R'
    {0x46,0x49,0x49,0x49,0x31}, // 'S'
    {0x01,0x01,0x7F,0x01,0x01}, // 'T'
    {0x3F,0x40,0x40,0x40,0x3F}, // 'U'
    {0x1F,0x20,0x40,0x20,0x1F}, // 'V'
    {0x3F,0x40,0x38,0x40,0x3F}, // 'W'
    {0x63,0x14,0x08,0x14,0x63}, // 'X'
    {0x07,0x08,0x70,0x08,0x07}, // 'Y'
    {0x61,0x51,0x49,0x45,0x43}, // 'Z'
    {0x00,0x7F,0x41,0x41,0x00}, // '['
    {0x02,0x04,0x08,0x10,0x20}, // '\'
    {0x00,0x41,0x41,0x7F,0x00}, // ']'
    {0x04,0x02,0x01,0x02,0x04}, // '^'
    {0x40,0x40,0x40,0x40,0x40}, // '_'
    {0x00,0x01,0x02,0x04,0x00}, // '`'
    {0x20,0x54,0x54,0x54,0x78}, // 'a'
    {0x7F,0x48,0x44,0x44,0x38}, // 'b'
    {0x38,0x44,0x44,0x44,0x20}, // 'c'
    {0x38,0x44,0x44,0x48,0x7F}, // 'd'
    {0x38,0x54,0x54,0x54,0x18}, // 'e'
    {0x08,0x7E,0x09,0x01,0x02}, // 'f'
    {0x0C,0x52,0x52,0x52,0x3E}, // 'g'
    {0x7F,0x08,0x04,0x04,0x78}, // 'h'
    {0x00,0x44,0x7D,0x40,0x00}, // 'i'
    {0x20,0x40,0x44,0x3D,0x00}, // 'j'
    {0x7F,0x10,0x28,0x44,0x00}, // 'k'
    {0x00,0x41,0x7F,0x40,0x00}, // 'l'
    {0x7C,0x04,0x18,0x04,0x78}, // 'm'
    {0x7C,0x08,0x04,0x04,0x78}, // 'n'
    {0x38,0x44,0x44,0x44,0x38}, // 'o'
    {0x7C,0x14,0x14,0x14,0x08}, // 'p'
    {0x08,0x14,0x14,0x18,0x7C}, // 'q'
    {0x7C,0x08,0x04,0x04,0x08}, // 'r'
    {0x48,0x54,0x54,0x54,0x20}, // 's'
    {0x04,0x3F,0x44,0x40,0x20}, // 't'
    {0x3C,0x40,0x40,0x20,0x7C}, // 'u'
    {0x1C,0x20,0x40,0x20,0x1C}, // 'v'
    {0x3C,0x40,0x30,0x40,0x3C}, // 'w'
    {0x44,0x28,0x10,0x28,0x44}, // 'x'
    {0x0C,0x50,0x50,0x50,0x3C}, // 'y'
    {0x44,0x64,0x54,0x4C,0x44}, // 'z'
    {0x00,0x08,0x36,0x41,0x00}, // '{'
    {0x00,0x00,0x7F,0x00,0x00}, // '|'
    {0x00,0x41,0x36,0x08,0x00}, // '}'
    {0x10,0x08,0x08,0x10,0x08}, // '~'
};

struct Palette {
    uint32_t bg;
    uint32_t card;
    uint32_t card_hi;
    uint32_t inset;
    uint32_t border;
    uint32_t ink;
    uint32_t ink_dim;
    uint32_t accent;      // Akai terracotta
    uint32_t accent_ink;  // Text drawn on top of accent
    uint32_t green;       // Pocket / mastered
    uint32_t amber;       // Swing / warning / early
    uint32_t sky;         // Chords / late / pro ref
    uint32_t rec_red;     // Armed record badge
};

Palette palette_for(UiTheme t) {
    if (t == UiTheme::WarmPaper) {
        return {
            rgb32(246, 241, 231), // Warm e-ink paper
            rgb32(236, 229, 215), // Card surface
            rgb32(226, 217, 200), // Raised strip
            rgb32(241, 236, 224), // Inset canvas
            rgb32(198, 188, 170), // Hairline border
            rgb32(28,  31,  36),  // Deep charcoal ink
            rgb32(98,  104, 114), // Muted ink
            rgb32(201, 74,  46),  // Terracotta Akai accent
            rgb32(252, 249, 243), // Cream text on accent
            rgb32(36,  122, 82),  // Forest pocket green
            rgb32(196, 124, 22),  // Warm ochre amber
            rgb32(42,  104, 152), // Slate sky blue
            rgb32(205, 44,  44),  // Record red
        };
    }
    return {
        rgb32(17,  20,  25),  // Deep OLED studio slate
        rgb32(26,  31,  40),  // Card surface
        rgb32(35,  42,  54),  // Raised strip
        rgb32(13,  16,  21),  // Inset canvas
        rgb32(52,  61,  76),  // Hairline border
        rgb32(240, 236, 227), // Warm white ink
        rgb32(142, 151, 168), // Muted slate ink
        rgb32(227, 91,  61),  // Akai terracotta glow
        rgb32(17,  20,  25),  // Dark ink on bright accent
        rgb32(54,  201, 131), // Studio emerald
        rgb32(234, 176, 60),  // Warm gold
        rgb32(84,  172, 228), // Clean sky blue
        rgb32(235, 64,  64),  // Record red
    };
}

class Canvas {
public:
    Canvas(uint32_t* fb) : fb_(fb) {}

    void clear(uint32_t c) {
        for (int i = 0; i < kScreenW * kScreenH; ++i) fb_[i] = c;
    }

    void put(int x, int y, uint32_t c) {
        if (x >= 0 && x < kScreenW && y >= 0 && y < kScreenH) {
            fb_[y * kScreenW + x] = c;
        }
    }

    void fill(int x, int y, int w, int h, uint32_t c) {
        if (w <= 0 || h <= 0) return;
        int x0 = clampi(x, 0, kScreenW);
        int y0 = clampi(y, 0, kScreenH);
        int x1 = clampi(x + w, 0, kScreenW);
        int y1 = clampi(y + h, 0, kScreenH);
        for (int yy = y0; yy < y1; ++yy) {
            uint32_t* row = fb_ + yy * kScreenW;
            for (int xx = x0; xx < x1; ++xx) row[xx] = c;
        }
    }

    void rect(int x, int y, int w, int h, uint32_t c) {
        fill(x, y, w, 1, c);
        fill(x, y + h - 1, w, 1, c);
        fill(x, y, 1, h, c);
        fill(x + w - 1, y, 1, h, c);
    }

    int char_adv(char ch, int scale) const {
        if (ch == ' ') return 4 * scale;
        if (ch == 'i' || ch == 'l' || ch == '!' || ch == '.' || ch == ',' || ch == ':' || ch == '\'') {
            return 4 * scale;
        }
        return 6 * scale;
    }

    int text_w(const char* s, int scale = 1) const {
        if (!s) return 0;
        int w = 0;
        for (size_t i = 0; s[i]; ++i) w += char_adv(s[i], scale);
        return w > 0 ? w - scale : 0;
    }

    void text(int x, int y, const char* s, uint32_t c, int scale = 1, bool bold = false) {
        if (!s) return;
        int cx = x;
        for (size_t i = 0; s[i]; ++i) {
            unsigned char ch = static_cast<unsigned char>(s[i]);
            if (ch < 32 || ch > 126) ch = '?';
            const uint8_t* g = kFont5x7[ch - 32];
            int gx_off = (ch == 'i' || ch == 'l' || ch == '!' || ch == '.' || ch == ',' || ch == ':') ? -1 : 0;
            for (int col = 0; col < 5; ++col) {
                uint8_t bits = g[col];
                if (!bits) continue;
                for (int row = 0; row < 7; ++row) {
                    if (bits & (1u << row)) {
                        fill(cx + (col + gx_off) * scale, y + row * scale, scale, scale, c);
                        if (bold) fill(cx + (col + gx_off) * scale + 1, y + row * scale, scale, scale, c);
                    }
                }
            }
            cx += char_adv(static_cast<char>(ch), scale);
        }
    }

    void text_center(int cx, int y, const char* s, uint32_t c, int scale = 1, bool bold = false) {
        text(cx - text_w(s, scale) / 2, y, s, c, scale, bold);
    }

    void text_right(int rx, int y, const char* s, uint32_t c, int scale = 1, bool bold = false) {
        text(rx - text_w(s, scale), y, s, c, scale, bold);
    }

    void pill(int x, int y, int w, int h, uint32_t bg, uint32_t bdr, const char* lbl, uint32_t ink, bool bold = false) {
        fill(x, y, w, h, bg);
        rect(x, y, w, h, bdr);
        text_center(x + w / 2, y + (h - 7) / 2, lbl, ink, 1, bold);
    }

private:
    uint32_t* fb_;
};

void draw_softkeys(Canvas& c, const Palette& p,
                   const char* b1, const char* b2, const char* b3,
                   bool b2_hi = false, bool b3_hi = false) {
    c.fill(0, 222, kScreenW, 18, p.card);
    c.fill(0, 222, kScreenW, 1, p.border);
    c.fill(106, 223, 1, 17, p.border);
    c.fill(213, 223, 1, 17, p.border);

    c.text_center(53, 227, b1, p.ink, 1, false);
    if (b2_hi) {
        c.fill(107, 223, 106, 17, p.sky);
        c.text_center(160, 227, b2, p.accent_ink, 1, true);
    } else {
        c.text_center(160, 227, b2, p.ink, 1, false);
    }
    if (b3_hi) {
        c.fill(214, 223, 106, 17, p.accent);
        c.text_center(267, 227, b3, p.accent_ink, 1, true);
    } else {
        c.text_center(267, 227, b3, p.accent, 1, true);
    }
}

void draw_knob_strip(Canvas& c, const Palette& p, const Studio& s, int y) {
    const int cw = 100;
    for (int k = 0; k < 3; ++k) {
        int x = 6 + k * 104;
        const KnobPickup& kp = s.knob_pickup(k);
        c.fill(x, y, cw, 24, p.card);
        c.rect(x, y, cw, 24, kp.hooked ? p.border : p.amber);

        char vbuf[20];
        s.format_knob_value(k, vbuf, sizeof(vbuf));
        c.text(x + 4, y + 3, s.knob_label(k), p.ink_dim, 1);
        c.text_right(x + cw - 4, y + 3, vbuf, p.ink, 1, true);

        // Bar + Soft-Takeover Knob Pickup marker
        int bx = x + 4, by = y + 14, bw = cw - 8, bh = 6;
        c.fill(bx, by, bw, bh, p.inset);
        int fill_w = clampi(static_cast<int>(kp.param_val * bw), 0, bw);
        c.fill(bx, by, fill_w, bh, kp.hooked ? p.accent : p.sky);
        if (!kp.hooked) {
            int raw_x = bx + clampi(static_cast<int>((kp.raw_pos / 127.0f) * (bw - 2)), 0, bw - 2);
            c.fill(raw_x, by - 1, 2, bh + 2, p.amber);
        }
    }
}

void draw_top_bar(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(0, 0, kScreenW, 18, p.card);
    c.fill(0, 18, kScreenW, 1, p.border);

    char left[36];
    if (s.free_studio()) {
        snprintf(left, sizeof(left), "FREE STUDIO  %d BPM", static_cast<int>(s.bpm()));
    } else {
        snprintf(left, sizeof(left), "CH.%u  %d BPM", s.active_chapter().number, static_cast<int>(s.bpm()));
    }
    c.text(6, 5, left, p.ink, 1, true);

    // Transport / Count-in / Bar.Beat readout
    char mid[24];
    if (s.is_playing() && s.song_beat() < 0.0f) {
        int cin = static_cast<int>(floorf(s.song_beat())) + 5; // 1..4
        snprintf(mid, sizeof(mid), "COUNT %d", clampi(cin, 1, 4));
        c.pill(126, 2, 56, 14, p.amber, p.amber, mid, p.accent_ink, true);
    } else if (s.is_recording()) {
        int bar = (static_cast<int>(floorf(s.song_beat())) / 4) + 1;
        int beat = (static_cast<int>(floorf(s.song_beat())) % 4) + 1;
        snprintf(mid, sizeof(mid), "REC %d.%d", bar, beat);
        c.pill(126, 2, 56, 14, p.rec_red, p.rec_red, mid, p.accent_ink, true);
    } else if (s.is_playing()) {
        int bar = (static_cast<int>(floorf(s.song_beat())) / 4) + 1;
        int beat = (static_cast<int>(floorf(s.song_beat())) % 4) + 1;
        snprintf(mid, sizeof(mid), "PLAY %d.%d", bar, beat);
        c.pill(126, 2, 56, 14, p.green, p.green, mid, p.accent_ink, true);
    } else {
        c.pill(126, 2, 56, 14, p.inset, p.border, "READY", p.ink_dim, false);
    }

    // Right status: Quantize + Swing
    char right[28];
    const char* qstr = (s.quant_strength() == QuantizeStrength::Off) ? "OFF"
                     : (s.quant_strength() == QuantizeStrength::Half50 ? "50" : "100");
    snprintf(right, sizeof(right), "Q:%s SW:%d%%", qstr, static_cast<int>(s.swing_pct() + 0.5f));
    c.text_right(314, 5, right, p.ink_dim, 1);
}

void draw_console_seq(Canvas& c, const Palette& p, const Studio& s) {
    draw_top_bar(c, p, s);

    // 1-line Coach Prompt strip (or Pro Ref indicator)
    if (s.pro_ref_active()) {
        c.fill(0, 19, kScreenW, 15, p.sky);
        c.text_center(160, 23, "HEARING PRO GROOVE  (B2: BACK TO YOUR BEAT)", p.accent_ink, 1, true);
    } else {
        c.fill(0, 19, kScreenW, 15, p.card_hi);
        c.fill(0, 34, kScreenW, 1, p.border);
        c.text(6, 23, s.active_chapter().coach_prompt, p.ink, 1, false);
    }

    // 4-Track Live Sequencer Grid (y = 38 .. 146)
    const SequenceData& seq = s.active_seq();
    const int sc = clampi(seq.step_count, kSeqSteps2Bar, kSeqMaxSteps);
    int cur_step = -1;
    if (s.is_playing() && s.song_beat() >= 0.0f) {
        cur_step = static_cast<int>(floorf(s.song_beat() * 4.0f)) % sc;
    }
    // Show current 32-step (2-bar) window smoothly (Bars 1-2 or Bars 3-4)
    int page_off = (cur_step >= 32) ? 32 : 0;

    static const char* kTrackNames[4] = {"DRM", "CHP", "BAS", "PRC"};
    const uint32_t tr_cols[4] = {p.accent, p.sky, p.green, p.amber};

    // Bar header ticks (1 e & a 2 e & a ...)
    c.text(6, 38, page_off == 0 ? "BAR 1-2" : "BAR 3-4", p.ink_dim, 1);
    for (int col = 0; col < 32; ++col) {
        int sx = 46 + col * 8;
        if ((col % 4) == 0) {
            char bnum[4];
            snprintf(bnum, sizeof(bnum), "%d", ((col / 4) % 4) + 1);
            c.text(sx + 1, 38, bnum, (col % 16 == 0) ? p.ink : p.ink_dim, 1, (col % 16 == 0));
        }
    }

    for (int tr = 0; tr < kNumTracks; ++tr) {
        int ry = 49 + tr * 24;
        bool muted = s.track_muted(tr);
        c.fill(6, ry, 34, 20, muted ? p.inset : p.card);
        c.rect(6, ry, 34, 20, muted ? p.border : tr_cols[tr]);
        c.text_center(23, ry + 6, kTrackNames[tr], muted ? p.ink_dim : p.ink, 1, !muted);

        for (int col = 0; col < 32; ++col) {
            int step = page_off + col;
            int sx = 46 + col * 8;
            bool is_ph = (step == cur_step);
            uint32_t cell_bg = is_ph ? p.card_hi : ((col % 4 == 0) ? p.card : p.inset);
            c.fill(sx, ry, 7, 20, cell_bg);
            if (is_ph) c.rect(sx, ry, 7, 20, p.ink);

            const StepCell& cell = seq.tracks[tr][step];
            if (cell.pad_mask != 0) {
                int vh = clampi(static_cast<int>((cell.vel / 127.0f) * 16.0f), 4, 16);
                uint32_t col_c = muted ? p.ink_dim : tr_cols[tr];
                c.fill(sx + 1, ry + 18 - vh, 5, vh, col_c);
            }
        }
    }

    // Calm Live Pocket Timing Bar (y = 148 .. 167)
    c.fill(6, 148, 308, 19, p.card);
    c.rect(6, 148, 308, 19, p.border);
    c.text(12, 154, "EARLY", p.ink_dim, 1);
    c.text_center(160, 154, "POCKET", p.green, 1, true);
    c.text_right(308, 154, "LATE", p.ink_dim, 1);
    c.fill(64, 156, 192, 3, p.inset);
    c.fill(159, 152, 2, 11, p.green);
    if (s.last_hit_timer() > 0.0f) {
        float norm = clampf(static_cast<float>(s.last_hit_offset_ms()) / 40.0f, -1.0f, 1.0f);
        int mx = 160 + static_cast<int>(norm * 90.0f);
        uint32_t mc = (fabsf_mm(static_cast<float>(s.last_hit_offset_ms())) <= 15.0f) ? p.green
                    : (s.last_hit_offset_ms() < 0 ? p.amber : p.sky);
        c.fill(mx - 3, 152, 6, 11, mc);
    }

    // Active Pad Legend strip (y = 170 .. 189)
    for (int i = 0; i < 4; ++i) {
        int px = 6 + i * 78;
        int slot = s.physical_to_kit_slot(i);
        bool fl = (s.pad_flash(i) > 0.1f);
        c.fill(px, 170, 74, 18, fl ? p.accent : p.card);
        c.rect(px, 170, 74, 18, fl ? p.accent : p.border);
        char lbl[18];
        snprintf(lbl, sizeof(lbl), "P%d %s", i + 1, s.pad_param(slot).name);
        lbl[11] = '\0';
        c.text_center(px + 37, 175, lbl, fl ? p.accent_ink : p.ink, 1, fl);
    }

    // 3-Knob Soft-Takeover footer (y = 193 .. 217)
    draw_knob_strip(c, p, s, 193);

    draw_softkeys(c, p, "B1: GUIDE", s.pro_ref_active() ? "B2: YOURS" : "B2: PRO REF", "B3: CHECK",
                  s.pro_ref_active(), false);
}

void draw_console_time_correct(Canvas& c, const Palette& p, const Studio& s) {
    draw_top_bar(c, p, s);
    c.fill(0, 19, kScreenW, 16, p.card_hi);
    c.fill(0, 35, kScreenW, 1, p.border);
    c.text(8, 24, "TIME CORRECT [SHIFT+P14] - MPC 16TH SWING", p.ink, 1, true);

    // Visual 1-e-&-a Swing Diagram (y = 44 .. 178)
    c.fill(10, 44, 300, 134, p.card);
    c.rect(10, 44, 300, 134, p.border);
    c.text(18, 52, "How MPC Swing pushes ONLY 'e' and 'a' late:", p.ink_dim, 1);

    // Straight 50% top ruler
    c.text(18, 72, "50% Straight", p.ink_dim, 1);
    c.fill(96, 75, 200, 2, p.border);
    static const char* kSubs[4] = {"1", "e", "&", "a"};
    for (int i = 0; i < 4; ++i) {
        int x = 96 + i * 50;
        c.fill(x - 1, 69, 3, 14, p.ink_dim);
        c.text_center(x, 86, kSubs[i], p.ink_dim, 1);
    }

    // Live Swung bottom ruler
    char sw_lbl[20];
    snprintf(sw_lbl, sizeof(sw_lbl), "%d%% Swing", static_cast<int>(s.swing_pct() + 0.5f));
    c.text(18, 114, sw_lbl, p.accent, 1, true);
    c.fill(96, 117, 200, 2, p.border);
    float sw_frac = (clampf(s.swing_pct(), 50.0f, 68.0f) - 50.0f) * 0.01f; // 0 .. 0.18
    int shift_px = static_cast<int>(sw_frac * 100.0f); // Shifts odd 16ths visibly right!
    for (int i = 0; i < 4; ++i) {
        bool is_odd = (i % 2) == 1;
        int x = 96 + i * 50 + (is_odd ? shift_px : 0);
        uint32_t col = is_odd ? p.accent : p.green;
        c.fill(x - 2, 108, 5, 20, col);
        c.text_center(x, 132, kSubs[i], col, 1, is_odd);
    }

    c.text(18, 155, "Twist K3 SWING or Data Wheel while beat plays!", p.ink, 1);
    draw_knob_strip(c, p, s, 190);
    draw_softkeys(c, p, "B1: SEQ", s.pro_ref_active() ? "B2: YOURS" : "B2: PRO REF", "B3: CHECK",
                  s.pro_ref_active(), false);
}

void draw_console_sample(Canvas& c, const Palette& p, const Studio& s) {
    draw_top_bar(c, p, s);
    int sp = s.selected_pad();
    const PadParams& pm = s.pad_param(sp);

    c.fill(0, 19, kScreenW, 16, p.card_hi);
    c.fill(0, 35, kScreenW, 1, p.border);
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "SAMPLE: P%d %s  (Page %d/2 - PUSH)", sp + 1, pm.name, s.sample_page() + 1);
    c.text(8, 24, hdr, p.ink, 1, true);

    // Waveform box (10, 42, 300, 114)
    c.fill(10, 42, 300, 114, p.inset);
    c.rect(10, 42, 300, 114, p.border);
    const int mid_y = 99;
    c.fill(11, mid_y, 298, 1, p.border);

    if (s.samples().is_loaded(sp)) {
        const SampleBuffer& sb = s.samples().slot(sp);
        if (sb.peaks.valid) {
            for (int px = 0; px < 296; ++px) {
                int bin = clampi((px * kPeakBins) / 296, 0, kPeakBins - 1);
                int hi = (sb.peaks.max_val[bin] * 48) / 127;
                int lo = (sb.peaks.min_val[bin] * 48) / 127;
                c.fill(12 + px, mid_y - hi, 1, (hi - lo) + 1, p.sky);
            }
        }
        uint32_t len = sb.frames > 0 ? sb.frames : 1u;
        uint32_t ef = (pm.end_frame > 0 && pm.end_frame <= len) ? pm.end_frame : len;
        int sx = 12 + static_cast<int>((static_cast<float>(pm.start_frame) / len) * 294.0f);
        int ex = 12 + static_cast<int>((static_cast<float>(ef) / len) * 294.0f);
        c.fill(sx, 43, 2, 112, p.green);
        c.fill(ex, 43, 2, 112, p.accent);
    } else {
        c.text_center(160, 96, "Tap any pad to inspect its waveform", p.ink_dim, 1);
    }

    char meta[48];
    snprintf(meta, sizeof(meta), "Mute Grp: %d   Mode: %s   Wheel: Pad",
             pm.mute_group > 0 ? pm.mute_group : 0, pm.one_shot ? "One-Shot" : "Note-On");
    c.text(12, 165, meta, p.ink_dim, 1);

    draw_knob_strip(c, p, s, 188);
    draw_softkeys(c, p, "B1: SEQ", "B2: PRO REF", "B3: CHECK", s.pro_ref_active(), false);
}

void draw_console_mute(Canvas& c, const Palette& p, const Studio& s) {
    draw_top_bar(c, p, s);
    c.fill(0, 19, kScreenW, 16, p.card_hi);
    c.fill(0, 35, kScreenW, 1, p.border);
    c.text(8, 24, "TRACK MUTE [MUTE] - TAP PADS 1-5 TO SOLO/DROP", p.ink, 1, true);

    static const char* kNames[5] = {"P1 DRUMS", "P2 CHOPS", "P3 BASS", "P4 PERC", "P5 BED"};
    for (int i = 0; i < 5; ++i) {
        int col = i % 3;
        int row = i / 3;
        int x = 10 + col * 102;
        int y = 50 + row * 68;
        bool muted = (i < 4) ? s.track_muted(i) : s.bed_muted();
        c.fill(x, y, 96, 56, muted ? p.inset : p.card);
        c.rect(x, y, 96, 56, muted ? p.rec_red : p.green);
        c.text_center(x + 48, y + 14, kNames[i], muted ? p.ink_dim : p.ink, 1, true);
        c.pill(x + 18, y + 32, 60, 14, muted ? p.rec_red : p.green, muted ? p.rec_red : p.green,
               muted ? "MUTED" : "ACTIVE", p.accent_ink, true);
    }

    draw_softkeys(c, p, "B1: SEQ", "B2: PRO REF", "B3: CHECK", s.pro_ref_active(), false);
}

void draw_guide_view(Canvas& c, const Palette& p, const Studio& s) {
    // True Warm Paper Kindle Page!
    const ChapterDef& ch = s.active_chapter();
    int pcnt = ch.page_count > 0 ? ch.page_count : 1;
    int pidx = clampi(s.guide_page(), 0, pcnt - 1);
    const GuidePage& pg = ch.pages[pidx];

    c.fill(0, 0, kScreenW, 20, p.card);
    c.fill(0, 20, kScreenW, 1, p.border);
    char hdr[40];
    snprintf(hdr, sizeof(hdr), "BOOK  Ch.%u - %s", ch.number, ch.title);
    hdr[36] = '\0';
    c.text(10, 6, hdr, p.ink, 1, true);

    char pstr[12];
    snprintf(pstr, sizeof(pstr), "%d / %d", pidx + 1, pcnt);
    c.text_right(310, 6, pstr, p.ink_dim, 1);

    // Main Kindle Card with generous 12 px breathing room
    c.fill(10, 28, 300, 150, p.card);
    c.rect(10, 28, 300, 150, p.border);

    c.text(20, 38, pg.heading, p.accent, 1, true);
    c.fill(20, 49, 280, 1, p.border);

    for (uint8_t i = 0; i < pg.line_count && i < kMaxGuideLines; ++i) {
        c.text(20, 58 + i * 16, pg.lines[i], p.ink, 1, false);
    }

    // Hardware Key Pill callout
    if (pg.key_pill[0]) {
        c.pill(20, 150, 280, 18, p.card_hi, p.accent, pg.key_pill, p.ink, true);
    }

    // Embedded Live A/B Audio Demo Strip (y = 186 .. 214)
    if (pg.demo_a_slot >= 0 && pg.demo_b_slot >= 0) {
        bool a_on = (s.active_demo_ab() == 0);
        bool b_on = (s.active_demo_ab() == 1);
        c.pill(10, 186, 146, 26, a_on ? p.green : p.card, a_on ? p.green : p.border,
               pg.demo_a_label, a_on ? p.accent_ink : p.ink, a_on);
        c.pill(164, 186, 146, 26, b_on ? p.accent : p.card, b_on ? p.accent : p.border,
               pg.demo_b_label, b_on ? p.accent_ink : p.ink, b_on);
        draw_softkeys(c, p, "B1: CHAPTERS", "B2: HEAR A/B", "B3: STUDIO ->", a_on || b_on, true);
    } else {
        c.text_center(160, 196, "Turn Wheel for pages  |  Pads stay live!", p.ink_dim, 1);
        draw_softkeys(c, p, "B1: CHAPTERS", "B2: ---", "B3: STUDIO ->", false, true);
    }
}

void draw_check_view(Canvas& c, const Palette& p, const Studio& s) {
    const ChapterDef& ch = s.active_chapter();

    c.fill(0, 0, kScreenW, 20, p.card);
    c.fill(0, 20, kScreenW, 1, p.border);
    char hdr[40];
    snprintf(hdr, sizeof(hdr), "STUDIO CHECK - Ch.%u", ch.number);
    c.text(10, 6, hdr, p.ink, 1, true);

    // Chapter 1 Anti-Game Blind Ear A/B Commit Mode
    if (s.quiz_mode_active()) {
        c.fill(10, 30, 300, 182, p.card);
        c.rect(10, 30, 300, 182, p.border);
        c.text_center(160, 42, "BLIND EAR CHECK (NO VISUALS!)", p.accent, 1, true);
        c.text_center(160, 58, ch.quiz_prompt, p.ink, 1, true);

        bool sel_a = (s.quiz_cursor() == 0);
        bool play_a = (s.active_demo_ab() == 0);
        bool play_b = (s.active_demo_ab() == 1);

        c.fill(26, 84, 124, 58, sel_a ? p.card_hi : p.inset);
        c.rect(26, 84, 124, 58, sel_a ? p.accent : p.border);
        c.text_center(88, 98, ch.quiz_opt_a, p.ink, 1, sel_a);
        c.text_center(88, 118, play_a ? "PLAYING..." : "Press B2", play_a ? p.green : p.ink_dim, 1);

        c.fill(170, 84, 124, 58, !sel_a ? p.card_hi : p.inset);
        c.rect(170, 84, 124, 58, !sel_a ? p.accent : p.border);
        c.text_center(232, 98, ch.quiz_opt_b, p.ink, 1, !sel_a);
        c.text_center(232, 118, play_b ? "PLAYING..." : "Press B2", play_b ? p.green : p.ink_dim, 1);

        char tmsg[44];
        if (s.quiz_feedback()[0]) {
            str_copy(tmsg, sizeof(tmsg), s.quiz_feedback());
        } else {
            snprintf(tmsg, sizeof(tmsg), "Wheel/B2: Compare A vs B  (%u tries left)", s.quiz_tries_left());
        }
        c.text_center(160, 162, tmsg, p.amber, 1, false);
        c.text_center(160, 184, "Commit your choice with B3: LOCK IN", p.ink_dim, 1);

        draw_softkeys(c, p, "B1: STUDIO", "B2: HEAR A/B", "B3: LOCK IN", true, true);
        return;
    }

    // Diagnostic Groove Map + Plain Producer Coaching (Zero Scores, Zero S/A/B Ranks!)
    const StudioReport& r = s.report();
    c.fill(10, 28, 300, 26, r.mastered ? p.green : p.card_hi);
    c.rect(10, 28, 300, 26, r.mastered ? p.green : p.border);
    c.text_center(160, 38, r.headline, r.mastered ? p.accent_ink : p.ink, 1, true);

    // 32-step Groove Map (Early / Pocket / Late dots + Velocity bars)
    c.fill(10, 62, 300, 84, p.card);
    c.rect(10, 62, 300, 84, p.border);
    c.text(16, 68, "GROOVE MAP (Bar 1-2 Timing & Touch)", p.ink_dim, 1);
    c.fill(16, 102, 288, 1, p.green); // Center Pocket line

    for (int i = 0; i < kSeqSteps2Bar; ++i) {
        int sx = 18 + i * 9;
        if ((i % 4) == 0) c.fill(sx + 2, 82, 1, 56, p.inset);
        if (r.step_vel[i] > 0) {
            int oy = clampi(static_cast<int>((r.step_offset_ms[i] / 40.0f) * 18.0f), -18, 18);
            uint32_t dc = (fabsf_mm(static_cast<float>(r.step_offset_ms[i])) <= 15.0f) ? p.green
                        : (r.step_offset_ms[i] < 0 ? p.amber : p.sky);
            c.fill(sx, 100 + oy, 5, 5, dc);
            int vh = clampi((r.step_vel[i] * 14) / 127, 2, 14);
            c.fill(sx + 1, 140 - vh, 3, vh, p.ink_dim);
        }
    }

    // Plain Producer Notes
    c.fill(10, 152, 300, 62, p.card);
    c.rect(10, 152, 300, 62, p.border);
    char stats_ln[48];
    snprintf(stats_ln, sizeof(stats_ln), "Hits: %u (K:%u S:%u H:%u)  Vel: %u-%u",
             r.total_hits, r.kick_hits, r.snare_hits, r.hat_hits, r.min_vel, r.max_vel);
    c.text(18, 160, stats_ln, p.ink_dim, 1);
    c.text(18, 176, r.coach_1, p.ink, 1, true);
    c.text(18, 193, r.coach_2, p.ink_dim, 1);

    bool can_next = r.mastered && (s.chapter_idx() + 1 < s.course().chapter_count);
    draw_softkeys(c, p, "B1: STUDIO", s.is_playing() ? "B2: PAUSE" : "B2: HEAR MINE",
                  can_next ? "B3: NEXT CH ->" : "B3: KEEP JAM", s.is_playing(), can_next);
}

void draw_chapter_shelf(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(0, 0, kScreenW, 22, p.card);
    c.fill(0, 22, kScreenW, 1, p.border);
    c.text(10, 7, "MPC METHOD - CHAPTERS", p.ink, 1, true);
    c.pill(224, 4, 88, 14, s.free_studio() ? p.green : p.card_hi,
           s.free_studio() ? p.green : p.border,
           s.free_studio() ? "FREE STUDIO" : "GUIDED MODE",
           s.free_studio() ? p.accent_ink : p.ink, true);

    const CourseData& cd = s.course();
    int cur = s.shelf_cursor();
    int top = (cur >= 5) ? (cur - 4) : 0;
    for (int row = 0; row < 5 && (top + row) < cd.chapter_count; ++row) {
        int idx = top + row;
        const ChapterDef& ch = cd.chapters[idx];
        int y = 28 + row * 37;
        bool sel = (idx == cur);
        bool mastered = (s.profile().mastered_mask & (1u << idx)) != 0;

        c.fill(10, y, 300, 33, sel ? p.card_hi : p.card);
        c.rect(10, y, 300, 33, sel ? p.accent : p.border);

        char tbuf[42];
        snprintf(tbuf, sizeof(tbuf), "Ch.%u  %s", ch.number, ch.title);
        c.text(18, y + 6, tbuf, ch.implemented ? p.ink : p.ink_dim, 1, sel);
        c.text(18, y + 19, ch.subtitle, p.ink_dim, 1);

        if (mastered) {
            c.pill(252, y + 9, 50, 14, p.green, p.green, "DONE", p.accent_ink, true);
        } else if (!ch.implemented) {
            c.pill(252, y + 9, 50, 14, p.inset, p.border, "M2-M4", p.ink_dim, false);
        }
    }

    draw_softkeys(c, p, "B1: STUDIO", "B2: FREE MODE", "B3: OPEN", s.free_studio(), true);
}

void draw_settings_view(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(0, 0, kScreenW, 22, p.card);
    c.fill(0, 22, kScreenW, 1, p.border);
    c.text(10, 7, s.credits_view() ? "AUDIO CREDITS (PROVENANCE.CSV)" : "SYSTEM & PREFERENCES [SHIFT+P16]",
           p.ink, 1, true);

    if (s.credits_view()) {
        const CourseData& cd = s.course();
        int sc = s.credits_scroll();
        for (int i = 0; i < 4 && (sc + i) < cd.credit_count; ++i) {
            const CreditEntry& ce = cd.credits[sc + i];
            int y = 30 + i * 44;
            c.fill(10, y, 300, 39, p.card);
            c.rect(10, y, 300, 39, p.border);
            c.text(18, y + 6, ce.file, p.ink, 1, true);
            c.text_right(302, y + 6, ce.license, p.green, 1, true);
            c.text(18, y + 22, ce.author, p.ink_dim, 1);
        }
        draw_softkeys(c, p, "B1: BACK", "WHEEL: SCROLL", "---", false, false);
        return;
    }

    const char* labels[7] = {
        "Theme", "Pad Posture", "Metronome Click", "Free Studio Mode",
        "Audio Credits", "Clear Active Beat", "Reset Mastery"
    };
    const char* vals[7] = {
        s.theme() == UiTheme::WarmPaper ? "WARM PAPER" : "STUDIO SLATE",
        s.layout() == PadLayout::Standard ? "STANDARD (AKAI)" : "MIRRORED (2-HAND)",
        s.metronome_on() ? "ON" : "OFF",
        s.free_studio() ? "ALL UNLOCKED" : "GUIDED CHAPTERS",
        "VIEW LICENSES ->",
        "TAP B3 TO CLEAR",
        "TAP B3 TWICE",
    };

    for (int i = 0; i < 7; ++i) {
        int y = 28 + i * 26;
        bool sel = (i == s.settings_cursor());
        c.fill(10, y, 300, 23, sel ? p.card_hi : p.card);
        c.rect(10, y, 300, 23, sel ? p.accent : p.border);
        c.text(18, y + 8, labels[i], p.ink, 1, sel);
        c.text_right(302, y + 8, vals[i], sel ? p.accent : p.ink_dim, 1, sel);
    }

    draw_softkeys(c, p, "B1: CLOSE", "B2: CHAPTERS", "B3: CHANGE", false, true);
}

void draw_power_menu(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(26, 26, 268, 184, p.card);
    c.rect(26, 26, 268, 184, p.accent);
    c.text_center(160, 38, "MPC METHOD - SYSTEM", p.ink, 1, true);

    static const char* kOpts[5] = {
        "Stay in MPC Method",
        "Launch Stock MPC 1.4",
        "Return to MP Selector",
        "Reboot Device",
        "Power Off Safely"
    };
    for (int i = 0; i < 5; ++i) {
        int y = 60 + i * 26;
        bool sel = (i == s.power_cursor());
        c.fill(40, y, 240, 22, sel ? p.accent : p.inset);
        c.rect(40, y, 240, 22, sel ? p.accent : p.border);
        c.text_center(160, y + 7, kOpts[i], sel ? p.accent_ink : p.ink, 1, sel);
    }

    if (s.power_confirm()) {
        c.text_center(160, 194, "PRESS B3 AGAIN TO CONFIRM!", p.rec_red, 1, true);
    } else {
        c.text_center(160, 194, "Saves profile & syncs SD cleanly", p.ink_dim, 1);
    }

    draw_softkeys(c, p, "B1: STAY", "B2: POWER OFF", "B3: SELECT", false, true);
}

} // namespace

void render_studio_frame(const Studio& s, uint32_t* fb_xrgb8888) {
    if (!fb_xrgb8888) return;
    Palette p = palette_for(s.theme());
    Canvas c(fb_xrgb8888);
    c.clear(p.bg);

    switch (s.view()) {
        case ViewMode::Console:
            if (s.console_mode() == ConsoleMode::TimeCorrect) draw_console_time_correct(c, p, s);
            else if (s.console_mode() == ConsoleMode::Sample) draw_console_sample(c, p, s);
            else if (s.console_mode() == ConsoleMode::Mute) draw_console_mute(c, p, s);
            else draw_console_seq(c, p, s);
            break;
        case ViewMode::Guide:        draw_guide_view(c, p, s); break;
        case ViewMode::Check:        draw_check_view(c, p, s); break;
        case ViewMode::ChapterShelf: draw_chapter_shelf(c, p, s); break;
        case ViewMode::Settings:     draw_settings_view(c, p, s); break;
        case ViewMode::PowerMenu:    draw_power_menu(c, p, s); break;
    }

    // Non-blocking floating toast strip (bottom above softkeys)
    if (s.toast_timer() > 0.0f && s.toast_text()[0]) {
        c.fill(16, 198, 288, 19, p.ink);
        c.rect(16, 198, 288, 19, p.accent);
        c.text_center(160, 204, s.toast_text(), p.bg, 1, true);
    }
}

} // namespace mm
