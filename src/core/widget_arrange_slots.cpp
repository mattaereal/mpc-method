// SPDX-License-Identifier: MIT
// Unit 5 Song Structure & Live Performance Drop widget (ArrangeSlots):
//   - arrange_mode == 0 (5.1 Sequences A & B): 4-section subtractive Song Timeline (Intro/A/Drop/B)
//   - arrange_mode == 1 (5.2 Performance Drop): Live Mute Drums -> Sweep Filter/Echo -> Drop Back In!
#include "widgets.h"
#include "studio.h"

#include <stdio.h>

namespace mm {

namespace {

void seed_full_arrangement_beat(Studio& s) {
    s.clear_active_sequence();
    SequenceData& seq = s.active_seq_mut();
    seq.step_count = kSeqSteps2Bar;
    s.apply_ascii_lane(0, "x.......x.x....."); // Kick
    s.apply_ascii_lane(1, "....x.......x..."); // Snare
    s.apply_ascii_lane(2, "x.o.x.o.x.o.x.o."); // Closed Hat
    s.apply_ascii_lane(9, "..o...o...o...o."); // Soft Shaker (Track 3 Perc)

    auto put = [&](int tr, int st, uint8_t slot, uint8_t vel) {
        seq.tracks[tr][st].pad_mask |= static_cast<uint16_t>(1u << slot);
        seq.tracks[tr][st].vel = vel;
        seq.tracks[tr][st].micro_ms = 0;
    };
    put(1, 0,  12, 108); put(1, 6,  12, 74); put(1, 8,  13, 104);
    put(1, 16, 14, 108); put(1, 22, 14, 74); put(1, 24, 15, 102);
    put(2, 0,  4, 104);  put(2, 8,  4, 96);  put(2, 16, 4, 104); put(2, 24, 4, 94);
}

void apply_block_mutes(Studio& s, uint8_t mask) {
    for (int t = 0; t < kNumTracks; ++t) {
        bool want_mute = ((mask & (1u << t)) == 0);
        if (s.track_muted(t) != want_mute) s.toggle_track_mute(t);
    }
}

} // namespace

void ArrangeSlotsWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.studio.set_recording(false);
    ctx.studio.reset_master_fx_neutral();
    seed_full_arrangement_beat(ctx.studio);

    // Subtractive arrangement defaults: Intro (Chords), Verse A (Drums+Chords+Bass),
    // Drop (Chords+Perc), Chorus B (All 4 tracks!)
    ctx.state.arrange_masks[0] = 0x02;
    ctx.state.arrange_masks[1] = 0x07;
    ctx.state.arrange_masks[2] = 0x0A;
    ctx.state.arrange_masks[3] = 0x0F;
    ctx.state.arrange_sel_block = 1;
    ctx.state.arrange_play_block = 0;
    ctx.state.arrange_beat = 0.0f;

    if (ctx.lesson.arrange_mode == 1) {
        // 5.2 Performance Drop: start with ALL 4 tracks active & bright!
        apply_block_mutes(ctx.studio, 0x0F);
        ctx.studio.set_master_fx_state(0.96f, 0.22f, 0.0f, 0.14f, 0.08f);
    } else {
        apply_block_mutes(ctx.studio, ctx.state.arrange_masks[0]);
    }
    ctx.studio.set_playing(true, false);
}

void ArrangeSlotsWidget::on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) {
    (void)velocity;
    if (!pressed) return;
    Studio& s = ctx.studio;
    WidgetState& st = ctx.state;

    if (ctx.lesson.arrange_mode == 1) {
        // 5.2 Performance Drop: Pads 1..4 toggle Track Mutes live!
        if (pad >= 0 && pad < kNumTracks) {
            s.toggle_track_mute(pad);
            s.set_pad_flash(pad, 1.0f);
            if (pad == 0) {
                if (s.track_muted(0)) {
                    st.drop_muted_drums = true;
                    s.show_toast("Drums dropped! Now sweep K1 Filter", 1.5f);
                } else if (st.drop_muted_drums && st.drop_swept_lpf) {
                    st.drop_returned_drums = true;
                    if (!st.goal_met) {
                        st.goal_met = true;
                        s.mark_current_lesson_completed();
                        s.show_toast("BOOM! Clean MPC drop! Press B3: Studio", 2.0f);
                    }
                }
            }
        } else {
            s.show_toast("Tap Pads 1-4 to mute/unmute tracks!", 1.2f);
        }
        return;
    }

    // 5.1 Sequences A & B
    if (pad >= 0 && pad < 4) {
        st.arrange_sel_block = pad;
        st.arrange_play_block = pad;
        st.arrange_beat = static_cast<float>(pad) * 8.0f;
        apply_block_mutes(s, st.arrange_masks[pad]);
        s.set_pad_flash(pad, 1.0f);
        st.edits_made++;
        if (!st.goal_met && st.edits_made >= ctx.lesson.goal.min_hits) {
            st.goal_met = true;
            s.mark_current_lesson_completed();
            s.show_toast("Song sections flowing! Press B3: Next >", 1.8f);
        }
    } else if (pad >= 4 && pad < 8) {
        int tr = pad - 4;
        uint8_t bit = static_cast<uint8_t>(1u << tr);
        st.arrange_masks[st.arrange_sel_block] ^= bit;
        if (st.arrange_play_block == st.arrange_sel_block) {
            apply_block_mutes(s, st.arrange_masks[st.arrange_sel_block]);
        }
        s.set_pad_flash(pad, 1.0f);
        st.edits_made++;
        if (!st.goal_met && st.edits_made >= ctx.lesson.goal.min_hits) {
            st.goal_met = true;
            s.mark_current_lesson_completed();
            s.show_toast("Custom arrangement built! Press B3: Next >", 1.8f);
        }
    }
}

void ArrangeSlotsWidget::on_button(WidgetContext& ctx, Button btn, bool pressed) {
    if (!pressed) return;
    Studio& s = ctx.studio;
    WidgetState& st = ctx.state;

    if (btn == Button::Play) {
        s.set_playing(!s.is_playing(), false);
    } else if (btn == Button::Stop) {
        s.set_playing(false);
    } else if (btn == Button::Mute && ctx.lesson.arrange_mode == 1) {
        // Mirror Pad 1 Drums mute so pressing the physical MUTE button works naturally!
        on_pad(ctx, 0, 110, true);
    } else if (btn == Button::B2) {
        if (ctx.lesson.arrange_mode == 1) {
            apply_block_mutes(s, 0x0F);
            s.set_master_fx_state(0.96f, 0.22f, 0.0f, 0.14f, 0.08f);
            s.sync_knob_targets();
            s.show_toast("All tracks + FX reset!", 1.2f);
        } else {
            // Build dramatic lift: Intro (Chords), Verse (Drums+Chords), Drop (Chords+Bass), Chorus (All + Open Hat)
            st.arrange_masks[0] = 0x02;
            st.arrange_masks[1] = 0x03;
            st.arrange_masks[2] = 0x06;
            st.arrange_masks[3] = 0x0F;
            s.apply_ascii_lane(6, "..o...o...o...o."); // Add Open Hat lift!
            st.edits_made += 2;
            if (!st.goal_met) {
                st.goal_met = true;
                s.mark_current_lesson_completed();
            }
            s.show_toast("Built Intro -> Verse -> Drop -> Chorus!", 1.5f);
        }
    }
}

void ArrangeSlotsWidget::on_param_changed(WidgetContext& ctx, KnobParam param, float norm) {
    if (ctx.lesson.arrange_mode == 1) {
        if (param == KnobParam::MasterLpf && norm < 0.58f) {
            ctx.state.drop_swept_lpf = true;
            if (ctx.state.drop_muted_drums && !ctx.state.drop_returned_drums) {
                ctx.studio.show_toast("Tension built! Now unmute Pad 1!", 1.3f);
            }
        }
    }
}

void ArrangeSlotsWidget::on_encoder(WidgetContext& ctx, int delta) {
    if (ctx.lesson.arrange_mode == 0) {
        int dir = (delta > 0) ? 1 : -1;
        ctx.state.arrange_sel_block = (ctx.state.arrange_sel_block + dir + 4) % 4;
        ctx.studio.dsp().trigger_click(false, 0.18f);
    }
}

void ArrangeSlotsWidget::on_tick(WidgetContext& ctx, float dt) {
    if (ctx.lesson.arrange_mode != 0 || !ctx.studio.is_playing()) return;
    WidgetState& st = ctx.state;
    st.arrange_beat += dt * (ctx.studio.bpm() / 60.0f);
    if (st.arrange_beat >= 32.0f) st.arrange_beat -= 32.0f;
    int blk = clampi(static_cast<int>(st.arrange_beat / 8.0f), 0, 3);
    if (blk != st.arrange_play_block) {
        st.arrange_play_block = blk;
        apply_block_mutes(ctx.studio, st.arrange_masks[blk]);
    }
}

void ArrangeSlotsWidget::render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const {
    const Studio& s = ctx.studio;
    const WidgetState& st = ctx.state;
    const uint32_t tr_cols[4] = {p.accent, p.sky, p.green, p.amber};
    static const char* kTrNames[4] = {"Drums", "Chords", "Bass", "Perc"};

    if (ctx.lesson.arrange_mode == 1) {
        // 5.2 Performance Drop UI: 4-track Mute Deck + Filter/Echo tension checklist!
        int y = body.y + 4;
        // 3-step live drop checklist bar
        c.fill(8, y, 304, 24, p.card);
        c.rect(8, y, 304, 24, st.goal_met ? p.green : p.border);
        c.text(kFont10, 14, y + 6, st.drop_muted_drums ? "[x] 1.Mute P1" : "[ ] 1.Mute P1",
               st.drop_muted_drums ? p.green : p.ink);
        c.text_center(kFont10, 160, y + 6, st.drop_swept_lpf ? "[x] 2.Filter" : "[ ] 2.Filter",
                      st.drop_swept_lpf ? p.green : p.ink);
        c.text_right(kFont10, 306, y + 6, st.drop_returned_drums ? "[x] 3.Drop!" : "[ ] 3.Drop!",
                     st.drop_returned_drums ? p.green : p.amber);

        // 4 live track mute tiles
        int ty = y + 30;
        for (int i = 0; i < 4; ++i) {
            int tx = 8 + i * 77;
            bool muted = s.track_muted(i);
            c.fill(tx, ty, 73, 56, muted ? p.inset : p.card);
            c.rect(tx, ty, 73, 56, muted ? p.rec_red : tr_cols[i]);
            char pn[10];
            snprintf(pn, sizeof(pn), "Pad %d", i + 1);
            c.text_center(kFont10, tx + 36, ty + 5, pn, muted ? p.ink_dim : tr_cols[i]);
            c.text_center(kFont11B, tx + 36, ty + 20, kTrNames[i], muted ? p.ink_dim : p.ink);
            c.pill(kFont10, tx + 11, ty + 38, 51, 13, muted ? p.rec_red : p.green,
                   muted ? p.rec_red : p.green, muted ? "MUTED" : "LIVE", p.accent_ink);
        }

        // Tension meter showing Cutoff & Echo sweep live
        int my = ty + 62;
        c.fill(8, my, 304, 26, p.card);
        c.rect(8, my, 304, 26, p.border);
        float tension = clampf((1.0f - s.master_lpf()) * 0.7f + s.master_dly() * 0.6f, 0.0f, 1.0f);
        c.text(kFont10, 14, my + 7, "Drop Tension:", p.ink_dim);
        c.fill(102, my + 8, 198, 10, p.inset);
        c.rect(102, my + 8, 198, 10, p.border);
        c.fill(104, my + 10, clampi(static_cast<int>(tension * 194.0f), 2, 194), 6,
               tension > 0.45f ? p.amber : p.sky);
        return;
    }

    // 5.1 Song Structure Timeline: 4 horizontal Song Blocks (Intro / Verse A / Drop / Chorus B)
    static const char* kBlockNames[4] = {"1. Intro", "2. Verse A", "3. Drop", "4. Chorus B"};
    int y = body.y + 4;
    for (int b = 0; b < 4; ++b) {
        int bx = 8 + b * 77;
        bool playing_blk = (b == st.arrange_play_block);
        bool sel_blk = (b == st.arrange_sel_block);
        c.fill(bx, y, 73, 96, playing_blk ? p.card_hi : p.card);
        c.rect(bx, y, 73, 96, playing_blk ? p.sky : (sel_blk ? p.accent : p.border));
        if (playing_blk) c.fill(bx, y, 73, 3, p.sky);

        c.text_center(kFont10, bx + 36, y + 6, kBlockNames[b], playing_blk ? p.sky : p.ink);

        // Mini stacked track bars inside block
        for (int t = 0; t < 4; ++t) {
            int ry = y + 24 + t * 16;
            bool on = (st.arrange_masks[b] & (1u << t)) != 0;
            c.fill(bx + 6, ry, 61, 12, on ? tr_cols[t] : p.inset);
            c.rect(bx + 6, ry, 61, 12, on ? tr_cols[t] : p.border);
            c.text_center(kFont10, bx + 36, ry - 1, kTrNames[t], on ? p.accent_ink : p.ink_dim);
        }
    }

    // Bottom interactive row legend: P5..P8 track toggles for selected block
    int ly = y + 102;
    c.fill(8, ly, 304, 46, p.card);
    c.rect(8, ly, 304, 46, p.border);
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "Editing %s (P5-P8 toggle tracks):", kBlockNames[st.arrange_sel_block]);
    c.text(kFont10, 14, ly + 4, hdr, p.accent);
    for (int t = 0; t < 4; ++t) {
        int tx = 14 + t * 74;
        bool on = (st.arrange_masks[st.arrange_sel_block] & (1u << t)) != 0;
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "P%d %s", t + 5, kTrNames[t]);
        c.pill(kFont10, tx, ly + 22, 68, 17, on ? tr_cols[t] : p.inset,
               on ? tr_cols[t] : p.border, lbl, on ? p.accent_ink : p.ink_dim);
    }
}

void ArrangeSlotsWidget::get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3);
    const Studio& s = ctx.studio;
    const WidgetState& st = ctx.state;

    if (ctx.lesson.arrange_mode == 1) {
        for (int t = 0; t < 4; ++t) {
            if (s.track_muted(t)) { out_rgb[t][0] = 95; out_rgb[t][1] = 14; out_rgb[t][2] = 14; }
            else { out_rgb[t][0] = 20; out_rgb[t][1] = 104; out_rgb[t][2] = 56; }
        }
        return;
    }

    // Pads 1..4 = Song Blocks (Sky = playing, Terracotta = selected, dim slate = other)
    for (int b = 0; b < 4; ++b) {
        if (b == st.arrange_play_block) { out_rgb[b][0] = 24; out_rgb[b][1] = 98; out_rgb[b][2] = 126; }
        else if (b == st.arrange_sel_block) { out_rgb[b][0] = 118; out_rgb[b][1] = 44; out_rgb[b][2] = 26; }
        else { out_rgb[b][0] = 26; out_rgb[b][1] = 32; out_rgb[b][2] = 42; }
    }
    // Pads 5..8 = Track toggles for selected block!
    static const Rgb kTrRgb[4] = {{118, 42, 26}, {32, 82, 122}, {28, 102, 66}, {118, 80, 18}};
    for (int t = 0; t < 4; ++t) {
        bool on = (st.arrange_masks[st.arrange_sel_block] & (1u << t)) != 0;
        out_rgb[4 + t][0] = on ? kTrRgb[t].r : 16;
        out_rgb[4 + t][1] = on ? kTrRgb[t].g : 16;
        out_rgb[4 + t][2] = on ? kTrRgb[t].b : 18;
    }
}

void ArrangeSlotsWidget::get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    memset(out_btn, 0, static_cast<int>(Button::Count));
    out_btn[static_cast<int>(Button::Play)] = ctx.studio.is_playing() ? 255 : 65;
    out_btn[static_cast<int>(Button::Stop)] = ctx.studio.is_playing() ? 130 : 30;
    if (ctx.lesson.arrange_mode == 1) {
        out_btn[static_cast<int>(Button::Mute)] = ctx.studio.track_muted(0) ? 255 : 75;
    }
}

} // namespace mm
