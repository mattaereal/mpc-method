// SPDX-License-Identifier: MIT
#include "widgets.h"
#include "studio.h"

#include <stdio.h>

namespace mm {

namespace {

uint32_t role_col(const Palette& p, int idx) {
    switch (idx & 3) {
        case 0: return p.accent;
        case 1: return p.amber;
        case 2: return p.green;
        default: return p.sky;
    }
}

Rgb role_rgb(int idx) {
    static const Rgb kCols[4] = {
        {118, 42, 26},  // Kick terracotta
        {118, 80, 18},  // Snare amber
        {28, 102, 66},  // Hat emerald
        {32, 82, 122},  // Chord sky
    };
    return kCols[idx & 3];
}

} // namespace

void PadLabWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.state.last_lab_pad = 0;
    ctx.state.param_start_val = ctx.studio.get_param_norm(KnobParam::Quantize);
    ctx.state.param_min_seen = ctx.state.param_start_val;
    ctx.state.param_max_seen = ctx.state.param_start_val;

    if (ctx.lesson.pad_lab_sub == PadLabSub::MeetSounds) {
        ctx.studio.set_playing(false);
        ctx.studio.set_recording(false);
    } else if (ctx.lesson.pad_lab_sub == PadLabSub::LiveRecBridge) {
        ctx.studio.set_playing(false);
        ctx.studio.set_recording(false);
        if (!ctx.lesson.carry_pattern) {
            ctx.studio.clear_active_sequence();
            ctx.studio.set_swing_pct(50.0f);
        }
        ctx.studio.set_quant_strength(QuantizeStrength::Half50);
    }
}

void PadLabWidget::on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) {
    if (!pressed || pad < 0 || pad >= kNumPads) return;

    int count = clampi(ctx.lesson.lab_pad_count, 1, 4);
    if (pad >= count) {
        ctx.studio.show_toast("Use the 4 glowing pads on the bottom row", 1.3f);
        return;
    }

    if (ctx.lesson.pad_lab_sub == PadLabSub::MeetSounds) {
        ctx.state.preview_playing = false;
        int slot = ctx.lesson.lab_pads[pad];
        ctx.studio.trigger_slot_direct(slot, velocity, pad);
        ctx.state.last_lab_pad = pad;
        ctx.state.tapped_mask |= static_cast<uint16_t>(1u << pad);
        if (!ctx.state.goal_met &&
            (ctx.state.tapped_mask & ctx.lesson.goal.target_mask) == ctx.lesson.goal.target_mask) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
            ctx.studio.show_toast("All 4 sounds heard! Press B3: Next >", 2.0f);
        }
        return;
    }

    // LiveRecBridge (1.7): direct guided slots 0..3 (matches screen labels even in Mirrored layout!)
    int slot = ctx.lesson.lab_pads[pad];
    if (ctx.studio.erase_held()) {
        ctx.studio.erase_pad_slot_all(slot);
        return;
    }

    ctx.state.last_lab_pad = pad;
    ctx.studio.trigger_slot_record(slot, velocity, pad, true);
    if (ctx.studio.is_recording() && ctx.studio.is_playing()) {
        ctx.state.live_hits_recorded++;
        if (!ctx.state.goal_met && ctx.state.live_hits_recorded >= ctx.lesson.goal.min_hits) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
            ctx.studio.show_toast("Nice live take! Press B3: Next >", 2.0f);
        }
    }
}

void PadLabWidget::on_button(WidgetContext& ctx, Button btn, bool pressed) {
    if (!pressed) return;

    if (ctx.lesson.pad_lab_sub == PadLabSub::MeetSounds) {
        if (btn == Button::B2 || btn == Button::Play) {
            ctx.state.preview_playing = !ctx.state.preview_playing;
            ctx.state.preview_timer = 0.0f;
            ctx.state.preview_step = -1;
            if (!ctx.state.preview_playing) ctx.studio.dsp().stop_all_voices();
        } else if (btn == Button::Stop) {
            ctx.state.preview_playing = false;
            ctx.studio.dsp().stop_all_voices();
        }
        return;
    }

    // LiveRecBridge (1.7)
    if (btn == Button::B2) {
        ctx.studio.clear_active_sequence();
        ctx.state.live_hits_recorded = 0;
        ctx.studio.show_toast("Beat cleared for a fresh live take", 1.4f);
    } else if (btn == Button::Play) {
        if (ctx.studio.is_playing()) {
            ctx.studio.set_playing(false);
        } else {
            ctx.studio.set_recording(false);
            ctx.studio.set_playing(true, false);
        }
    } else if (btn == Button::Stop) {
        ctx.studio.set_playing(false);
        ctx.studio.set_recording(false);
    } else if (btn == Button::SeqRecord) {
        if (ctx.studio.is_recording()) {
            ctx.studio.set_recording(false);
            ctx.studio.show_toast("Live Record OFF (listening)", 1.2f);
        } else {
            ctx.studio.set_edit_step(0, false); // Release step cursor so view tracks smoothly
            ctx.studio.set_recording(true);
            if (!ctx.studio.is_playing()) {
                ctx.studio.set_playing(true, ctx.studio.count_in_on());
            }
            ctx.studio.show_toast("Recording! Tap Pads 1-4 in time", 1.6f);
        }
    } else if (btn == Button::Minus || btn == Button::Plus) {
        ctx.studio.step_edit_cursor(btn == Button::Plus ? 1 : -1);
    } else if (btn == Button::Erase) {
        int st = ctx.studio.edit_cursor_active() ? ctx.studio.edit_step() : ctx.studio.current_step_seq();
        ctx.studio.erase_step_at(st);
        char msg[36];
        snprintf(msg, sizeof(msg), "Erased Step %d", st + 1);
        ctx.studio.show_toast(msg, 1.0f);
    }
}

void PadLabWidget::on_param_changed(WidgetContext& ctx, KnobParam param, float norm) {
    (void)param;
    (void)norm;
    if (ctx.lesson.pad_lab_sub == PadLabSub::LiveRecBridge && !ctx.state.goal_met) {
        // Also let users feel Quantize smoothly while jamming
        if (ctx.state.live_hits_recorded >= 2) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
        }
    }
}

void PadLabWidget::on_encoder(WidgetContext& ctx, int delta) {
    int dir = (delta > 0) ? 1 : -1;
    if (ctx.lesson.pad_lab_sub == PadLabSub::MeetSounds) {
        int count = clampi(ctx.lesson.lab_pad_count, 1, 4);
        ctx.state.last_lab_pad = (ctx.state.last_lab_pad + dir + count) % count;
        ctx.studio.dsp().trigger_click(false, 0.14f);
    } else {
        // In 1.7 LiveRecBridge, Wheel scrubs the Step Cursor across all 32 steps (never duplicates K1 Snap!)
        ctx.studio.step_edit_cursor(dir);
    }
}

void PadLabWidget::on_tick(WidgetContext& ctx, float dt) {
    if (ctx.lesson.pad_lab_sub != PadLabSub::MeetSounds || !ctx.state.preview_playing) return;

    // Musical 1-bar 8th-note demo using ONLY the 4 introduced sounds!
    float step_dur = 60.0f / (ctx.lesson.default_bpm * 2.0f); // 8th-note interval
    ctx.state.preview_timer += dt;
    int step = static_cast<int>(ctx.state.preview_timer / step_dur);
    if (step >= 8) {
        ctx.state.preview_timer -= step_dur * 8.0f;
        step = 0;
        ctx.state.preview_step = -1;
    }
    if (step != ctx.state.preview_step) {
        ctx.state.preview_step = step;
        // Beat 1: Kick + Hat + Rhodes; Beat 2: Snare + Hat; Beat 3: Kick + Hat; Beat 4: Snare + Hat
        if (step == 0) {
            ctx.studio.trigger_slot_direct(ctx.lesson.lab_pads[0], 116, 0);
            ctx.studio.trigger_slot_direct(ctx.lesson.lab_pads[3], 92, 3);
            ctx.state.last_lab_pad = 0;
        } else if (step == 2 || step == 6) {
            ctx.studio.trigger_slot_direct(ctx.lesson.lab_pads[1], 112, 1);
            ctx.state.last_lab_pad = 1;
        } else if (step == 4 || step == 5) {
            ctx.studio.trigger_slot_direct(ctx.lesson.lab_pads[0], step == 4 ? 110 : 88, 0);
            ctx.state.last_lab_pad = 0;
        }
        ctx.studio.trigger_slot_direct(ctx.lesson.lab_pads[2], (step % 2 == 0) ? 90 : 58, 2);
    }
}

void PadLabWidget::render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const {
    const Studio& s = ctx.studio;
    const LessonSpec& l = ctx.lesson;

    if (l.pad_lab_sub == PadLabSub::MeetSounds) {
        // Big waveform & sound role inspector card (y = body.y + 4 .. body.y + 82)
        int cy = body.y + 4;
        int ch = 78;
        int lp = clampi(ctx.state.last_lab_pad, 0, 3);
        int slot = l.lab_pads[lp];
        uint32_t rc = role_col(p, lp);

        c.fill(8, cy, 304, ch, p.card);
        c.rect(8, cy, 304, ch, rc);

        char hdr[48];
        snprintf(hdr, sizeof(hdr), "Pad %d: %s", lp + 1, s.pad_param(slot).name);
        c.text(kFont13, 16, cy + 5, hdr, rc);
        c.text_right(kFont10, 304, cy + 8, l.lab_captions[lp], p.ink);

        // Live waveform box inside inspector card
        int wx = 16, wy = cy + 28, ww = 288, wh = 42;
        c.fill(wx, wy, ww, wh, p.inset);
        c.rect(wx, wy, ww, wh, p.border);
        int mid_y = wy + wh / 2;
        c.fill(wx + 1, mid_y, ww - 2, 1, p.border);
        if (s.samples().is_loaded(slot) && s.samples().slot(slot).peaks.valid) {
            const WaveformPeaks& pk = s.samples().slot(slot).peaks;
            float boost = 1.0f + s.pad_flash(lp) * 0.35f;
            for (int px = 0; px < ww - 4; ++px) {
                int bin = clampi((px * kPeakBins) / (ww - 4), 0, kPeakBins - 1);
                int hi = clampi(static_cast<int>((pk.max_val[bin] * 17 * boost) / 127), 0, 19);
                int lo = clampi(static_cast<int>((pk.min_val[bin] * 17 * boost) / 127), -19, 0);
                c.fill(wx + 2 + px, mid_y - hi, 1, (hi - lo) + 1, rc);
            }
        }

        // 4 large tactile Pad Tiles matching physical bottom row P1..P4
        int py = cy + ch + 8;
        int ph = body.y + body.h - py - 4;
        if (ph > 66) ph = 66;
        for (int i = 0; i < 4; ++i) {
            int px = 8 + i * 77;
            int sl = l.lab_pads[i];
            uint32_t col = role_col(p, i);
            bool fl = s.pad_flash(i) > 0.1f;
            bool tapped = (ctx.state.tapped_mask & (1u << i)) != 0;

            c.fill(px, py, 73, ph, fl ? col : p.card);
            c.rect(px, py, 73, ph, col);
            if (i == lp && !fl) c.rect(px + 1, py + 1, 71, ph - 2, col);

            char pnum[10];
            snprintf(pnum, sizeof(pnum), "Pad %d", i + 1);
            c.text_center(kFont10, px + 36, py + 6, pnum, fl ? p.accent_ink : col);
            c.text_center(kFont11B, px + 36, py + 23, s.pad_param(sl).name, fl ? p.accent_ink : p.ink);

            if (tapped) {
                c.pill(kFont10, px + 14, py + ph - 20, 45, 14,
                       fl ? p.accent_ink : p.green, fl ? p.accent_ink : p.green,
                       "HEARD", fl ? col : p.accent_ink);
            } else {
                c.text_center(kFont10, px + 36, py + ph - 17, "Tap me", p.ink_dim);
            }
        }
        return;
    }

    // LiveRecBridge (1.7): Show ALL 32 steps simultaneously (Bar 1 + Bar 2) so playhead NEVER gets stuck!
    int y = body.y + 3;
    const SequenceData& seq = s.active_seq();
    int cur_st = (s.is_playing() && s.song_beat() >= 0.0f) ? s.current_step_seq() : -1;

    // 2-Bar 32-step live strip (y .. y+50)
    c.fill(8, y, 304, 50, p.card);
    c.rect(8, y, 304, 50, p.border);
    char bhdr[56];
    if (s.edit_cursor_active()) {
        snprintf(bhdr, sizeof(bhdr), "Cursor: Step %d/32  (ERASE deletes here)", s.edit_step() + 1);
        c.text(kFont10, 14, y + 1, bhdr, p.amber);
    } else {
        c.text(kFont10, 14, y + 1, "Your 2-Bar Live Beat  (Wheel: Step Cursor, ERASE: Del)", p.ink_dim);
    }

    for (int bar = 0; bar < 2; ++bar) {
        int ry = y + 16 + bar * 16;
        char bl[4];
        snprintf(bl, sizeof(bl), "B%d", bar + 1);
        c.text(kFont10, 12, ry + 1, bl, p.ink_dim);
        for (int i = 0; i < 16; ++i) {
            int st = bar * 16 + i;
            int sx = 30 + i * 17;
            bool is_ph = (st == cur_st);
            bool is_ed = s.edit_cursor_active() && (st == s.edit_step());
            c.fill(sx, ry, 15, 13, is_ph ? p.card_hi : ((i % 4 == 0) ? p.card_hi : p.inset));
            if (is_ed) c.rect(sx, ry, 15, 13, p.amber);
            else if (is_ph) c.rect(sx, ry, 15, 13, p.sky);

            uint16_t mask = 0;
            for (int tr = 0; tr < kNumTracks; ++tr) mask |= seq.tracks[tr][st].pad_mask;
            if (mask & (1u << 0)) c.fill(sx + 2, ry + 8, 11, 3, p.accent);
            if (mask & (1u << 1)) c.fill(sx + 2, ry + 5, 11, 3, p.amber);
            if (mask & (1u << 2)) c.fill(sx + 2, ry + 2, 11, 2, p.green);
            if (mask & (1u << 3)) c.fill(sx + 6, ry + 2, 3, 9, p.sky);
        }
    }

    // Live Pocket Meter (y+53 .. y+78: labels cleanly on top, bar underneath!)
    int my = y + 53;
    c.fill(8, my, 304, 24, p.card);
    c.rect(8, my, 304, 24, p.border);
    c.text(kFont10, 16, my + 1, "Early", p.ink_dim);
    c.text_center(kFont10, 160, my + 1, "On Beat", p.green);
    c.text_right(kFont10, 304, my + 1, "Late", p.ink_dim);
    c.fill(24, my + 17, 272, 3, p.inset);
    c.fill(159, my + 14, 2, 8, p.green);
    if (s.last_hit_timer() > 0.0f) {
        float norm = clampf(static_cast<float>(s.last_hit_offset_ms()) / 40.0f, -1.0f, 1.0f);
        int mx = 160 + static_cast<int>(norm * 126.0f);
        uint32_t mc = (fabsf_mm(static_cast<float>(s.last_hit_offset_ms())) <= 15.0f) ? p.green
                    : (s.last_hit_offset_ms() < 0 ? p.amber : p.sky);
        c.fill(mx - 4, my + 13, 8, 9, mc);
    }

    // 4 bottom Pad Tiles (y+81 .. y+121)
    int py = my + 28;
    for (int i = 0; i < 4; ++i) {
        int px = 8 + i * 77;
        uint32_t col = role_col(p, i);
        bool fl = s.pad_flash(i) > 0.1f;
        c.fill(px, py, 73, 40, fl ? col : p.card);
        c.rect(px, py, 73, 40, col);
        char pnum[10];
        snprintf(pnum, sizeof(pnum), "Pad %d", i + 1);
        c.text_center(kFont10, px + 36, py + 4, pnum, fl ? p.accent_ink : col);
        c.text_center(kFont11B, px + 36, py + 19, l.lab_captions[i], fl ? p.accent_ink : p.ink);
    }
}

void PadLabWidget::get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3); // Unused pads P5..P16 stay 100% DARK!
    int count = clampi(ctx.lesson.lab_pad_count, 1, 4);
    float breath = 0.72f + 0.28f * sinf(ctx.studio.time_sec() * 3.6f);

    for (int i = 0; i < count; ++i) {
        Rgb base = role_rgb(i);
        float fl = ctx.studio.pad_flash(i);
        if (fl > 0.05f) {
            out_rgb[i][0] = static_cast<uint8_t>(clampi(static_cast<int>(base.r + fl * 95), 0, 127));
            out_rgb[i][1] = static_cast<uint8_t>(clampi(static_cast<int>(base.g + fl * 95), 0, 127));
            out_rgb[i][2] = static_cast<uint8_t>(clampi(static_cast<int>(base.b + fl * 95), 0, 127));
        } else {
            bool untapped = (ctx.lesson.pad_lab_sub == PadLabSub::MeetSounds) &&
                            ((ctx.state.tapped_mask & (1u << i)) == 0);
            float sc = untapped ? breath : 0.78f;
            out_rgb[i][0] = static_cast<uint8_t>(base.r * sc);
            out_rgb[i][1] = static_cast<uint8_t>(base.g * sc);
            out_rgb[i][2] = static_cast<uint8_t>(base.b * sc);
        }
    }
}

void PadLabWidget::get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    memset(out_btn, 0, static_cast<int>(Button::Count));
    bool blink = (static_cast<int>(ctx.studio.time_sec() * 4.0f) % 2) == 0;

    if (ctx.lesson.pad_lab_sub == PadLabSub::MeetSounds) {
        out_btn[static_cast<int>(Button::Play)] = ctx.state.preview_playing ? 255 : 50;
        out_btn[static_cast<int>(Button::Stop)] = ctx.state.preview_playing ? 120 : 0;
        return;
    }

    // LiveRecBridge: guide eye to SEQ REC!
    out_btn[static_cast<int>(Button::Play)] = ctx.studio.is_playing() ? 255 : 55;
    out_btn[static_cast<int>(Button::Stop)] = ctx.studio.is_playing() ? 130 : 35;
    out_btn[static_cast<int>(Button::SeqRecord)] = ctx.studio.is_recording() ? 255 : (blink ? 200 : 50);
    out_btn[static_cast<int>(Button::Erase)] = ctx.studio.erase_held() ? 255 : 45;
}

} // namespace mm
