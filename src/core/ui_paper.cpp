// SPDX-License-Identifier: MIT
// ChromeSpec-driven 320x240 UI shell for MPC Method OS (v1.0.0 Ableton-meets-MPC).
// Strict zero-jargon rule: renders ONLY badges, knobs, and controls active in the current lesson.
#include "ui_paper.h"
#include "canvas.h"
#include "lotus_sprite.h"
#include "math_util.h"

#include <stdio.h>

namespace mm {

namespace {

constexpr uint8_t kBayer4x4[16] = {
     0,  8,  2, 10,
    12,  4, 14,  6,
     3, 11,  1,  9,
    15,  7, 13,  5,
};

void draw_lotus_sprite(Canvas& c, int ox, int oy, int scale, float reveal_0_1, int scan_y) {
    int threshold = static_cast<int>(reveal_0_1 * 16.5f);
    for (int y = 0; y < kLotusH; ++y) {
        int sy = oy + y * scale;
        bool is_scan = (scan_y >= 0 && sy >= scan_y - 2 && sy <= scan_y + 2);
        for (int x = 0; x < kLotusW; ++x) {
            int idx = y * kLotusW + x;
            uint8_t b = kLotusNibbles[idx >> 1];
            uint8_t ci = (idx & 1) ? ((b >> 4) & 0x0F) : (b & 0x0F);
            if (ci == 0) continue;
            uint8_t bayer = kBayer4x4[((y & 3) << 2) | (x & 3)];
            if (bayer >= threshold) continue;
            uint32_t col = kLotusPalette[ci];
            if (is_scan) col = rgb32(255, 224, 218);
            if (scale == 1) c.pixel(ox + x, sy, col);
            else c.fill(ox + x * scale, sy, scale, scale, col);
        }
    }
}

void draw_softkeys(Canvas& c, const Palette& p,
                   const char* b1, const char* b2, const char* b3,
                   bool b2_hi = false, bool b3_hi = false, bool b3_green = false) {
    c.fill(0, 220, kScreenW, 20, p.card);
    c.fill(0, 220, kScreenW, 1, p.border);
    c.fill(106, 221, 1, 19, p.border);
    c.fill(213, 221, 1, 19, p.border);

    c.text_center(kFont10, 53, 224, b1, p.ink);
    if (b2_hi) {
        c.fill(107, 221, 106, 19, p.sky);
        c.text_center(kFont11B, 160, 223, b2, p.accent_ink);
    } else {
        c.text_center(kFont10, 160, 224, b2, p.ink);
    }
    if (b3_green) {
        c.fill(214, 221, 106, 19, p.green);
        c.text_center(kFont11B, 267, 223, b3, p.accent_ink);
    } else if (b3_hi) {
        c.fill(214, 221, 106, 19, p.accent);
        c.text_center(kFont11B, 267, 223, b3, p.accent_ink);
    } else {
        c.text_center(kFont11B, 267, 223, b3, p.accent);
    }
}

void draw_top_bar_chrome(Canvas& c, const Palette& p, const Studio& s, const ChromeSpec& ch) {
    c.fill(0, 0, kScreenW, 20, p.card);
    c.fill(0, 20, kScreenW, 1, p.border);

    const LessonSpec& l = s.active_lesson();
    char title[40];
    if (l.widget == WidgetKind::Playground) {
        if (s.song_mode_active()) snprintf(title, sizeof(title), "Song (Seq %c)", 'A' + s.active_seq_idx());
        else snprintf(title, sizeof(title), "Playground (Seq %c)", 'A' + s.active_seq_idx());
    } else {
        snprintf(title, sizeof(title), "%s %s", l.code, l.title);
    }
    int title_max_x = (ch.top_badges & kTopTransport) ? 136 : 210;
    c.text(kFont11B, 8, 3, title, p.ink, title_max_x);

    if (ch.top_badges & kTopTransport) {
        if (s.is_playing() && s.song_beat() < 0.0f) {
            int cin = clampi(static_cast<int>(floorf(s.song_beat())) + 5, 1, 4);
            char mb[16];
            snprintf(mb, sizeof(mb), "Cnt %d", cin);
            c.pill(kFont10, 140, 2, 42, 16, p.amber, p.amber, mb, p.accent_ink);
        } else if (s.is_recording()) {
            c.pill(kFont10, 140, 2, 42, 16, p.rec_red, p.rec_red, "REC", p.accent_ink);
        } else if (s.is_playing()) {
            c.pill(kFont10, 140, 2, 42, 16, p.green, p.green, "PLAY", p.accent_ink);
        } else {
            c.pill(kFont10, 140, 2, 42, 16, p.inset, p.border, "READY", p.ink_dim);
        }
    }

    char right[40] = {};
    if (ch.top_badges & kTopBpm) {
        char b[16];
        snprintf(b, sizeof(b), "%d BPM", static_cast<int>(s.bpm() + 0.5f));
        str_append(right, sizeof(right), b);
    }
    if (ch.top_badges & kTopQuantize) {
        if (right[0]) str_append(right, sizeof(right), " ");
        if (s.note_repeat_on()) {
            static const char* kNrS[3] = {"NR8", "NR16", "NR32"};
            str_append(right, sizeof(right), kNrS[s.note_repeat_div() % 3]);
        } else {
            const char* qs = (s.quant_strength() == QuantizeStrength::Off) ? "Off"
                           : (s.quant_strength() == QuantizeStrength::Half50 ? "50" : "100");
            str_append(right, sizeof(right), "S:");
            str_append(right, sizeof(right), qs);
        }
    }
    if (ch.top_badges & kTopSwing) {
        if (right[0]) str_append(right, sizeof(right), " ");
        char sw[12];
        snprintf(sw, sizeof(sw), "Sw:%d%%", static_cast<int>(s.swing_pct() + 0.5f));
        str_append(right, sizeof(right), sw);
    }

    if (right[0]) {
        c.text_right(kFont10, 314, 4, right, p.ink_dim);
    } else if (l.unit_idx < s.course().unit_count) {
        c.text_right(kFont10, 314, 4, s.course().units[l.unit_idx].title, p.ink_dim);
    }
}

void draw_dynamic_knob_strip(Canvas& c, const Palette& p, const Studio& s, const ChromeSpec& ch, int y) {
    if (ch.knob_count == 0) return;

    const int n = clampi(ch.knob_count, 1, 3);
    const int gap = 6;
    const int total_w = 304;
    const int cw = (total_w - gap * (n - 1)) / n;

    for (int k = 0; k < n; ++k) {
        int x = 8 + k * (cw + gap);
        const KnobPickup& kp = s.knob_pickup(k);
        const KnobBinding& kb = ch.knobs[k];

        c.fill(x, y, cw, 26, p.card);
        c.rect(x, y, cw, 26, kp.hooked ? p.border : p.amber);

        char lbl[44];
        if (n == 1) snprintf(lbl, sizeof(lbl), "Knob 1: %s", kb.label);
        else snprintf(lbl, sizeof(lbl), "K%d:%s", k + 1, kb.label);

        char vbuf[20];
        s.format_param_value(kb.param, vbuf, sizeof(vbuf));
        int vw = c.text_w(kFont11B, vbuf);
        c.text(kFont10, x + 4, y + 2, lbl, p.ink_dim, x + cw - vw - 6);
        c.text_right(kFont11B, x + cw - 4, y + 1, vbuf, p.ink);

        int bx = x + 5, by = y + 17, bw = cw - 10, bh = 5;
        c.fill(bx, by, bw, bh, p.inset);
        int fill_w = clampi(static_cast<int>(kp.param_val * bw), 0, bw);
        c.fill(bx, by, fill_w, bh, kp.hooked ? p.accent : p.sky);
        if (!kp.hooked) {
            int raw_x = bx + clampi(static_cast<int>((kp.raw_pos / 127.0f) * (bw - 2)), 0, bw - 2);
            c.fill(raw_x, by - 1, 2, bh + 2, p.amber);
        }
    }
}

void draw_lesson_view(Canvas& c, const Palette& p, const Studio& s) {
    ChromeSpec ch;
    s.active_chrome(ch);
    const LessonSpec& l = s.active_lesson();

    draw_top_bar_chrome(c, p, s, ch);

    int body_y = 21;
    if (l.widget != WidgetKind::Playground) {
        c.fill(0, 21, kScreenW, 38, p.card_hi);
        c.fill(0, 59, kScreenW, 1, p.border);
        const AaFont& pf = (s.font_size() == FontSize::Normal) ? kFont10 : kFont13;
        int max_w = s.widget_state().goal_met ? 250 : 304;
        c.draw_wrapped(pf, 8, 22, max_w, 60, l.prompt, p.ink, 0, -2);
        if (s.widget_state().goal_met) {
            c.pill(kFont10, 268, 31, 46, 17, p.green, p.green, "READY", p.accent_ink);
        }
        body_y = 60;
    }

    int body_bottom = (ch.knob_count > 0) ? 189 : 219;
    Rect body{0, body_y, kScreenW, body_bottom - body_y};

    if (s.active_widget()) {
        WidgetContext ctx{const_cast<Studio&>(s), l, const_cast<WidgetState&>(s.widget_state())};
        s.active_widget()->render_body(ctx, c, p, body);
    }

    draw_dynamic_knob_strip(c, p, s, ch, 191);

    const char* b3_lbl = ch.softkeys[2];
    if (l.widget == WidgetKind::CompareQuiz && s.widget_state().goal_met) b3_lbl = "B3: Next >";
    bool b3_green = (l.widget != WidgetKind::Playground) && s.widget_state().goal_met;
    draw_softkeys(c, p, ch.softkeys[0], ch.softkeys[1], b3_lbl, false, false, b3_green);
}

void draw_topics_view(Canvas& c, const Palette& p, const Studio& s) {
    const CourseData& cd = s.course();
    int cur = s.topics_cursor();

    c.fill(0, 0, kScreenW, 22, p.card);
    c.fill(0, 22, kScreenW, 1, p.border);
    c.text(kFont11B, 8, 4, cd.title, p.ink, 210);
    char cnt_str[32];
    snprintf(cnt_str, sizeof(cnt_str), "%d/%d  SHIFT+P16", cur + 1, cd.lesson_count);
    c.text_right(kFont10, 312, 5, cnt_str, p.ink_dim);

    int top = (cur >= 5) ? (cur - 4) : 0;
    const uint32_t unit_cols[7] = {p.accent, p.sky, p.green, p.amber, p.sky, p.accent, p.green};

    for (int row = 0; row < 5 && (top + row) < cd.lesson_count; ++row) {
        int idx = top + row;
        const LessonSpec& l = cd.lessons[idx];
        int y = 27 + row * 37;
        bool sel = (idx == cur);
        bool done = (idx < 32) && ((s.profile().completed_mask & (1u << idx)) != 0);

        c.fill(8, y, 304, 33, sel ? p.card_hi : p.card);
        c.rect(8, y, 304, 33, sel ? p.accent : p.border);

        uint32_t ucol = unit_cols[l.unit_idx % 7];
        c.fill(8, y, 4, 33, ucol);

        char tbuf[42];
        snprintf(tbuf, sizeof(tbuf), "%s  %s", l.code, l.title);
        c.text(sel ? kFont11B : kFont10, 18, y + 3, tbuf, p.ink, 248);

        const char* sub = (l.unit_idx < cd.unit_count) ? cd.units[l.unit_idx].title : "";
        c.text(kFont10, 18, y + 18, sub, p.ink_dim, 248);

        if (done) {
            c.pill(kFont10, 256, y + 8, 50, 16, p.green, p.green, "DONE", p.accent_ink);
        } else if (l.widget == WidgetKind::Playground) {
            c.pill(kFont10, 256, y + 8, 50, 16, p.card_hi, p.green, "OPEN", p.green);
        }
    }

    draw_softkeys(c, p, "B1: Back", "B2: Read Why", "B3: Open", false, true, false);
}

void draw_why_card(Canvas& c, const Palette& p, const Studio& s) {
    int lidx = clampi(s.why_lesson_idx(), 0, s.course().lesson_count - 1);
    const LessonSpec& l = s.course().lessons[lidx];
    const AaFont& cf = card_font_for(s.font_size());

    c.fill(0, 0, kScreenW, 20, p.card);
    c.fill(0, 20, kScreenW, 1, p.border);
    char hdr[44];
    snprintf(hdr, sizeof(hdr), "Why?  %s %s", l.code, l.title);
    c.text(kFont11B, 8, 3, hdr, p.ink, 260);

    static const char* kFShort[3] = {"10px", "13px", "16px"};
    c.text_right(kFont10, 312, 4, kFShort[static_cast<int>(s.font_size())], p.amber);

    c.fill(8, 26, 304, 186, p.card);
    c.rect(8, 26, 304, 186, p.border);

    int vis_lines = (192 - 34) / (static_cast<int>(cf.line_h) + 2);
    if (vis_lines < 1) vis_lines = 1;
    int total = c.draw_wrapped(cf, 16, 34, 288, 34, l.why, p.ink, 999);
    int max_skip = (total > vis_lines) ? (total - vis_lines) : 0;
    int skip = clampi(s.why_scroll() * 2, 0, max_skip);
    c.draw_wrapped(cf, 16, 34, 288, 192, l.why, p.ink, skip);
    if (total > vis_lines) {
        c.text_center(kFont10, 160, 196, "Wheel or -/+ to scroll  |  B2: Font Size", p.ink_dim);
    } else {
        c.text_center(kFont10, 160, 196, "Pads stay live! Press B3 to return", p.ink_dim);
    }

    draw_softkeys(c, p, "B1: Topics", "B2: Font Size", "B3: Back", false, true, false);
}

void draw_groove_check(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(0, 0, kScreenW, 20, p.card);
    c.fill(0, 20, kScreenW, 1, p.border);
    c.text(kFont11B, 10, 3, "Groove Map & Timing Diagnostic", p.ink);

    const StudioReport& r = s.report();
    c.fill(8, 26, 304, 24, r.mastered ? p.green : p.card_hi);
    c.rect(8, 26, 304, 24, r.mastered ? p.green : p.border);
    c.text_center(kFont11B, 160, 31, r.headline, r.mastered ? p.accent_ink : p.ink);

    c.fill(8, 56, 304, 84, p.card);
    c.rect(8, 56, 304, 84, p.border);
    c.text(kFont10, 14, 60, "Timing & Velocity Across 2 Bars", p.ink_dim);
    c.fill(14, 96, 292, 1, p.green);

    for (int i = 0; i < kSeqSteps2Bar; ++i) {
        int sx = 16 + i * 9;
        if ((i % 4) == 0) c.fill(sx + 2, 76, 1, 58, p.inset);
        if (r.step_vel[i] > 0) {
            int oy = clampi(static_cast<int>((r.step_offset_ms[i] / 40.0f) * 18.0f), -18, 18);
            uint32_t dc = (fabsf_mm(static_cast<float>(r.step_offset_ms[i])) <= 15.0f) ? p.green
                        : (r.step_offset_ms[i] < 0 ? p.amber : p.sky);
            c.fill(sx, 94 + oy, 5, 5, dc);
            int vh = clampi((r.step_vel[i] * 14) / 127, 2, 14);
            c.fill(sx + 1, 136 - vh, 3, vh, p.ink_dim);
        }
    }

    c.fill(8, 146, 304, 68, p.card);
    c.rect(8, 146, 304, 68, p.border);
    char stats_ln[64];
    snprintf(stats_ln, sizeof(stats_ln), "Hits: %u (Kick:%u Snare:%u Hat:%u)  Vel: %u-%u",
             r.total_hits, r.kick_hits, r.snare_hits, r.hat_hits, r.min_vel, r.max_vel);
    c.text(kFont10, 16, 151, stats_ln, p.ink_dim, 306);
    c.text(kFont11B, 16, 168, r.coach_1, p.ink, 306);
    c.text(kFont10, 16, 188, r.coach_2, p.ink_dim, 306);

    draw_softkeys(c, p, "B1: Back", s.is_playing() ? "B2: Pause" : "B2: Play",
                  "B3: Studio", s.is_playing(), true, false);
}

void draw_settings_view(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(0, 0, kScreenW, 22, p.card);
    c.fill(0, 22, kScreenW, 1, p.border);
    c.text(kFont11B, 8, 4, s.credits_view() ? "Audio Credits (Provenance)" : "Settings (SHIFT+P16)", p.ink);

    if (s.credits_view()) {
        const CourseData& cd = s.course();
        int sc = s.credits_scroll();
        for (int i = 0; i < 4 && (sc + i) < cd.credit_count; ++i) {
            const CreditEntry& ce = cd.credits[sc + i];
            int y = 28 + i * 46;
            c.fill(8, y, 304, 41, p.card);
            c.rect(8, y, 304, 41, p.border);
            c.text(kFont11B, 14, y + 4, ce.file, p.ink, 220);
            c.text_right(kFont10, 304, y + 5, ce.license, p.green);
            c.text(kFont10, 14, y + 22, ce.author, p.ink_dim, 304);
        }
        draw_softkeys(c, p, "B1: Back", "Wheel: Scroll", "B3: Close", false, false, false);
        return;
    }

    char pack_val[32];
    if (s.course_pack_count() > 1) {
        snprintf(pack_val, sizeof(pack_val), "%s (%d/%d)", s.course().id,
                 s.active_course_pack_idx() + 1, s.course_pack_count());
    } else {
        str_copy(pack_val, sizeof(pack_val), s.course().id);
    }

    static const char* kFontLbl[3] = {"Normal (10px)", "Large (13px)", "XL Kindle (16px)"};
    const char* labels[10] = {
        "Theme", "Card Font Size", "Pad Posture", "Metronome Click",
        "USB SD Card Access", "Export Mix & Stems", "Reset Progress",
        "Intro On Boot", "Course Pack", "Audio Credits"
    };
    const char* vals[10] = {
        s.theme() == UiTheme::StudioSlate ? "Dark Slate" : "Warm Paper",
        kFontLbl[static_cast<int>(s.font_size())],
        s.layout() == PadLayout::Standard ? "Standard (Akai)" : "Mirrored (2-Hand)",
        s.metronome_on() ? "On" : "Off",
        "Mount to PC >",
        "WAV + Stems + XPM",
        s.settings_reset_confirm() ? "CONFIRM B3!" : "Tap B3 Twice",
        s.profile().intro_dismissed == 0 ? "Show" : "Skipped",
        pack_val,
        "View Licenses >",
    };

    int cur = s.settings_cursor();
    int top = (cur >= 6) ? (cur - 5) : 0;
    for (int row = 0; row < 6 && (top + row) < 10; ++row) {
        int i = top + row;
        int y = 28 + row * 31;
        bool sel = (i == cur);
        c.fill(8, y, 304, 27, sel ? p.card_hi : p.card);
        c.rect(8, y, 304, 27, sel ? p.accent : p.border);
        c.text(sel ? kFont11B : kFont10, 14, y + 6, labels[i], p.ink, 175);
        uint32_t vc = (i == 6 && s.settings_reset_confirm()) ? p.rec_red : (sel ? p.accent : p.ink_dim);
        c.text_right(sel ? kFont11B : kFont10, 304, y + 6, vals[i], vc);
    }

    draw_softkeys(c, p, "B1: Close", "B2: Topics", "B3: Select", false, true, false);
}

void draw_power_menu(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(18, 12, 284, 202, p.card);
    c.rect(18, 12, 284, 202, p.accent);
    c.text_center(kFont11B, 160, 18, "MPC Method - System", p.ink);

    static const char* kOpts[6] = {
        "Stay in MPC Method",
        "USB SD Card Access",
        "Launch Stock MPC 1.4",
        "Return to MP Selector",
        "Reboot Device",
        "Power Off Safely"
    };
    for (int i = 0; i < 6; ++i) {
        int y = 38 + i * 25;
        bool sel = (i == s.power_cursor());
        uint32_t bg = sel ? ((i == 1) ? p.sky : p.accent) : p.inset;
        c.fill(32, y, 256, 21, bg);
        c.rect(32, y, 256, 21, sel ? bg : p.border);
        c.text_center(sel ? kFont11B : kFont10, 160, y + 4, kOpts[i], sel ? p.accent_ink : p.ink);
    }

    if (s.power_confirm()) {
        c.text_center(kFont11B, 160, 193, "PRESS B3 AGAIN TO CONFIRM!", p.rec_red);
    } else {
        c.text_center(kFont10, 160, 194, "Saves profile & Playground beat safely", p.ink_dim);
    }

    draw_softkeys(c, p, "B1: Stay", "B2: Power Off", "B3: Select", false, true, false);
}

void draw_usb_sd_view(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(0, 0, kScreenW, 22, p.card);
    c.fill(0, 22, kScreenW, 1, p.border);
    c.text(kFont11B, 10, 4, "USB SD Card Access", p.sky);

    UsbSdStatus st = s.usb_sd_status();
    const char* badge = (st == UsbSdStatus::Active) ? "ACTIVE"
                      : (st == UsbSdStatus::Error ? "ERROR"
                      : (st == UsbSdStatus::Reconnecting ? "REMOUNT" : "WAIT"));
    uint32_t bcol = (st == UsbSdStatus::Active) ? p.green
                  : (st == UsbSdStatus::Error ? p.rec_red : p.amber);
    c.pill(kFont10, 242, 3, 70, 16, bcol, bcol, badge, p.accent_ink);

    c.fill(8, 28, 304, 184, p.card);
    c.rect(8, 28, 304, 184, bcol);

    c.text_center(kFont13, 160, 38, st == UsbSdStatus::Active ? "SD CARD MOUNTED TO USB"
                                    : (st == UsbSdStatus::Error ? "UNABLE TO MOUNT SD"
                                    : "PREPARING SD CARD..."), bcol);
    c.text_center(kFont10, 160, 60, s.usb_sd_msg(), p.ink);

    c.fill(18, 82, 284, 1, p.border);
    c.text(kFont10, 20, 92,  "1. Plug USB-C cable into your computer", p.ink_dim);
    c.text(kFont10, 20, 110, "2. Add courses in /MPC-Method/courses/", p.ink_dim);
    c.text(kFont10, 20, 128, "3. Safely EJECT / umount card on computer", p.amber);
    c.text(kFont10, 20, 146, "4. Press B3 below to reconnect to MPC", p.green);

    c.fill(18, 168, 284, 1, p.border);
    c.text_center(kFont10, 160, 178, "MPC audio is paused while card is shared over USB.", p.ink_dim);
    c.text_center(kFont10, 160, 193, "New courses & samples reload automatically on exit.", p.sky);

    bool can_exit = (st == UsbSdStatus::Active || st == UsbSdStatus::Error);
    draw_softkeys(c, p, can_exit ? "B1: Close" : "...",
                  "USB Mass Storage",
                  can_exit ? "B3: Done" : "Working...",
                  false, can_exit, st == UsbSdStatus::Active);
}

void draw_boot_splash(Canvas& c, const Palette& p, const Studio& s) {
    float prog = s.boot_progress();
    c.clear(rgb32(10, 12, 17));

    for (int col = 0; col < 20; ++col) {
        int x = 8 + col * 16;
        int head = static_cast<int>(prog * 220.0f + col * 31.0f) % 240;
        for (int k = 0; k < 4; ++k) {
            int y = head - k * 12;
            if (y < 4 || y > 218) continue;
            c.fill(x, y, 2, 4, (k == 0) ? rgb32(118, 36, 30) : rgb32(36, 16, 20));
        }
    }

    float reveal = clampf(prog * 1.85f, 0.12f, 1.0f);
    int scan_y = (prog > 0.30f && prog < 0.88f)
        ? static_cast<int>(24.0f + ((prog - 0.30f) / 0.58f) * 108.0f) : -10;
    draw_lotus_sprite(c, 96, 24, 2, reveal, scan_y);

    if (scan_y >= 24 && scan_y <= 132) {
        c.fill(64, scan_y, 192, 1, p.accent);
        c.fill(96, scan_y + 1, 128, 1, p.amber);
    }

    c.text_center(kFont13, 160, 136, "MPC METHOD OS  v1.0.0", p.ink);
    if (prog < 0.35f) {
        c.text_center(kFont10, 160, 158, "Starting AC50 Display & Soft-Start Audio...", p.ink_dim);
    } else if (prog < 0.78f) {
        c.text_center(kFont10, 160, 158, "Loading 1977 Fender Rhodes & 6-Unit Course...", p.sky);
    } else {
        c.text_center(kFont10, 160, 158, "Ready! Tap any pad to skip", p.green);
    }

    c.fill(44, 184, 232, 8, p.card);
    c.rect(44, 184, 232, 8, p.accent);
    c.fill(46, 186, clampi(static_cast<int>(228.0f * prog), 4, 228), 4, p.accent);
}

void draw_welcome_view(Canvas& c, const Palette& p, const Studio& s) {
    c.fill(0, 0, kScreenW, 22, p.card);
    c.fill(0, 22, kScreenW, 1, p.border);
    c.text(kFont11B, 10, 4, "Welcome to MPC Method", p.accent);
    c.text_right(kFont10, 312, 5, "v1.0.0", p.ink_dim);

    c.fill(8, 28, 304, 186, p.card);
    c.rect(8, 28, 304, 186, p.border);

    draw_lotus_sprite(c, 16, 36, 1, 1.0f, -10);
    c.text(kFont13, 90, 38, "Learn Beats & Sound", p.ink);
    c.draw_wrapped(kFont10, 90, 58, 214, 96,
                   "6 units from first kick to chopping, mixing, 1.4 resample & full studio.",
                   p.ink_dim, 0, 1);

    c.fill(16, 98, 288, 1, p.border);

    c.fill(16, 108, 6, 6, p.accent);
    c.text(kFont11B, 28, 104, "Pads", p.ink);
    c.text(kFont10, 104, 105, "= Play sounds, scales, chops & steps", p.ink_dim);

    c.fill(16, 130, 6, 6, p.sky);
    c.text(kFont11B, 28, 126, "Wheel", p.ink);
    c.text(kFont10, 104, 127, "= Switch lanes / presets (Push: Why)", p.ink_dim);

    c.fill(16, 152, 6, 6, p.amber);
    c.text(kFont11B, 28, 148, "K1 - K3", p.ink);
    c.text(kFont10, 104, 149, "= Live BPM, Swing, Filter, Trim & FX", p.ink_dim);

    c.fill(16, 174, 288, 1, p.border);
    c.text_center(kFont10, 160, 182, "B1: All 6 Units & Playground   |   SHIFT+P16: Settings", p.ink_dim);
    c.text_center(kFont10, 160, 197, "Press Power for USB SD Mount or Stock MPC 1.4", p.ink_dim);

    bool hide_next = (s.profile().intro_dismissed != 0);
    draw_softkeys(c, p, "B1: Topics",
                  hide_next ? "[x] Hide Intro" : "[ ] Hide Intro",
                  "B3: Start 1.1 >", hide_next, true, false);
}

} // namespace

void render_studio_frame(const Studio& s, uint32_t* fb_xrgb8888) {
    if (!fb_xrgb8888) return;
    Palette p = palette_for(s.theme());
    Canvas c(fb_xrgb8888);
    c.clear(p.bg);

    switch (s.view()) {
        case ViewMode::BootSplash:  draw_boot_splash(c, p, s); return;
        case ViewMode::Welcome:     draw_welcome_view(c, p, s); break;
        case ViewMode::Lesson:      draw_lesson_view(c, p, s); break;
        case ViewMode::WhyCard:     draw_why_card(c, p, s); break;
        case ViewMode::Topics:      draw_topics_view(c, p, s); break;
        case ViewMode::GrooveCheck: draw_groove_check(c, p, s); break;
        case ViewMode::Settings:    draw_settings_view(c, p, s); break;
        case ViewMode::PowerMenu:   draw_power_menu(c, p, s); break;
        case ViewMode::UsbSdAccess: draw_usb_sd_view(c, p, s); break;
    }

    if (s.toast_timer() > 0.0f && s.toast_text()[0]) {
        if (s.view() == ViewMode::Lesson && s.active_lesson().widget != WidgetKind::Playground) {
            c.fill(4, 23, 312, 34, p.ink);
            c.rect(4, 23, 312, 34, p.accent);
            c.text_center(kFont11B, 160, 32, s.toast_text(), p.bg);
        } else {
            c.fill(10, 196, 300, 20, p.ink);
            c.rect(10, 196, 300, 20, p.accent);
            c.text_center(kFont10, 160, 199, s.toast_text(), p.bg);
        }
    }
}

} // namespace mm
