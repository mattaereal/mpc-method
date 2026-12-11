// SPDX-License-Identifier: MIT
// Full progressive 4-track Akai MPC Playground widget:
// Plain-English track labels (Drums / Chords / Bass / Perc), Step Cursor ERASE,
// SHIFT+P14 Time Correct Swing, SAMPLE 2-page waveform editor, and MUTE performance console.
#include "widgets.h"
#include "studio.h"

#include <stdio.h>

namespace mm {

namespace {

void place_step_cell(SequenceData& seq, int tr, int step, uint8_t slot, uint8_t vel) {
    if (tr < 0 || tr >= kNumTracks || step < 0 || step >= kSeqMaxSteps) return;
    StepCell& c = seq.tracks[tr][step];
    c.pad_mask |= static_cast<uint16_t>(1u << (slot & 15));
    c.vel = vel;
    c.micro_ms = 0;
}

const char* load_playground_preset(Studio& s, int idx) {
    s.clear_active_sequence();
    SequenceData& seq = s.active_seq_mut();
    seq.step_count = kSeqSteps2Bar;

    switch (idx & 3) {
        case 0: // Neo-Soul 90: ALL 4 tracks visibly populated (Drums, Rhodes Chords, 808 Bass, Shaker!)
            s.set_bpm(90.0f);
            s.set_swing_pct(56.0f);
            s.apply_ascii_lane(0, "x.......x.x....."); // Kick
            s.apply_ascii_lane(1, "....x.......x..."); // Snare
            s.apply_ascii_lane(2, "x.o.x.o.x.o.x.o."); // Closed Hat
            s.apply_ascii_lane(9, "..o...o...o...o."); // Soft Shaker (Track 3 Perc)
            // Visible 2-bar Rhodes progression right in Track 1 (Chords): Dm9 -> G13 -> Cmaj9 -> A7alt!
            place_step_cell(seq, 1, 0,  12, 108);
            place_step_cell(seq, 1, 6,  12, 74);
            place_step_cell(seq, 1, 8,  13, 104);
            place_step_cell(seq, 1, 16, 14, 108);
            place_step_cell(seq, 1, 22, 14, 74);
            place_step_cell(seq, 1, 24, 15, 102);
            // Visible 808 Sub foundation in Track 2 (Bass)!
            place_step_cell(seq, 2, 0,  4, 104);
            place_step_cell(seq, 2, 8,  4, 96);
            place_step_cell(seq, 2, 16, 4, 104);
            place_step_cell(seq, 2, 24, 4, 94);
            return "Preset: Neo-Soul 90 (4 Tracks)";
        case 1: // House 122: 4-on-floor + offbeat hats + Rhodes chord stabs + Ride
            s.set_bpm(122.0f);
            s.set_swing_pct(52.0f);
            s.apply_ascii_lane(0, "x...x...x...x..."); // 4-on-floor Kick
            s.apply_ascii_lane(5, "....x.......x..."); // Room Clap
            s.apply_ascii_lane(6, "..o...o...o...o."); // Offbeat Open Hat
            s.apply_ascii_lane(11, "x...x...x...x..."); // Jazz Ride (Track 3 Perc)
            place_step_cell(seq, 1, 0,  12, 102);
            place_step_cell(seq, 1, 6,  13, 92);
            place_step_cell(seq, 1, 16, 14, 102);
            place_step_cell(seq, 1, 22, 15, 92);
            place_step_cell(seq, 2, 2,  4, 92);
            place_step_cell(seq, 2, 10, 4, 92);
            place_step_cell(seq, 2, 18, 4, 92);
            place_step_cell(seq, 2, 26, 4, 92);
            return "Preset: House 122 (4 Tracks)";
        case 2: // Boom-Bap 92: 16th-note swung pocket + Rimshot + Rhodes chops
            s.set_bpm(92.0f);
            s.set_swing_pct(60.0f);
            s.apply_ascii_lane(0, "x..x....x.x....x"); // 16th Kick
            s.apply_ascii_lane(1, "....x.......x..."); // Snare
            s.apply_ascii_lane(2, "x.o.x.oxx.o.x.ox"); // 16th Hats
            s.apply_ascii_lane(7, ".......o.......o"); // Wood Rimshot (Track 3 Perc)
            place_step_cell(seq, 1, 0,  12, 106);
            place_step_cell(seq, 1, 10, 13, 96);
            place_step_cell(seq, 1, 16, 14, 106);
            place_step_cell(seq, 1, 26, 15, 96);
            place_step_cell(seq, 2, 0,  4, 102);
            place_step_cell(seq, 2, 10, 4, 94);
            place_step_cell(seq, 2, 16, 4, 102);
            return "Preset: Boom-Bap 92 (Swung)";
        default: // Empty Canvas: instant wipe so you can build cleanly from scratch!
            s.set_swing_pct(50.0f);
            return "Empty Canvas (Ready to Record)";
    }
}

} // namespace

void PlaygroundWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.studio.reset_master_fx_neutral();
    ctx.studio.set_console_mode(ConsoleMode::Seq);
    if (!ctx.studio.has_recorded_notes()) {
        load_playground_preset(ctx.studio, 0);
        ctx.state.preset_idx = 1;
    } else {
        ctx.state.preset_idx = 0;
    }
}

void PlaygroundWidget::on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) {
    if (!pressed || pad < 0 || pad >= kNumPads) return;
    Studio& s = ctx.studio;

    // Official Stock 1.4.0.8 SHIFT + Pad shortcuts!
    if (s.shift_held()) {
        if (pad == 0) {
            // SHIFT+P1 Full Level handled in Studio::on_pad
            return;
        }
        return;
    }

    if (s.console_mode() == ConsoleMode::Mute) {
        if (pad < kNumTracks) {
            s.toggle_track_mute(pad);
        } else if (pad == 4) {
            s.toggle_bed_mute();
        }
        return;
    }

    int slot = s.physical_to_kit_slot(pad);
    if (s.console_mode() == ConsoleMode::Sample) {
        s.set_selected_pad(slot);
    }

    // Hold ERASE + Pad wipes that pad across the sequence (with full Undo + no release double-erase!)
    if (s.erase_held()) {
        s.erase_pad_slot_all(slot);
        return;
    }

    s.trigger_kit_pad(pad, velocity, true);
}

void PlaygroundWidget::on_button(WidgetContext& ctx, Button btn, bool pressed) {
    if (!pressed) return;
    Studio& s = ctx.studio;

    if (btn == Button::B2) {
        const char* msg = load_playground_preset(s, ctx.state.preset_idx);
        ctx.state.preset_idx = (ctx.state.preset_idx + 1) % 4;
        s.sync_knob_targets();
        if (ctx.state.preset_idx != 0 && !s.is_playing()) {
            s.set_playing(true, false);
        }
        s.show_toast(msg, 1.5f);
    } else if (btn == Button::B3) {
        s.run_groove_check();
    } else if (btn == Button::Play) {
        if (s.is_playing()) {
            s.set_playing(false);
        } else {
            s.set_recording(false);
            s.set_playing(true, false);
        }
    } else if (btn == Button::Stop) {
        s.set_playing(false);
        s.set_recording(false);
    } else if (btn == Button::SeqRecord) {
        if (s.is_recording()) {
            s.set_recording(false);
            s.show_toast("Record OFF", 1.0f);
        } else {
            s.set_recording(true);
            if (!s.is_playing()) s.set_playing(true, s.count_in_on());
            s.show_toast("Recording over loop!", 1.3f);
        }
    } else if (btn == Button::Seq) {
        s.set_console_mode(ConsoleMode::Seq);
    } else if (btn == Button::Sample) {
        s.set_console_mode(s.console_mode() == ConsoleMode::Sample ? ConsoleMode::Seq : ConsoleMode::Sample);
    } else if (btn == Button::Mute) {
        s.set_console_mode(s.console_mode() == ConsoleMode::Mute ? ConsoleMode::Seq : ConsoleMode::Mute);
    } else if (btn == Button::WheelPush) {
        if (s.console_mode() == ConsoleMode::Sample) {
            s.toggle_sample_page();
        } else {
            s.open_view(ViewMode::WhyCard);
        }
    } else if (btn == Button::TapTempo) {
        s.handle_tap_tempo();
    } else if (btn == Button::Minus || btn == Button::Plus) {
        if (s.shift_held()) {
            if (btn == Button::Minus) s.undo_last();
            else s.redo_last();
        } else {
            s.step_edit_cursor(btn == Button::Plus ? 1 : -1);
        }
    } else if (btn == Button::Erase) {
        if (s.shift_held()) {
            s.clear_active_sequence();
            s.show_toast("Cleared all 4 tracks!", 1.2f);
        } else {
            int st = s.edit_cursor_active() ? s.edit_step() : s.current_step_seq();
            s.erase_step_at(st);
            char msg[36];
            snprintf(msg, sizeof(msg), "Erased Step %d (SHIFT- Undo)", st + 1);
            s.show_toast(msg, 1.1f);
        }
    } else if (btn == Button::PadBank) {
        s.show_toast("Pad Bank A (16 pads active)", 1.1f);
    }
}

void PlaygroundWidget::on_param_changed(WidgetContext& ctx, KnobParam param, float norm) {
    (void)ctx;
    (void)param;
    (void)norm;
}

void PlaygroundWidget::on_encoder(WidgetContext& ctx, int delta) {
    Studio& s = ctx.studio;
    int dir = (delta > 0) ? 1 : -1;
    if (s.console_mode() == ConsoleMode::TimeCorrect) {
        s.set_swing_pct(clampf(s.swing_pct() + static_cast<float>(dir), 50.0f, 68.0f));
        s.sync_knob_targets();
    } else if (s.console_mode() == ConsoleMode::Sample) {
        s.set_selected_pad((s.selected_pad() + dir + kNumPads) % kNumPads);
    } else {
        s.set_bpm(clampf(s.bpm() + static_cast<float>(delta), 60.0f, 190.0f));
    }
}

void PlaygroundWidget::on_tick(WidgetContext& ctx, float dt) {
    (void)ctx;
    (void)dt;
}

void PlaygroundWidget::render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const {
    const Studio& s = ctx.studio;
    (void)ctx;

    if (s.console_mode() == ConsoleMode::TimeCorrect) {
        int y = body.y + 4;
        c.fill(8, y, 304, body.h - 8, p.card);
        c.rect(8, y, 304, body.h - 8, p.border);
        c.text(kFont11B, 16, y + 8, "Time Correct (SHIFT+P14) - MPC 16th Swing", p.ink);
        c.text(kFont10, 16, y + 26, "MPC Swing delays ONLY 'e' and 'a' offbeats:", p.ink_dim);

        static const char* kSubs[4] = {"1", "e", "&", "a"};
        c.text(kFont10, 16, y + 50, "50% Straight", p.ink_dim);
        c.fill(104, y + 55, 192, 2, p.border);
        for (int i = 0; i < 4; ++i) {
            int x = 104 + i * 48;
            c.fill(x - 1, y + 49, 3, 14, p.ink_dim);
            c.text_center(kFont10, x, y + 65, kSubs[i], p.ink_dim);
        }

        char sw_lbl[20];
        snprintf(sw_lbl, sizeof(sw_lbl), "%d%% Swing", static_cast<int>(s.swing_pct() + 0.5f));
        c.text(kFont11B, 16, y + 92, sw_lbl, p.accent);
        c.fill(104, y + 97, 192, 2, p.border);
        float sw_frac = (clampf(s.swing_pct(), 50.0f, 68.0f) - 50.0f) * 0.01f;
        int shift_px = static_cast<int>(sw_frac * 96.0f);
        for (int i = 0; i < 4; ++i) {
            bool odd = (i % 2) == 1;
            int x = 104 + i * 48 + (odd ? shift_px : 0);
            uint32_t col = odd ? p.accent : p.green;
            c.fill(x - 2, y + 88, 5, 20, col);
            c.text_center(kFont11B, x, y + 110, kSubs[i], col);
        }
        c.text(kFont10, 16, y + body.h - 24, "Twist K3 Swing or Wheel  |  Press SEQ to return", p.ink_dim);
        return;
    }

    if (s.console_mode() == ConsoleMode::Sample) {
        int sp = s.selected_pad();
        const PadParams& pm = s.pad_param(sp);
        int y = body.y + 2;
        char hdr[64];
        snprintf(hdr, sizeof(hdr), "Sample: Pad %d %s (Page %d/2 - Push Wheel)", sp + 1, pm.name, s.sample_page() + 1);
        c.text(kFont11B, 10, y + 2, hdr, p.ink);

        int wy = y + 20;
        int wh = body.h - 40;
        c.fill(10, wy, 300, wh, p.inset);
        c.rect(10, wy, 300, wh, p.border);
        int mid_y = wy + wh / 2;
        c.fill(11, mid_y, 298, 1, p.border);

        if (s.samples().is_loaded(sp)) {
            const SampleBuffer& sb = s.samples().slot(sp);
            if (sb.peaks.valid) {
                int amp = (wh / 2) - 4;
                for (int px = 0; px < 296; ++px) {
                    int bin = clampi((px * kPeakBins) / 296, 0, kPeakBins - 1);
                    int hi = (sb.peaks.max_val[bin] * amp) / 127;
                    int lo = (sb.peaks.min_val[bin] * amp) / 127;
                    c.fill(12 + px, mid_y - hi, 1, (hi - lo) + 1, p.sky);
                }
            }
            uint32_t len = sb.frames > 0 ? sb.frames : 1u;
            uint32_t ef = (pm.end_frame > 0 && pm.end_frame <= len) ? pm.end_frame : len;
            int sx = 12 + static_cast<int>((static_cast<float>(pm.start_frame) / len) * 294.0f);
            int ex = 12 + static_cast<int>((static_cast<float>(ef) / len) * 294.0f);
            c.fill(sx, wy + 1, 2, wh - 2, p.green);
            c.fill(ex, wy + 1, 2, wh - 2, p.accent);
        }
        char meta[48];
        snprintf(meta, sizeof(meta), "Mute Grp: %d   |   Wheel: Select Pad", pm.mute_group > 0 ? pm.mute_group : 0);
        c.text(kFont10, 12, wy + wh + 4, meta, p.ink_dim);
        return;
    }

    if (s.console_mode() == ConsoleMode::Mute) {
        c.text(kFont11B, 10, body.y + 4, "Track Mute (Tap Pads 1 to 4)", p.ink);
        static const char* kNames[4] = {"P1 Drums", "P2 Chords", "P3 Bass", "P4 Perc"};
        for (int i = 0; i < 4; ++i) {
            int col = i % 2;
            int row = i / 2;
            int x = 14 + col * 148;
            int y = body.y + 26 + row * 68;
            bool muted = s.track_muted(i);
            c.fill(x, y, 140, 56, muted ? p.inset : p.card);
            c.rect(x, y, 140, 56, muted ? p.rec_red : p.green);
            c.text_center(kFont11B, x + 70, y + 10, kNames[i], muted ? p.ink_dim : p.ink);
            c.pill(kFont10, x + 38, y + 31, 64, 16, muted ? p.rec_red : p.green,
                   muted ? p.rec_red : p.green, muted ? "MUTED" : "ACTIVE", p.accent_ink);
        }
        return;
    }

    // Default Playground Mode: Clean 4-Track Sequencer with Plain-English Track Names!
    const SequenceData& seq = s.active_seq();
    const int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
    int cur_st = s.is_playing() ? s.current_step_seq() : -1;
    int focus_st = s.edit_cursor_active() ? s.edit_step() : (cur_st >= 0 ? cur_st : s.edit_step());
    int page_off = (focus_st >= 32) ? 32 : 0;

    static const char* kTrackNames[4] = {"Drums", "Chords", "Bass", "Perc"};
    const uint32_t tr_cols[4] = {p.accent, p.sky, p.green, p.amber};

    int y0 = body.y + 2;
    char shdr[20];
    snprintf(shdr, sizeof(shdr), "Step %d", focus_st + 1);
    c.text(kFont10, 6, y0 + 2, shdr, s.edit_cursor_active() ? p.amber : p.ink_dim);
    for (int col = 0; col < 32; ++col) {
        int sx = 54 + col * 8;
        if ((col % 4) == 0) {
            char bnum[4];
            snprintf(bnum, sizeof(bnum), "%d", ((col / 4) % 4) + 1);
            c.text(kFont10, sx + 1, y0 + 1, bnum, (col % 16 == 0) ? p.ink : p.ink_dim);
        }
    }

    for (int tr = 0; tr < kNumTracks; ++tr) {
        int ry = y0 + 16 + tr * 25;
        bool muted = s.track_muted(tr);
        c.fill(6, ry, 44, 21, muted ? p.inset : p.card);
        c.rect(6, ry, 44, 21, muted ? p.border : tr_cols[tr]);
        c.text_center(kFont10, 28, ry + 5, kTrackNames[tr], muted ? p.ink_dim : p.ink);

        for (int col = 0; col < 32 && (page_off + col) < sc; ++col) {
            int step = page_off + col;
            int sx = 54 + col * 8;
            bool is_ph = (step == cur_st);
            bool is_ed = (step == s.edit_step()) && (s.edit_cursor_active() || !s.is_playing());
            uint32_t cell_bg = is_ph ? p.card_hi : ((col % 4 == 0) ? p.card : p.inset);
            c.fill(sx, ry, 7, 21, cell_bg);
            if (is_ed) c.rect(sx, ry, 7, 21, p.amber);
            else if (is_ph) c.rect(sx, ry, 7, 21, p.sky);

            const StepCell& cell = seq.tracks[tr][step];
            if (cell.pad_mask != 0) {
                int vh = clampi(static_cast<int>((cell.vel / 127.0f) * 17.0f), 4, 17);
                c.fill(sx + 1, ry + 19 - vh, 5, vh, muted ? p.ink_dim : tr_cols[tr]);
            }
        }
    }

    // Bottom hint / pocket meter inside Playground body (clean 2-tier layout, zero overlap!)
    int my = y0 + 117;
    c.fill(6, my, 308, 25, p.card);
    c.rect(6, my, 308, 25, p.border);
    if (s.edit_cursor_active()) {
        c.text(kFont10, 12, my + 6, "[-/+] Move Step   |   [ERASE] Delete Here   |   [SHIFT-] Undo", p.amber);
    } else {
        c.text(kFont10, 14, my + 1, "Early", p.ink_dim);
        c.text_center(kFont10, 160, my + 1, "Pocket", p.green);
        c.text_right(kFont10, 306, my + 1, "Late", p.ink_dim);
        c.fill(24, my + 17, 272, 3, p.inset);
        c.fill(159, my + 14, 2, 9, p.green);
        if (s.last_hit_timer() > 0.0f) {
            float norm = clampf(static_cast<float>(s.last_hit_offset_ms()) / 40.0f, -1.0f, 1.0f);
            int mx = 160 + static_cast<int>(norm * 126.0f);
            uint32_t mc = (fabsf_mm(static_cast<float>(s.last_hit_offset_ms())) <= 15.0f) ? p.green
                        : (s.last_hit_offset_ms() < 0 ? p.amber : p.sky);
            c.fill(mx - 4, my + 14, 8, 9, mc);
        }
    }

    int py = my + 27;
    if (py + 14 <= body.y + body.h) {
        c.text(kFont10, 8, py, "Wheel: BPM  |  B2: Presets  |  SHIFT+ERASE: Clear", p.ink_dim);
    }
}

void PlaygroundWidget::get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3);
    const Studio& s = ctx.studio;
    float breath = 0.68f + 0.32f * sinf(s.time_sec() * 3.6f);

    if (s.console_mode() == ConsoleMode::Mute) {
        for (int t = 0; t < kNumTracks; ++t) {
            if (s.track_muted(t)) { out_rgb[t][0] = 85; out_rgb[t][1] = 12; out_rgb[t][2] = 12; }
            else { out_rgb[t][0] = 18; out_rgb[t][1] = 95; out_rgb[t][2] = 48; }
        }
        if (s.bed_muted()) { out_rgb[4][0] = 85; out_rgb[4][1] = 12; out_rgb[4][2] = 12; }
        else { out_rgb[4][0] = 28; out_rgb[4][1] = 75; out_rgb[4][2] = 100; }
        return;
    }

    static const Rgb kRoleCol[4] = {
        {118, 42, 26},  // Drums / Kick
        {115, 76, 20},  // Snare / Clap
        {34, 96, 66},   // Hats / Perc
        {36, 78, 118},  // Chords / Melodic
    };
    for (int p = 0; p < kNumPads; ++p) {
        int slot = s.physical_to_kit_slot(p);
        int role = (slot == 0 || slot == 4) ? 0
                 : (slot == 1 || slot == 5) ? 1
                 : (slot == 2 || slot == 6 || slot == 7 || slot == 9 || slot == 11) ? 2 : 3;
        float fl = s.pad_flash(p);
        if (fl > 0.05f) {
            out_rgb[p][0] = static_cast<uint8_t>(clampi(static_cast<int>(kRoleCol[role].r + fl * 95), 0, 127));
            out_rgb[p][1] = static_cast<uint8_t>(clampi(static_cast<int>(kRoleCol[role].g + fl * 95), 0, 127));
            out_rgb[p][2] = static_cast<uint8_t>(clampi(static_cast<int>(kRoleCol[role].b + fl * 95), 0, 127));
        } else {
            float sc = (s.console_mode() == ConsoleMode::Sample && slot == s.selected_pad()) ? breath : 0.72f;
            out_rgb[p][0] = static_cast<uint8_t>(kRoleCol[role].r * sc);
            out_rgb[p][1] = static_cast<uint8_t>(kRoleCol[role].g * sc);
            out_rgb[p][2] = static_cast<uint8_t>(kRoleCol[role].b * sc);
        }
    }
}

void PlaygroundWidget::get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    memset(out_btn, 0, static_cast<int>(Button::Count));
    const Studio& s = ctx.studio;
    out_btn[static_cast<int>(Button::Play)] = s.is_playing() ? 255 : 65;
    out_btn[static_cast<int>(Button::Stop)] = s.is_playing() ? 130 : 40;
    out_btn[static_cast<int>(Button::SeqRecord)] = s.is_recording() ? 255 : 55;
    out_btn[static_cast<int>(Button::Erase)] = s.erase_held() ? 255 : 45;
    out_btn[static_cast<int>(Button::Mute)] = (s.console_mode() == ConsoleMode::Mute) ? 255 : 55;
    out_btn[static_cast<int>(Button::Sample)] = (s.console_mode() == ConsoleMode::Sample) ? 255 : 55;
    out_btn[static_cast<int>(Button::Seq)] = (s.console_mode() == ConsoleMode::Seq) ? 180 : 55;
    out_btn[static_cast<int>(Button::TapTempo)] = 50;
}

} // namespace mm
