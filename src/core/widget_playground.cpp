// SPDX-License-Identifier: MIT
// Full progressive 4-track Akai MPC 1.4.0.8 Playground widget:
//   - SEQ (Seq A/B/C/D switcher + 4-track pattern + pocket meter + Step Cursor ERASE)
//   - SHIFT+P14 Time Correct (Quantize, Micro-Shift, MPC 16th Swing)
//   - SAMPLE (2-page 3-knob waveform trim + Auto-Zero + Tune/Atk/Dec/Lvl)
//   - MUTE (4-tile track performance deck, zero ghost Pad 5!)
//   - KNOB FX (Live studio SVF Filter + Resonance + Echo/Reverb curve)
//   - 16 LEVELS (D Minor Scale pitched 16-pad instrument for selected_pad_)
//   - CHOP (8-slice Soul Loop waveform slicer)
#include "widgets.h"
#include "studio.h"

#include <math.h>
#include <stdio.h>

namespace mm {

namespace {

// 16-pad D Minor Scale semitone map for 16 LEVELS (2+ octaves, roots at P1, P8, P15!)
constexpr int8_t kScale16Semis[16] = {
    -12, -10, -9, -7, -5, -4, -2, 0,
      2,   3,  5,  7,  8, 10, 12, 14
};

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
        case 0:
            s.set_bpm(90.0f);
            s.set_swing_pct(56.0f);
            s.apply_ascii_lane(0, "x.......x.x.....");
            s.apply_ascii_lane(1, "....x.......x...");
            s.apply_ascii_lane(2, "x.o.x.o.x.o.x.o.");
            s.apply_ascii_lane(9, "..o...o...o...o.");
            place_step_cell(seq, 1, 0,  12, 108);
            place_step_cell(seq, 1, 6,  12, 74);
            place_step_cell(seq, 1, 8,  13, 104);
            place_step_cell(seq, 1, 16, 14, 108);
            place_step_cell(seq, 1, 22, 14, 74);
            place_step_cell(seq, 1, 24, 15, 102);
            place_step_cell(seq, 2, 0,  4, 104);
            place_step_cell(seq, 2, 8,  4, 96);
            place_step_cell(seq, 2, 16, 4, 104);
            place_step_cell(seq, 2, 24, 4, 94);
            return "Preset: Neo-Soul 90 (4 Tracks)";
        case 1:
            s.set_bpm(122.0f);
            s.set_swing_pct(52.0f);
            s.apply_ascii_lane(0, "x...x...x...x...");
            s.apply_ascii_lane(5, "....x.......x...");
            s.apply_ascii_lane(6, "..o...o...o...o.");
            s.apply_ascii_lane(11, "x...x...x...x...");
            place_step_cell(seq, 1, 0,  12, 102);
            place_step_cell(seq, 1, 6,  13, 92);
            place_step_cell(seq, 1, 16, 14, 102);
            place_step_cell(seq, 1, 22, 15, 92);
            place_step_cell(seq, 2, 2,  4, 92);
            place_step_cell(seq, 2, 10, 4, 92);
            place_step_cell(seq, 2, 18, 4, 92);
            place_step_cell(seq, 2, 26, 4, 92);
            return "Preset: House 122 (4 Tracks)";
        case 2:
            s.set_bpm(92.0f);
            s.set_swing_pct(60.0f);
            s.apply_ascii_lane(0, "x..x....x.x....x");
            s.apply_ascii_lane(1, "....x.......x...");
            s.apply_ascii_lane(2, "x.o.x.oxx.o.x.ox");
            s.apply_ascii_lane(7, ".......o.......o");
            place_step_cell(seq, 1, 0,  12, 106);
            place_step_cell(seq, 1, 10, 13, 96);
            place_step_cell(seq, 1, 16, 14, 106);
            place_step_cell(seq, 1, 26, 15, 96);
            place_step_cell(seq, 2, 0,  4, 102);
            place_step_cell(seq, 2, 10, 4, 94);
            place_step_cell(seq, 2, 16, 4, 102);
            return "Preset: Boom-Bap 92 (Swung)";
        default:
            s.set_swing_pct(50.0f);
            return "Empty Canvas (Ready to Record)";
    }
}

void play_chop_pad_pg(Studio& s, int slice, uint8_t vel, int pad) {
    int slot = 16;
    if (!s.samples().is_loaded(slot)) {
        s.trigger_slot_direct(12 + (slice & 3), vel, pad);
        return;
    }
    const SampleBuffer& sb = s.samples().slot(slot);
    uint32_t slen = sb.frames / 8u;
    uint32_t sf = static_cast<uint32_t>(slice & 7) * slen;
    uint32_t ef = ((slice & 7) == 7) ? sb.frames : (sf + slen);
    sf = s.samples().find_zero_crossing(slot, sf, 64);
    if (sf >= ef) sf = static_cast<uint32_t>(slice & 7) * slen;
    s.dsp().trigger_raw(slot, static_cast<float>(clampi(vel, 24, 127)) / 127.0f,
                        0.90f, 0.0f, 4, 2, 1.0f, sf, ef);
    s.set_pad_flash(pad, 1.0f);
}

} // namespace

void PlaygroundWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.state.chop_count = 8;
    ctx.studio.set_recording(false);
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
    if (s.shift_held()) return;

    if (s.console_mode() == ConsoleMode::Mute) {
        if (pad < kNumTracks) {
            s.toggle_track_mute(pad);
        }
        return;
    }

    if (s.console_mode() == ConsoleMode::Song) {
        if (pad < kNumSequences) {
            s.set_song_slot_seq(s.song_cursor(), static_cast<uint8_t>(pad));
            char msg[36];
            snprintf(msg, sizeof(msg), "Song Slot %d -> Seq %c", s.song_cursor() + 1, 'A' + pad);
            s.show_toast(msg, 1.1f);
            s.set_song_cursor((s.song_cursor() + 1) % s.song_len());
            s.set_pad_flash(pad, 1.0f);
            s.dsp().trigger_click(true, 0.24f);
        }
        return;
    }

    if (s.console_mode() == ConsoleMode::SampleSelect) {
        int slot = s.physical_to_kit_slot(pad);
        s.set_selected_pad(slot);
        s.trigger_kit_pad(pad, velocity, false);
        char msg[36];
        snprintf(msg, sizeof(msg), "Target Pad %d (%s)", slot + 1, s.pad_param(slot).name);
        s.show_toast(msg, 1.1f);
        return;
    }

    if (s.console_mode() == ConsoleMode::SixteenLevels) {
        int slot = s.selected_pad();
        float semi = static_cast<float>(kScale16Semis[pad]);
        float vf = static_cast<float>(clampi(velocity, 24, 127)) / 127.0f;
        bool use_bass_d = (slot == 4 && s.samples().is_loaded(17));
        int src_slot = use_bass_d ? 17 : slot;
        uint32_t sf = use_bass_d ? 0u : s.pad_param(slot).start_frame;
        uint32_t ef = use_bass_d ? 0u : s.pad_param(slot).end_frame;
        s.dsp().trigger_raw(src_slot, vf, s.pad_param(slot).level, 0.0f, 3,
                            s.pad_param(slot).track_idx == 1 ? 2u : 1u,
                            semitones_to_rate(semi), sf, ef);
        s.set_pad_flash(pad, 1.0f);
        ctx.state.last_lab_pad = pad;
        return;
    }

    if (s.console_mode() == ConsoleMode::Chop) {
        if (pad < 8) {
            ctx.state.active_chop = pad;
            play_chop_pad_pg(s, pad, velocity, pad);
        } else {
            s.trigger_kit_pad(pad - 8, velocity, true);
        }
        return;
    }

    int slot = s.physical_to_kit_slot(pad);
    if (s.console_mode() == ConsoleMode::Sample) {
        s.set_selected_pad(slot);
    }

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
        if (s.console_mode() == ConsoleMode::Sample) {
            s.toggle_sample_page();
            return;
        }
        if (s.console_mode() == ConsoleMode::KnobFx) {
            s.reset_master_fx_neutral();
            s.sync_knob_targets();
            s.show_toast("Master FX Reset", 1.1f);
            return;
        }
        if (s.console_mode() == ConsoleMode::SampleSelect) {
            if (!s.sd_browser().go_parent()) s.show_toast("At SD card root", 1.0f);
            return;
        }
        if (s.console_mode() == ConsoleMode::Song) {
            s.cycle_song_len();
            char msg[32];
            snprintf(msg, sizeof(msg), "Song Chain: %d slots", s.song_len());
            s.show_toast(msg, 1.2f);
            return;
        }
        const char* msg = load_playground_preset(s, ctx.state.preset_idx);
        ctx.state.preset_idx = (ctx.state.preset_idx + 1) % 4;
        s.sync_knob_targets();
        if (ctx.state.preset_idx != 0 && !s.is_playing()) {
            s.set_playing(true, false);
        }
        s.show_toast(msg, 1.5f);
    } else if (btn == Button::B3) {
        if (s.console_mode() == ConsoleMode::SampleSelect) {
            char wav_path[512] = {};
            if (s.sd_browser().enter_selected(wav_path, sizeof(wav_path)) && wav_path[0]) {
                s.load_sd_wav_to_pad(s.selected_pad(), wav_path);
            }
            return;
        }
        if (s.console_mode() == ConsoleMode::Song) {
            bool nxt = !s.song_mode_active();
            s.set_song_mode_active(nxt);
            if (nxt) {
                s.set_active_seq(s.song_slot(0));
                s.set_playing(true, false);
                s.show_toast("Song Chain Playing!", 1.3f);
            } else {
                s.set_playing(false);
                s.show_toast("Song Chain Stopped", 1.1f);
            }
            return;
        }
        s.run_groove_check();
    } else if (btn == Button::Play) {
        if (s.is_playing()) {
            s.set_playing(false);
            s.set_song_mode_active(false);
        } else {
            s.set_recording(false);
            s.set_playing(true, false);
        }
    } else if (btn == Button::Stop) {
        s.set_playing(false);
        s.set_recording(false);
        s.set_song_mode_active(false);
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
        if (s.console_mode() == ConsoleMode::Seq) {
            // Tap SEQ again to cycle Sequences A -> B -> C -> D!
            int next_sq = (s.active_seq_idx() + 1) % kNumSequences;
            s.set_active_seq(next_sq);
            char msg[32];
            snprintf(msg, sizeof(msg), "Sequence %c active", 'A' + next_sq);
            s.show_toast(msg, 1.2f);
        } else {
            s.set_console_mode(ConsoleMode::Seq);
        }
    } else if (btn == Button::Sample) {
        s.set_console_mode(s.console_mode() == ConsoleMode::Sample ? ConsoleMode::Seq : ConsoleMode::Sample);
    } else if (btn == Button::Mute) {
        s.set_console_mode(s.console_mode() == ConsoleMode::Mute ? ConsoleMode::Seq : ConsoleMode::Mute);
    } else if (btn == Button::KnobFx) {
        s.set_console_mode(s.console_mode() == ConsoleMode::KnobFx ? ConsoleMode::Seq : ConsoleMode::KnobFx);
    } else if (btn == Button::SixteenLevels) {
        s.set_console_mode(s.console_mode() == ConsoleMode::SixteenLevels ? ConsoleMode::Seq : ConsoleMode::SixteenLevels);
        if (s.console_mode() == ConsoleMode::SixteenLevels) {
            s.show_toast("16 Levels: D Minor Scale (Wheel = Pad)", 1.3f);
        }
    } else if (btn == Button::Chop) {
        s.set_console_mode(s.console_mode() == ConsoleMode::Chop ? ConsoleMode::Seq : ConsoleMode::Chop);
    } else if (btn == Button::SampleSelect) {
        if (s.console_mode() == ConsoleMode::SampleSelect) {
            s.set_console_mode(ConsoleMode::Seq);
        } else {
            if (s.sd_browser().count() == 0 && s.sd_browser().root_dir()[0]) {
                s.sd_browser().open_dir(s.sd_browser().root_dir());
            }
            s.set_console_mode(ConsoleMode::SampleSelect);
        }
    } else if (btn == Button::NoteRepeat) {
        bool nxt = !s.note_repeat_on();
        s.set_note_repeat(nxt);
        s.show_toast(nxt ? "NOTE REPEAT ON (-/+ changes rate)" : "NOTE REPEAT OFF", 1.3f);
    } else if (btn == Button::WheelPush) {
        if (s.console_mode() == ConsoleMode::Sample) {
            s.toggle_sample_page();
        } else if (s.console_mode() == ConsoleMode::SampleSelect) {
            char wav_path[512] = {};
            if (s.sd_browser().enter_selected(wav_path, sizeof(wav_path)) && wav_path[0]) {
                s.load_sd_wav_to_pad(s.selected_pad(), wav_path);
            }
        } else if (s.console_mode() == ConsoleMode::Song) {
            bool nxt = !s.song_mode_active();
            s.set_song_mode_active(nxt);
            if (nxt) { s.set_active_seq(s.song_slot(0)); s.set_playing(true, false); }
            else { s.set_playing(false); }
        }
    } else if (btn == Button::TapTempo) {
        s.handle_tap_tempo();
    } else if (btn == Button::Minus || btn == Button::Plus) {
        if (s.note_repeat_on()) s.cycle_note_repeat_div(btn == Button::Plus ? 1 : -1);
        else s.step_edit_cursor(btn == Button::Plus ? 1 : -1);
    } else if (btn == Button::Erase) {
        int st = s.edit_cursor_active() ? s.edit_step() : s.current_step_seq();
        s.erase_step_at(st);
        char msg[36];
        snprintf(msg, sizeof(msg), "Erased Step %d (SHIFT- Undo)", st + 1);
        s.show_toast(msg, 1.1f);
    } else if (btn == Button::PadBank) {
        s.show_toast("Pad Bank A (16 pads active)", 1.1f);
    }
}

void PlaygroundWidget::on_param_changed(WidgetContext& ctx, KnobParam param, float norm) {
    (void)ctx; (void)param; (void)norm;
}

void PlaygroundWidget::on_encoder(WidgetContext& ctx, int delta) {
    Studio& s = ctx.studio;
    int dir = (delta > 0) ? 1 : -1;
    if (s.console_mode() == ConsoleMode::TimeCorrect) {
        s.set_swing_pct(clampf(s.swing_pct() + static_cast<float>(dir), 50.0f, 68.0f));
        s.sync_knob_targets();
    } else if (s.console_mode() == ConsoleMode::Sample || s.console_mode() == ConsoleMode::SixteenLevels) {
        s.set_selected_pad((s.selected_pad() + dir + kNumPads) % kNumPads);
    } else if (s.console_mode() == ConsoleMode::Mute) {
        int next_sq = (s.active_seq_idx() + dir + kNumSequences) % kNumSequences;
        s.set_active_seq(next_sq);
        char msg[32];
        snprintf(msg, sizeof(msg), "Sequence %c active", 'A' + next_sq);
        s.show_toast(msg, 1.1f);
    } else if (s.console_mode() == ConsoleMode::SampleSelect) {
        s.sd_browser().move_cursor(dir);
        s.dsp().trigger_click(false, 0.14f);
    } else if (s.console_mode() == ConsoleMode::Song) {
        s.set_song_cursor((s.song_cursor() + dir + s.song_len()) % s.song_len());
        s.dsp().trigger_click(false, 0.14f);
    } else {
        s.set_bpm(clampf(s.bpm() + static_cast<float>(delta), 60.0f, 190.0f));
    }
}

void PlaygroundWidget::on_tick(WidgetContext& ctx, float dt) {
    (void)ctx; (void)dt;
}

void PlaygroundWidget::render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const {
    const Studio& s = ctx.studio;

    if (s.console_mode() == ConsoleMode::SampleSelect) {
        int y0 = body.y + 3;
        int h = body.h - 6;
        c.fill(8, y0, 304, h, p.card);
        c.rect(8, y0, 304, h, p.border);
        char hdr[48];
        snprintf(hdr, sizeof(hdr), "SD WAV -> Pad %d (%s)", s.selected_pad() + 1, s.pad_param(s.selected_pad()).name);
        c.text(kFont11B, 14, y0 + 4, hdr, p.sky, 224);
        c.pill(kFont10, 232, y0 + 3, 74, 15, p.green, p.green, "READ-ONLY", p.accent_ink);

        const SdBrowser& br = s.sd_browser();
        const char* rel = br.current_dir();
        size_t rlen = strlen(br.root_dir());
        if (rlen > 1 && strncmp(rel, br.root_dir(), rlen) == 0) {
            rel += rlen;
            if (!rel[0]) rel = "/";
        }
        c.text(kFont10, 14, y0 + 21, rel, p.ink_dim, 304);

        int cnt = br.count();
        int cur = br.cursor();
        int top = (cur >= 5) ? (cur - 4) : 0;
        if (cnt == 0) {
            c.text_center(kFont10, 160, y0 + 82, "No WAV files or folders here (B2: Up Dir)", p.ink_dim);
        } else {
            for (int row = 0; row < 5 && (top + row) < cnt; ++row) {
                int idx = top + row;
                const SdBrowserEntry& e = br.entry(idx);
                int ry = y0 + 37 + row * 24;
                bool sel = (idx == cur);
                c.fill(12, ry, 296, 21, sel ? p.card_hi : p.inset);
                c.rect(12, ry, 296, 21, sel ? p.accent : p.border);
                char lb[58];
                if (e.is_dir) snprintf(lb, sizeof(lb), "[DIR] %s/", e.name);
                else snprintf(lb, sizeof(lb), "%s", e.name);
                c.text(sel ? kFont11B : kFont10, 18, ry + 4, lb, e.is_dir ? p.amber : p.ink, 300);
            }
        }
        c.fill(12, y0 + h - 22, 296, 18, p.inset);
        c.rect(12, y0 + h - 22, 296, 18, p.border);
        c.text(kFont10, 18, y0 + h - 18, br.selected_info()[0] ? br.selected_info() : "Tap any Pad to change load target", p.sky, 302);
        return;
    }

    if (s.console_mode() == ConsoleMode::Song) {
        int y0 = body.y + 3;
        int h = body.h - 6;
        c.fill(8, y0, 304, h, p.card);
        c.rect(8, y0, 304, h, p.border);
        c.text(kFont11B, 14, y0 + 5, "Song Mode Chain (SHIFT+P12)", p.ink);
        c.pill(kFont10, 234, y0 + 4, 72, 15,
               s.song_mode_active() ? p.green : p.inset,
               s.song_mode_active() ? p.green : p.amber,
               s.song_mode_active() ? "PLAYING" : "EDIT",
               s.song_mode_active() ? p.accent_ink : p.amber);

        const uint32_t seq_cols[4] = {p.accent, p.sky, p.green, p.amber};
        int slen = s.song_len();
        for (int i = 0; i < slen; ++i) {
            int col = i % 4;
            int row = i / 4;
            int x = 14 + col * 74;
            int y = y0 + 30 + row * 56;
            uint8_t sq = s.song_slot(i) & 3u;
            bool is_play = s.song_mode_active() && s.is_playing() && (i == s.song_play_idx());
            bool is_cur = (i == s.song_cursor());
            uint32_t scol = seq_cols[sq];
            c.fill(x, y, 68, 48, is_play ? scol : (is_cur ? p.card_hi : p.inset));
            c.rect(x, y, 68, 48, is_cur ? p.ink : scol);
            if (is_cur) c.rect(x + 1, y + 1, 66, 46, scol);
            char num[10];
            snprintf(num, sizeof(num), "Bar %d", i + 1);
            c.text_center(kFont10, x + 34, y + 5, num, is_play ? p.accent_ink : p.ink_dim);
            char sq_s[10];
            snprintf(sq_s, sizeof(sq_s), "Seq %c", 'A' + sq);
            c.text_center(kFont13, x + 34, y + 21, sq_s, is_play ? p.accent_ink : scol);
        }
        c.text(kFont10, 14, y0 + h - 18, "Pads 1-4: Set Seq A-D | Wheel: Slot | B2: 2/4/8", p.ink_dim);
        return;
    }

    if (s.console_mode() == ConsoleMode::KnobFx) {
        int y0 = body.y + 4;
        int h = body.h - 8;
        c.fill(8, y0, 304, h, p.card);
        c.rect(8, y0, 304, h, p.border);
        float lpf = s.dsp().master_lpf_norm();
        float reso = s.dsp().master_reso_norm();
        float fc_hz = 80.0f * powf(245.0f, clampf(lpf, 0.0f, 1.0f));
        char hdr[48];
        if (fc_hz >= 1000.0f) snprintf(hdr, sizeof(hdr), "KNOB FX  Cutoff %.1fkHz  Echo %d%%", fc_hz / 1000.0f,
                                       static_cast<int>((s.master_dly() / 0.85f) * 100.0f + 0.5f));
        else snprintf(hdr, sizeof(hdr), "KNOB FX  Cutoff %dHz  Echo %d%%", static_cast<int>(fc_hz + 0.5f),
                      static_cast<int>((s.master_dly() / 0.85f) * 100.0f + 0.5f));
        c.text(kFont11B, 14, y0 + 5, hdr, p.accent);

        int px = 14, py = y0 + 24, pw = 292, ph = h - 42;
        c.fill(px, py, pw, ph, p.inset);
        c.rect(px, py, pw, ph, p.border);
        int base_y = py + ph - 4;
        int unity_y = py + (ph * 42) / 100;
        c.fill(px + 1, unity_y, pw - 2, 1, p.border);

        float eff_r = reso * clampf((0.99f - lpf) * 10.0f, 0.0f, 1.0f);
        float q_val = 1.0f / clampf(1.85f - eff_r * 1.55f, 0.22f, 2.0f);
        int prev_x = px + 2, prev_y = unity_y;
        for (int i = 0; i < pw - 4; i += 2) {
            float xn = static_cast<float>(i) / static_cast<float>(pw - 4);
            float f = 30.0f * powf(20000.0f / 30.0f, xn);
            float w = f / fc_hz;
            float w2 = w * w;
            float denom = sqrtf((1.0f - w2) * (1.0f - w2) + (w / q_val) * (w / q_val));
            float db = 20.0f * log10f(1.0f / (denom > 0.08f ? denom : 0.08f));
            int cy = clampi(unity_y - static_cast<int>(db * (static_cast<float>(ph - 10) / 42.0f)), py + 3, base_y);
            int cx = px + 2 + i;
            if (base_y > cy) c.fill_alpha(cx, cy, 2, base_y - cy, p.sky, 64);
            if (i > 0) c.draw_line(prev_x, prev_y, cx, cy, p.accent, 2);
            prev_x = cx; prev_y = cy;
        }
        c.text(kFont10, 14, y0 + h - 15, "K1 Cutoff | K2 Reso | K3 Echo  (B2: Reset FX)", p.ink_dim);
        return;
    }

    if (s.console_mode() == ConsoleMode::SixteenLevels) {
        int y0 = body.y + 4;
        c.fill(8, y0, 304, body.h - 8, p.card);
        c.rect(8, y0, 304, body.h - 8, p.border);
        char hdr[48];
        snprintf(hdr, sizeof(hdr), "16 LEVELS: %s (D Minor Scale)", s.pad_param(s.selected_pad()).name);
        c.text(kFont11B, 14, y0 + 5, hdr, p.sky);
        c.text(kFont10, 14, y0 + 21, "Red = Root (D)  |  Wheel switches source pad", p.ink_dim);

        int gy = y0 + 38;
        for (int r = 0; r < 4; ++r) {
            for (int col_i = 0; col_i < 4; ++col_i) {
                int pad_i = (3 - r) * 4 + col_i;
                int x = 16 + col_i * 73;
                int y = gy + r * 28;
                bool is_root = (pad_i == 0 || pad_i == 7 || pad_i == 14);
                bool fl = (s.pad_flash(pad_i) > 0.1f) || (pad_i == ctx.state.last_lab_pad);
                uint32_t col = is_root ? p.accent : p.sky;
                c.fill(x, y, 67, 23, fl ? col : p.inset);
                c.rect(x, y, 67, 23, col);
                char lb[14];
                snprintf(lb, sizeof(lb), "P%d %+dst", pad_i + 1, kScale16Semis[pad_i]);
                c.text_center(kFont10, x + 33, y + 5, lb, fl ? p.accent_ink : p.ink);
            }
        }
        return;
    }

    if (s.console_mode() == ConsoleMode::Chop) {
        int y0 = body.y + 4;
        int act = clampi(ctx.state.active_chop, 0, 7);
        c.fill(8, y0, 304, body.h - 8, p.card);
        c.rect(8, y0, 304, body.h - 8, p.border);
        char hdr[48];
        snprintf(hdr, sizeof(hdr), "CHOP MODE: Soul Loop (8 Slices) - Chop %d", act + 1);
        c.text(kFont11B, 14, y0 + 5, hdr, p.accent);

        int wx = 14, wy = y0 + 24, ww = 292, wh = 82;
        c.fill(wx, wy, ww, wh, p.inset);
        c.rect(wx, wy, ww, wh, p.border);
        int sw = ww / 8;
        c.fill_alpha(wx + act * sw, wy + 1, sw, wh - 2, p.accent, 65);
        int mid_y = wy + wh / 2;
        c.fill(wx + 1, mid_y, ww - 2, 1, p.border);
        if (s.samples().is_loaded(16) && s.samples().slot(16).peaks.valid) {
            const WaveformPeaks& pk = s.samples().slot(16).peaks;
            for (int px = 0; px < ww - 4; ++px) {
                int bin = clampi((px * kPeakBins) / (ww - 4), 0, kPeakBins - 1);
                int hi = (pk.max_val[bin] * 34) / 127;
                int lo = (pk.min_val[bin] * 34) / 127;
                int sl_i = clampi((px * 8) / (ww - 4), 0, 7);
                c.fill(wx + 2 + px, mid_y - hi, 1, (hi - lo) + 1, sl_i == act ? p.accent : p.sky);
            }
        }
        for (int i = 0; i < 8; ++i) {
            if (i > 0) c.fill(wx + i * sw, wy + 1, 1, wh - 2, p.amber);
            char sn[4];
            snprintf(sn, sizeof(sn), "%d", i + 1);
            c.text(kFont10, wx + i * sw + 3, wy + 2, sn, i == act ? p.ink : p.amber);
        }
        c.text(kFont10, 14, y0 + body.h - 24, "Pads 1-8 play Chops 1-8  |  Pads 9-16 play Kit", p.ink_dim);
        return;
    }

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
        snprintf(hdr, sizeof(hdr), "Sample: Pad %d %s (Pg %d/2)", sp + 1, pm.name, s.sample_page() + 1);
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
        c.text(kFont10, 12, wy + wh + 4, "B2: Page  |  Wheel: Pad  |  SHIFT+P11: 1.4 Flatten FX", p.ink_dim);
        return;
    }

    if (s.console_mode() == ConsoleMode::Mute) {
        char hdr[40];
        snprintf(hdr, sizeof(hdr), "Track Mute - Seq %c (Pads 1 to 4)", 'A' + s.active_seq_idx());
        c.text(kFont11B, 10, body.y + 4, hdr, p.ink);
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

    // Default Playground Mode: 4-Track Sequencer + Seq A/B/C/D pill!
    const SequenceData& seq = s.active_seq();
    const int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
    int cur_st = s.is_playing() ? s.current_step_seq() : -1;
    int focus_st = s.edit_cursor_active() ? s.edit_step() : (cur_st >= 0 ? cur_st : s.edit_step());
    int page_off = (focus_st >= 32) ? 32 : 0;

    static const char* kTrackNames[4] = {"Drums", "Chords", "Bass", "Perc"};
    const uint32_t tr_cols[4] = {p.accent, p.sky, p.green, p.amber};

    int y0 = body.y + 2;
    char shdr[20];
    snprintf(shdr, sizeof(shdr), "S%c:%d", 'A' + s.active_seq_idx(), focus_st + 1);
    c.text(kFont10, 6, y0 + 2, shdr, s.edit_cursor_active() ? p.amber : p.sky);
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
        c.text(kFont10, 8, py, "SEQ A-D | SONG:SH+P12 | SD WAV | NR | B2:Preset", p.ink_dim);
    }
}

void PlaygroundWidget::get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3);
    const Studio& s = ctx.studio;
    float breath = 0.68f + 0.32f * sinf(s.time_sec() * 3.6f);

    if (s.console_mode() == ConsoleMode::Song) {
        static const Rgb kSeqRgb[4] = {{118, 42, 26}, {32, 82, 122}, {28, 102, 66}, {118, 80, 18}};
        for (int i = 0; i < 4; ++i) {
            float fl = s.pad_flash(i);
            out_rgb[i][0] = static_cast<uint8_t>(clampi(static_cast<int>(kSeqRgb[i].r * 0.8f + fl * 70), 0, 127));
            out_rgb[i][1] = static_cast<uint8_t>(clampi(static_cast<int>(kSeqRgb[i].g * 0.8f + fl * 70), 0, 127));
            out_rgb[i][2] = static_cast<uint8_t>(clampi(static_cast<int>(kSeqRgb[i].b * 0.8f + fl * 70), 0, 127));
        }
        return;
    }

    if (s.console_mode() == ConsoleMode::Mute) {
        // Strictly 4 track mute pads (fixes P2 #21 ghost Pad 5!)
        for (int t = 0; t < kNumTracks; ++t) {
            if (s.track_muted(t)) { out_rgb[t][0] = 85; out_rgb[t][1] = 12; out_rgb[t][2] = 12; }
            else { out_rgb[t][0] = 18; out_rgb[t][1] = 95; out_rgb[t][2] = 48; }
        }
        return;
    }

    if (s.console_mode() == ConsoleMode::SixteenLevels) {
        for (int p = 0; p < kNumPads; ++p) {
            bool is_root = (p == 0 || p == 7 || p == 14);
            Rgb base = is_root ? Rgb{122, 42, 26} : Rgb{30, 80, 122};
            float fl = s.pad_flash(p);
            out_rgb[p][0] = static_cast<uint8_t>(clampi(static_cast<int>(base.r * 0.72f + fl * 90), 0, 127));
            out_rgb[p][1] = static_cast<uint8_t>(clampi(static_cast<int>(base.g * 0.72f + fl * 90), 0, 127));
            out_rgb[p][2] = static_cast<uint8_t>(clampi(static_cast<int>(base.b * 0.72f + fl * 90), 0, 127));
        }
        return;
    }

    if (s.console_mode() == ConsoleMode::Chop) {
        for (int p = 0; p < 8; ++p) {
            bool act = (p == ctx.state.active_chop);
            out_rgb[p][0] = act ? 124 : 30;
            out_rgb[p][1] = act ? 52 : 78;
            out_rgb[p][2] = act ? 24 : 118;
        }
        for (int p = 8; p < 16; ++p) {
            out_rgb[p][0] = 36; out_rgb[p][1] = 32; out_rgb[p][2] = 28;
        }
        return;
    }

    static const Rgb kRoleCol[4] = {
        {118, 42, 26}, {115, 76, 20}, {34, 96, 66}, {36, 78, 118},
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
            float sc = ((s.console_mode() == ConsoleMode::Sample || s.console_mode() == ConsoleMode::SampleSelect) &&
                        slot == s.selected_pad()) ? breath : 0.72f;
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
    out_btn[static_cast<int>(Button::KnobFx)] = (s.console_mode() == ConsoleMode::KnobFx) ? 255 : 55;
    out_btn[static_cast<int>(Button::SixteenLevels)] = (s.console_mode() == ConsoleMode::SixteenLevels) ? 255 : 55;
    out_btn[static_cast<int>(Button::Chop)] = (s.console_mode() == ConsoleMode::Chop) ? 255 : 55;
    out_btn[static_cast<int>(Button::SampleSelect)] = (s.console_mode() == ConsoleMode::SampleSelect) ? 255 : 55;
    out_btn[static_cast<int>(Button::NoteRepeat)] = s.note_repeat_on() ? 255 : 55;
    out_btn[static_cast<int>(Button::TapTempo)] = 50;
}

} // namespace mm
