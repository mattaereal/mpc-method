// SPDX-License-Identifier: MIT
// PadLab widget supporting 5 tactile pad modes:
//   - MeetSounds    (1.1): 4 glowing kit pads + live waveform & role card
//   - LiveRecBridge (1.7): 2-bar live SEQ REC + Quantize Snap + Step Cursor ERASE
//   - ScalePads     (3.1): D Minor Pentatonic 8 pads + 2-octave mini piano keyboard
//   - ChordBuilder  (3.2): Stack 1 Note -> Triad -> 7th -> Dm9 Rhodes on mini keyboard
//   - ChopFlip      (4.2): 4 or 8 slices of 1977 Fender Rhodes Soul Loop over Boom-Bap drums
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

// D Minor Pentatonic frequencies (D3, F3, G3, A3, C4, D4, F4, G4) & semitone offsets from C3 (0..23)
constexpr float kDMinFreqs[8] = {
    146.83f, 174.61f, 196.00f, 220.00f, 261.63f, 293.66f, 349.23f, 392.00f
};
constexpr int kDMinSemis[8] = {2, 5, 7, 9, 12, 14, 17, 19}; // From C3 = 0

// Helper: draw crisp 2-octave mini piano keyboard (C3..B4 = 14 white keys) with highlighted semitones!
void draw_mini_keyboard(Canvas& c, const Palette& p, int x, int y, int w, int h,
                        uint32_t scale_mask, uint32_t active_mask, uint32_t root_mask) {
    c.fill(x, y, w, h, p.inset);
    c.rect(x, y, w, h, p.border);

    // Semitone -> white key index (0..13) or -1 if black
    static const int kWhiteSemis[14] = {0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23};
    int kw = (w - 4) / 14;
    int kx0 = x + (w - kw * 14) / 2;

    for (int i = 0; i < 14; ++i) {
        int semi = kWhiteSemis[i];
        int kx = kx0 + i * kw;
        bool act = (active_mask & (1u << semi)) != 0;
        bool is_root = (root_mask & (1u << semi)) != 0;
        bool in_sc = (scale_mask & (1u << semi)) != 0;

        uint32_t bg = act ? (is_root ? p.accent : p.sky)
                    : (in_sc ? p.card_hi : p.card);
        c.fill(kx + 1, y + 2, kw - 2, h - 4, bg);
        c.rect(kx + 1, y + 2, kw - 2, h - 4, act ? p.ink : p.border);
        if (in_sc) {
            c.fill_circle(kx + kw / 2, y + h - 10, 3,
                          act ? p.accent_ink : (is_root ? p.accent : p.sky));
        }
    }

    // Black keys cleanly overlaid on top 58% of white keys
    static const struct { int after_w; int semi; } kBlacks[10] = {
        {0, 1}, {1, 3}, {3, 6}, {4, 8}, {5, 10},
        {7, 13}, {8, 15}, {10, 18}, {11, 20}, {12, 22}
    };
    int bw = (kw * 6) / 10;
    if (bw < 6) bw = 6;
    int bh = (h * 58) / 100;
    for (const auto& bk : kBlacks) {
        int bx = kx0 + (bk.after_w + 1) * kw - bw / 2;
        bool act = (active_mask & (1u << bk.semi)) != 0;
        c.fill(bx, y + 2, bw, bh, act ? p.amber : p.bg);
        c.rect(bx, y + 2, bw, bh, p.border);
    }
}

void trigger_chop_slice(Studio& s, int slice_idx, int total_slices, uint8_t vel, int flash_pad) {
    int slot = 16; // Real 2-bar 1977 Fender Rhodes Soul Loop (bed_soul_90.wav)
    if (!s.samples().is_loaded(slot)) {
        // Fallback to Rhodes chord slots 12..15
        s.trigger_slot_direct(12 + (slice_idx & 3), vel, flash_pad);
        return;
    }
    const SampleBuffer& sb = s.samples().slot(slot);
    uint32_t slice_len = sb.frames / static_cast<uint32_t>(total_slices);
    uint32_t sf = static_cast<uint32_t>(slice_idx) * slice_len;
    uint32_t ef = (slice_idx + 1 == total_slices) ? sb.frames : (sf + slice_len);
    // Snap slice start to nearest zero crossing for zero-click flipping!
    sf = s.samples().find_zero_crossing(slot, sf, 64);
    if (sf >= ef) sf = static_cast<uint32_t>(slice_idx) * slice_len;
    s.dsp().trigger_raw(slot, static_cast<float>(clampi(vel, 24, 127)) / 127.0f,
                        0.92f, 0.0f, 4, 2, 1.0f, sf, ef);
    if (flash_pad >= 0 && flash_pad < kNumPads) s.set_pad_flash(flash_pad, 1.0f);
}

int popcount16(uint16_t m) {
    int c = 0;
    while (m) { c += (m & 1); m >>= 1; }
    return c;
}

void check_dynamics_goal(WidgetContext& ctx) {
    if (ctx.state.goal_met) return;
    int skills = 0;
    if (ctx.state.dyn_soft_hit && ctx.state.dyn_loud_hit) skills++;
    if (ctx.state.dyn_choked_hat) skills++;
    if (ctx.state.dyn_used_repeat) skills++;
    if (skills >= 2) {
        ctx.state.goal_met = true;
        ctx.studio.mark_current_lesson_completed();
        ctx.studio.show_toast("Pro groove dynamics unlocked! Press B3 >", 1.8f);
    }
}

} // namespace

void PadLabWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.state.last_lab_pad = 0;
    ctx.state.chop_count = 4;
    ctx.state.param_start_val = ctx.studio.get_param_norm(KnobParam::Quantize);
    ctx.state.param_min_seen = ctx.state.param_start_val;
    ctx.state.param_max_seen = ctx.state.param_start_val;

    const PadLabSub sub = ctx.lesson.pad_lab_sub;
    ctx.studio.set_playing(false);
    ctx.studio.set_recording(false);

    if (sub == PadLabSub::LiveRecBridge) {
        if (!ctx.lesson.carry_pattern) {
            ctx.studio.clear_active_sequence();
            ctx.studio.set_swing_pct(50.0f);
        }
        ctx.studio.set_quant_strength(QuantizeStrength::Half50);
    } else if (sub == PadLabSub::ScalePads) {
        ctx.studio.clear_active_sequence();
        ctx.studio.apply_ascii_lane(0, "x.......x.x.....");
        ctx.studio.apply_ascii_lane(1, "....x.......x...");
        ctx.studio.apply_ascii_lane(2, "x.o.x.o.x.o.x.o.");
        ctx.studio.set_synth_env(8.0f, 520.0f);
    } else if (sub == PadLabSub::ChordBuilder) {
        ctx.studio.set_synth_env(10.0f, 820.0f);
    } else if (sub == PadLabSub::ChopFlip) {
        ctx.studio.clear_active_sequence();
        ctx.studio.apply_ascii_lane(0, "x.......x.x.....");
        ctx.studio.apply_ascii_lane(1, "....x.......x...");
        ctx.studio.apply_ascii_lane(2, "x.o.x.o.x.o.x.o.");
    } else if (sub == PadLabSub::DynamicsRolls) {
        ctx.studio.clear_active_sequence();
        ctx.studio.apply_ascii_lane(0, "x.......x.x.....");
        ctx.studio.apply_ascii_lane(1, "....x.......x...");
        ctx.studio.set_note_repeat(false);
        ctx.state.preview_step = -1;
    }
}

void PadLabWidget::on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= kNumPads) return;
    const PadLabSub sub = ctx.lesson.pad_lab_sub;

    if (!pressed) {
        if (sub == PadLabSub::ScalePads || sub == PadLabSub::ChordBuilder) {
            ctx.studio.release_synth_tag(100 + pad);
        }
        return;
    }

    if (sub == PadLabSub::ScalePads) {
        if (pad >= 8) {
            ctx.studio.show_toast("Play Pads 1-8 (D Minor Pentatonic)", 1.2f);
            return;
        }
        ctx.state.last_lab_pad = pad;
        ctx.state.tapped_mask |= static_cast<uint16_t>(1u << pad);
        ctx.studio.set_pad_flash(pad, 1.0f);
        float vf = static_cast<float>(clampi(velocity, 24, 127)) / 127.0f;
        int src = ctx.state.sound_source_idx % 3;
        if (src == 2 && ctx.studio.samples().is_loaded(17)) {
            float semi = static_cast<float>(kDMinSemis[pad] - 2);
            ctx.studio.dsp().trigger_raw(17, vf, 0.92f, 0.0f, 3, 1, semitones_to_rate(semi), 0, 0);
        } else {
            SynthWave w = (src == 1) ? SynthWave::Saw : SynthWave::Sine;
            ctx.studio.dsp().trigger_synth(kDMinFreqs[pad], w, vf, 0.65f, 0.0f, -1, 100 + pad,
                                           8.0f, 520.0f, 0.45f, 110.0f, 0.85f, 0.14f, true);
            // Layer subtle harmonic overtone for warm keys feel on voice 0
            if (src == 0) {
                ctx.studio.dsp().trigger_synth(kDMinFreqs[pad] * 2.0f, SynthWave::Sine, vf * 0.45f, 0.25f, 0.0f,
                                               -1, 100 + pad, 6.0f, 240.0f, 0.0f, 60.0f, 0.85f, 0.10f, false);
            }
        }
        if (!ctx.state.goal_met && popcount16(ctx.state.tapped_mask) >= ctx.lesson.goal.min_hits) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
            ctx.studio.show_toast("Scale melody unlocked! Press B3: Next >", 1.8f);
        }
        return;
    }

    if (sub == PadLabSub::ChordBuilder) {
        if (pad >= 4) {
            ctx.studio.show_toast("Tap Pads 1 to 4 to stack chord notes!", 1.2f);
            return;
        }
        ctx.state.preview_playing = false;
        ctx.state.last_lab_pad = pad;
        ctx.state.tapped_mask |= static_cast<uint16_t>(1u << pad);
        ctx.studio.set_pad_flash(pad, 1.0f);
        float vf = static_cast<float>(clampi(velocity, 30, 127)) / 127.0f;

        if (pad == 3 && ctx.studio.samples().is_loaded(12)) {
            ctx.studio.trigger_slot_direct(12, velocity, 3); // Real 1977 Fender Rhodes Dm9!
        } else {
            // Stack D3 -> D3+F3+A3 -> D3+F3+A3+C4
            static const float kNotes[4] = {146.83f, 174.61f, 220.00f, 261.63f};
            int ncnt = (pad == 0) ? 1 : (pad == 1 ? 3 : 4);
            for (int i = 0; i < ncnt; ++i) {
                float pan = (ncnt == 1) ? 0.0f : (-0.25f + 0.16f * i);
                ctx.studio.dsp().trigger_synth(kNotes[i], SynthWave::Saw, vf, 0.34f, pan, -1, 100 + pad,
                                               10.0f, 820.0f, 0.50f, 120.0f, 0.56f, 0.14f, true);
            }
        }
        if (!ctx.state.goal_met &&
            (ctx.state.tapped_mask & ctx.lesson.goal.target_mask) == ctx.lesson.goal.target_mask) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
            ctx.studio.show_toast("You built a full Dm9 chord! Press B3 >", 1.8f);
        }
        return;
    }

    if (sub == PadLabSub::ChopFlip) {
        int max_p = ctx.state.chop_count;
        if (pad >= max_p) {
            ctx.studio.show_toast(max_p == 4 ? "Tap Pads 1-4 (Wheel switches 4/8 chops)"
                                             : "Tap Pads 1-8 to flip the Soul Loop!", 1.2f);
            return;
        }
        ctx.state.preview_playing = false;
        ctx.state.active_chop = pad;
        ctx.state.tapped_mask |= static_cast<uint16_t>(1u << pad);
        trigger_chop_slice(ctx.studio, pad, ctx.state.chop_count, velocity, pad);
        if (!ctx.state.goal_met && popcount16(ctx.state.tapped_mask) >= ctx.lesson.goal.min_hits) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
            ctx.studio.show_toast("Clean chop flip! Press B3: Next >", 1.8f);
        }
        return;
    }

    if (sub == PadLabSub::DynamicsRolls) {
        if (pad >= 4) {
            ctx.studio.show_toast("Use Pads 1-4 (Kick, Snare, Cl Hat, Op Hat)", 1.2f);
            return;
        }
        int slot = ctx.lesson.lab_pads[pad];
        ctx.studio.trigger_slot_direct(slot, velocity, pad);
        ctx.state.last_lab_pad = pad;
        ctx.state.last_vel_hit = velocity;
        ctx.state.tapped_mask |= static_cast<uint16_t>(1u << pad);
        if (velocity <= 72) ctx.state.dyn_soft_hit = true;
        if (velocity >= 96) ctx.state.dyn_loud_hit = true;
        if (ctx.state.preview_step == 3 && pad == 2) {
            ctx.state.dyn_choked_hat = true;
            ctx.studio.show_toast("Clean Hat Choke! (P3 silenced P4)", 1.3f);
        }
        ctx.state.preview_step = pad;
        if (ctx.studio.note_repeat_on()) ctx.state.dyn_used_repeat = true;
        check_dynamics_goal(ctx);
        return;
    }

    int count = clampi(ctx.lesson.lab_pad_count, 1, 4);
    if (pad >= count) {
        ctx.studio.show_toast("Use the 4 glowing pads on the bottom row", 1.3f);
        return;
    }

    if (sub == PadLabSub::MeetSounds) {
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

    // LiveRecBridge (1.7): direct guided slots 0..3; ONLY count real post-count-in recorded hits (fixes P1 #11!)
    int slot = ctx.lesson.lab_pads[pad];
    if (ctx.studio.erase_held()) {
        ctx.studio.erase_pad_slot_all(slot);
        return;
    }

    ctx.state.last_lab_pad = pad;
    bool recorded = ctx.studio.trigger_slot_record(slot, velocity, pad, true);
    if (recorded) {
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
    const PadLabSub sub = ctx.lesson.pad_lab_sub;

    if (sub == PadLabSub::MeetSounds || sub == PadLabSub::ChordBuilder) {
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

    if (sub == PadLabSub::ScalePads) {
        if (btn == Button::B2) {
            ctx.state.sound_source_idx = (ctx.state.sound_source_idx + 1) % 3;
            static const char* kVoices[3] = {"Sound: Warm Keys", "Sound: Synth Lead", "Sound: Finger Bass"};
            ctx.studio.show_toast(kVoices[ctx.state.sound_source_idx], 1.2f);
        } else if (btn == Button::Play) {
            ctx.studio.set_playing(!ctx.studio.is_playing(), false);
        } else if (btn == Button::Stop) {
            ctx.studio.set_playing(false);
            ctx.studio.dsp().stop_all_voices();
        }
        return;
    }

    if (sub == PadLabSub::ChopFlip) {
        if (btn == Button::B2) {
            ctx.state.preview_playing = !ctx.state.preview_playing;
            ctx.state.preview_timer = 0.0f;
            ctx.state.preview_step = -1;
            if (ctx.state.preview_playing && !ctx.studio.is_playing()) {
                ctx.studio.set_playing(true, false);
            }
            ctx.studio.show_toast(ctx.state.preview_playing ? "Demo Flip: 1 - 1 - 3 - 2!" : "Your turn to flip!", 1.3f);
        } else if (btn == Button::Play) {
            ctx.studio.set_playing(!ctx.studio.is_playing(), false);
            if (!ctx.studio.is_playing()) ctx.state.preview_playing = false;
        } else if (btn == Button::Stop) {
            ctx.studio.set_playing(false);
            ctx.state.preview_playing = false;
            ctx.studio.dsp().stop_all_voices();
        }
        return;
    }

    if (sub == PadLabSub::DynamicsRolls) {
        if (btn == Button::NoteRepeat) {
            bool nxt = !ctx.studio.note_repeat_on();
            ctx.studio.set_note_repeat(nxt);
            ctx.studio.show_toast(nxt ? "NOTE REPEAT ON! Hold Pad 3 (Wheel=Rate)" : "NOTE REPEAT OFF", 1.4f);
        } else if (btn == Button::B2) {
            if (!ctx.studio.note_repeat_on()) {
                ctx.studio.set_note_repeat(true);
                static const char* kDivs[3] = {"1/8", "1/16", "1/32"};
                char msg[44];
                snprintf(msg, sizeof(msg), "NOTE REPEAT ON: %s (Hold Pad 3!)", kDivs[ctx.studio.note_repeat_div() % 3]);
                ctx.studio.show_toast(msg, 1.5f);
            } else {
                ctx.studio.cycle_note_repeat_div(1);
            }
        } else if (btn == Button::Minus || btn == Button::Plus) {
            ctx.studio.cycle_note_repeat_div(btn == Button::Plus ? 1 : -1);
        } else if (btn == Button::Play) {
            ctx.studio.set_playing(!ctx.studio.is_playing(), false);
        } else if (btn == Button::Stop) {
            ctx.studio.set_playing(false);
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
            ctx.studio.set_edit_step(0, false);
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
        if (ctx.state.live_hits_recorded >= 2) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
        }
    }
}

void PadLabWidget::on_encoder(WidgetContext& ctx, int delta) {
    int dir = (delta > 0) ? 1 : -1;
    const PadLabSub sub = ctx.lesson.pad_lab_sub;
    if (sub == PadLabSub::MeetSounds || sub == PadLabSub::ChordBuilder) {
        int count = clampi(ctx.lesson.lab_pad_count, 1, 4);
        ctx.state.last_lab_pad = (ctx.state.last_lab_pad + dir + count) % count;
        ctx.studio.dsp().trigger_click(false, 0.14f);
    } else if (sub == PadLabSub::ScalePads) {
        ctx.state.sound_source_idx = (ctx.state.sound_source_idx + dir + 3) % 3;
        static const char* kVoices[3] = {"Sound: Warm Keys", "Sound: Synth Lead", "Sound: Finger Bass"};
        ctx.studio.show_toast(kVoices[ctx.state.sound_source_idx], 1.2f);
    } else if (sub == PadLabSub::ChopFlip) {
        ctx.state.chop_count = (ctx.state.chop_count == 4) ? 8 : 4;
        ctx.state.active_chop = clampi(ctx.state.active_chop, 0, ctx.state.chop_count - 1);
        ctx.studio.show_toast(ctx.state.chop_count == 8 ? "8 Chops (Pads 1-8)" : "4 Chops (Pads 1-4)", 1.2f);
    } else if (sub == PadLabSub::DynamicsRolls) {
        ctx.studio.cycle_note_repeat_div(dir);
    } else {
        ctx.studio.step_edit_cursor(dir);
    }
}

void PadLabWidget::on_tick(WidgetContext& ctx, float dt) {
    const PadLabSub sub = ctx.lesson.pad_lab_sub;
    if (sub == PadLabSub::DynamicsRolls) {
        check_dynamics_goal(ctx);
        return;
    }
    if (!ctx.state.preview_playing) return;

    if (sub == PadLabSub::MeetSounds) {
        float step_dur = 60.0f / (ctx.lesson.default_bpm * 2.0f);
        ctx.state.preview_timer += dt;
        int step = static_cast<int>(ctx.state.preview_timer / step_dur);
        if (step >= 8) {
            ctx.state.preview_timer -= step_dur * 8.0f;
            step = 0;
            ctx.state.preview_step = -1;
        }
        if (step != ctx.state.preview_step) {
            ctx.state.preview_step = step;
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
        return;
    }

    if (sub == PadLabSub::ChordBuilder) {
        float bar_dur = 60.0f / ctx.lesson.default_bpm * 2.0f; // 2 beats per chord
        ctx.state.preview_timer += dt;
        int idx = static_cast<int>(ctx.state.preview_timer / bar_dur);
        if (idx >= 4) {
            ctx.state.preview_timer -= bar_dur * 4.0f;
            idx = 0;
            ctx.state.preview_step = -1;
        }
        if (idx != ctx.state.preview_step) {
            ctx.state.preview_step = idx;
            ctx.state.last_lab_pad = idx;
            ctx.studio.trigger_slot_direct(12 + idx, 108, idx);
        }
        return;
    }

    if (sub == PadLabSub::ChopFlip) {
        float beat_dur = 60.0f / ctx.studio.bpm() * 2.0f; // Every 2 beats: classic 1 -> 1 -> 3 -> 2 flip!
        ctx.state.preview_timer += dt;
        int idx = static_cast<int>(ctx.state.preview_timer / beat_dur);
        if (idx >= 4) {
            ctx.state.preview_timer -= beat_dur * 4.0f;
            idx = 0;
            ctx.state.preview_step = -1;
        }
        if (idx != ctx.state.preview_step) {
            ctx.state.preview_step = idx;
            static const int kFlip4[4] = {0, 0, 2, 1};
            int sl = kFlip4[idx];
            if (ctx.state.chop_count == 8) sl = sl * 2;
            ctx.state.active_chop = sl;
            trigger_chop_slice(ctx.studio, sl, ctx.state.chop_count, 108, sl);
        }
    }
}

void PadLabWidget::render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const {
    const Studio& s = ctx.studio;
    const LessonSpec& l = ctx.lesson;
    const PadLabSub sub = l.pad_lab_sub;

    if (sub == PadLabSub::ScalePads) {
        int y = body.y + 4;
        static const char* kVoices[3] = {"Warm Keys", "Synth Lead", "Finger Bass"};
        c.fill(8, y, 304, 82, p.card);
        c.rect(8, y, 304, 82, p.border);
        c.text(kFont11B, 14, y + 4, "D Minor Pentatonic", p.accent);
        c.pill(kFont10, 224, y + 3, 82, 15, p.card_hi, p.sky, kVoices[ctx.state.sound_source_idx % 3], p.sky);

        uint32_t scale_mask = 0;
        uint32_t active_mask = 0;
        uint32_t root_mask = (1u << 2) | (1u << 14); // D3 & D4
        for (int i = 0; i < 8; ++i) {
            scale_mask |= (1u << kDMinSemis[i]);
            if (s.pad_flash(i) > 0.08f || i == ctx.state.last_lab_pad) {
                active_mask |= (1u << kDMinSemis[i]);
            }
        }
        draw_mini_keyboard(c, p, 14, y + 22, 292, 54, scale_mask, active_mask, root_mask);

        // 2x4 pad legend matching physical Pads 5-8 (top) and Pads 1-4 (bottom)
        int py = y + 88;
        for (int row = 0; row < 2; ++row) {
            int ry = py + row * 31;
            for (int col = 0; col < 4; ++col) {
                int pad_i = (1 - row) * 4 + col; // Top row = P5..P8, Bottom row = P1..P4
                int px = 8 + col * 77;
                bool is_root = (pad_i == 0 || pad_i == 5);
                bool fl = s.pad_flash(pad_i) > 0.1f;
                bool done = (ctx.state.tapped_mask & (1u << pad_i)) != 0;
                uint32_t col32 = is_root ? p.accent : p.sky;
                c.fill(px, ry, 73, 27, fl ? col32 : p.card);
                c.rect(px, ry, 73, 27, done ? p.green : col32);
                char lb[16];
                snprintf(lb, sizeof(lb), "P%d %s", pad_i + 1, l.lab_captions[pad_i]);
                c.text_center(kFont10, px + 36, ry + 7, lb, fl ? p.accent_ink : p.ink);
            }
        }
        return;
    }

    if (sub == PadLabSub::ChordBuilder) {
        int y = body.y + 4;
        int lp = clampi(ctx.state.last_lab_pad, 0, 3);
        c.fill(8, y, 304, 86, p.card);
        c.rect(8, y, 304, 86, p.sky);
        c.text(kFont11B, 14, y + 4, l.lab_captions[lp], p.sky);
        static const char* kFormulas[4] = {"D", "D + F + A", "D + F + A + C", "D + F + A + C + E"};
        c.text_right(kFont10, 304, y + 5, kFormulas[lp], p.amber);

        static const uint32_t kChordMasks[4] = {
            (1u << 2),
            (1u << 2) | (1u << 5) | (1u << 9),
            (1u << 2) | (1u << 5) | (1u << 9) | (1u << 12),
            (1u << 2) | (1u << 5) | (1u << 9) | (1u << 12) | (1u << 16),
        };
        draw_mini_keyboard(c, p, 14, y + 24, 292, 56, kChordMasks[3], kChordMasks[lp], (1u << 2));

        int py = y + 92;
        static const char* kShort[4] = {"1 Note", "Triad", "Dm7", "Dm9"};
        for (int i = 0; i < 4; ++i) {
            int px = 8 + i * 77;
            uint32_t col = role_col(p, i);
            bool fl = s.pad_flash(i) > 0.1f;
            bool tapped = (ctx.state.tapped_mask & (1u << i)) != 0;
            c.fill(px, py, 73, 56, fl ? col : p.card);
            c.rect(px, py, 73, 56, col);
            if (i == lp && !fl) c.rect(px + 1, py + 1, 71, 54, col);
            char pn[10];
            snprintf(pn, sizeof(pn), "Pad %d", i + 1);
            c.text_center(kFont10, px + 36, py + 5, pn, fl ? p.accent_ink : col);
            c.text_center(kFont11B, px + 36, py + 20, kShort[i], fl ? p.accent_ink : p.ink);
            if (tapped) {
                c.pill(kFont10, px + 14, py + 38, 45, 13, fl ? p.accent_ink : p.green,
                       fl ? p.accent_ink : p.green, "HEARD", fl ? col : p.accent_ink);
            }
        }
        return;
    }

    if (sub == PadLabSub::ChopFlip) {
        int y = body.y + 4;
        int nsl = ctx.state.chop_count;
        int act = clampi(ctx.state.active_chop, 0, nsl - 1);
        c.fill(8, y, 304, 88, p.card);
        c.rect(8, y, 304, 88, p.border);
        char hdr[44];
        snprintf(hdr, sizeof(hdr), "Soul Loop (%d Chops) - Chop %d", nsl, act + 1);
        c.text(kFont11B, 14, y + 4, hdr, p.accent);
        c.text_right(kFont10, 304, y + 5, "Wheel: 4 / 8", p.ink_dim);

        int wx = 14, wy = y + 22, ww = 292, wh = 60;
        c.fill(wx, wy, ww, wh, p.inset);
        c.rect(wx, wy, ww, wh, p.border);
        int slice_w = ww / nsl;
        c.fill_alpha(wx + act * slice_w, wy + 1, slice_w, wh - 2, p.accent, 65);

        int mid_y = wy + wh / 2;
        c.fill(wx + 1, mid_y, ww - 2, 1, p.border);
        if (s.samples().is_loaded(16) && s.samples().slot(16).peaks.valid) {
            const WaveformPeaks& pk = s.samples().slot(16).peaks;
            for (int px = 0; px < ww - 4; ++px) {
                int bin = clampi((px * kPeakBins) / (ww - 4), 0, kPeakBins - 1);
                int hi = clampi((pk.max_val[bin] * 24) / 127, 0, 26);
                int lo = clampi((pk.min_val[bin] * 24) / 127, -26, 0);
                int sl_i = clampi((px * nsl) / (ww - 4), 0, nsl - 1);
                c.fill(wx + 2 + px, mid_y - hi, 1, (hi - lo) + 1, sl_i == act ? p.accent : p.sky);
            }
        }
        // Vertical slice dividers + numbers
        for (int i = 0; i < nsl; ++i) {
            int sx = wx + i * slice_w;
            if (i > 0) c.fill(sx, wy + 1, 1, wh - 2, p.amber);
            char sn[4];
            snprintf(sn, sizeof(sn), "%d", i + 1);
            c.text(kFont10, sx + 3, wy + 2, sn, i == act ? p.ink : p.amber);
        }

        // Bottom chop pad tiles
        int py = y + 94;
        int rows = (nsl > 4) ? 2 : 1;
        int th = (rows == 2) ? 26 : 54;
        for (int i = 0; i < nsl; ++i) {
            int r = (rows == 2) ? (1 - i / 4) : 0;
            int col_i = i % 4;
            int px = 8 + col_i * 77;
            int ry = py + r * (th + 4);
            bool is_act = (i == act);
            bool tapped = (ctx.state.tapped_mask & (1u << i)) != 0;
            c.fill(px, ry, 73, th, is_act ? p.accent : p.card);
            c.rect(px, ry, 73, th, tapped ? p.green : (is_act ? p.accent : p.border));
            char lb[14];
            snprintf(lb, sizeof(lb), "P%d Chop %d", i + 1, i + 1);
            c.text_center(kFont10, px + 36, ry + (th - 11) / 2, lb, is_act ? p.accent_ink : p.ink);
        }
        return;
    }

    if (sub == PadLabSub::DynamicsRolls) {
        int y = body.y + 4;
        c.fill(8, y, 304, 84, p.card);
        c.rect(8, y, 304, 84, p.border);
        c.text(kFont11B, 14, y + 4, "Dynamics & Note Repeat", p.accent);

        static const char* kNrLbl[3] = {"NR 1/8", "NR 1/16", "NR 1/32"};
        bool nr_on = s.note_repeat_on();
        c.pill(kFont10, 228, y + 3, 78, 15, nr_on ? p.green : p.inset,
               nr_on ? p.green : p.border, nr_on ? kNrLbl[s.note_repeat_div() % 3] : "NR OFF",
               nr_on ? p.accent_ink : p.ink_dim);

        int vx = 14, vy = y + 24, vw = 292, vh = 20;
        c.fill(vx, vy, vw, vh, p.inset);
        int soft_x = vx + (72 * vw) / 127;
        int loud_x = vx + (96 * vw) / 127;
        c.fill_alpha(vx + 1, vy + 1, soft_x - vx, vh - 2, p.sky, 38);
        c.fill_alpha(loud_x, vy + 1, vx + vw - loud_x - 1, vh - 2, p.accent, 38);
        c.rect(vx, vy, vw, vh, p.border);
        if (ctx.state.last_vel_hit > 0) {
            int fw = clampi((ctx.state.last_vel_hit * (vw - 2)) / 127, 2, vw - 2);
            uint32_t vc = (ctx.state.last_vel_hit <= 72) ? p.sky
                        : (ctx.state.last_vel_hit >= 96 ? p.accent : p.amber);
            c.fill(vx + 1, vy + 2, fw, vh - 4, vc);
        }
        char vstr[28];
        if (ctx.state.last_vel_hit == 0) str_copy(vstr, sizeof(vstr), "Tap P2 Soft & Hard");
        else snprintf(vstr, sizeof(vstr), "Vel %u (%s)", ctx.state.last_vel_hit,
                      ctx.state.last_vel_hit <= 72 ? "Ghost" : (ctx.state.last_vel_hit >= 96 ? "Accent" : "Mid"));
        c.text_center(kFont10, vx + vw / 2, vy + 4, vstr, p.ink);

        bool s_vel = ctx.state.dyn_soft_hit && ctx.state.dyn_loud_hit;
        bool s_chk = ctx.state.dyn_choked_hat;
        bool s_nr = ctx.state.dyn_used_repeat;
        c.pill(kFont10, 14,  y + 53, 94, 22, s_vel ? p.green : p.inset, s_vel ? p.green : p.border,
               s_vel ? "Ghost+Hard OK" : "Soft + Hard", s_vel ? p.accent_ink : p.ink_dim);
        c.pill(kFont10, 113, y + 53, 94, 22, s_chk ? p.green : p.inset, s_chk ? p.green : p.border,
               s_chk ? "Hat Choke OK" : "Choke P4->P3", s_chk ? p.accent_ink : p.ink_dim);
        c.pill(kFont10, 212, y + 53, 94, 22, s_nr  ? p.green : p.inset, s_nr  ? p.green : p.border,
               s_nr  ? "Roll Repeat OK" : "Note Repeat", s_nr  ? p.accent_ink : p.ink_dim);

        int py = y + 90;
        static const char* kRoleSub[4] = {"Pulse", "Ghost/Hit", "Chokes P4", "Open Ring"};
        static const char* kRoleNm[4] = {"Kick", "Snare", "Cl Hat", "Open Hat"};
        for (int i = 0; i < 4; ++i) {
            int px = 8 + i * 77;
            uint32_t col = role_col(p, i);
            bool fl = s.pad_flash(i) > 0.1f;
            c.fill(px, py, 73, 56, fl ? col : p.card);
            c.rect(px, py, 73, 56, col);
            char pnum[10];
            snprintf(pnum, sizeof(pnum), "Pad %d", i + 1);
            c.text_center(kFont10, px + 36, py + 5, pnum, fl ? p.accent_ink : col);
            c.text_center(kFont11B, px + 36, py + 20, kRoleNm[i], fl ? p.accent_ink : p.ink);
            c.text_center(kFont10, px + 36, py + 39, kRoleSub[i], fl ? p.accent_ink : p.ink_dim);
        }
        return;
    }

    if (sub == PadLabSub::MeetSounds) {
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

    // LiveRecBridge (1.7): Show ALL 32 steps simultaneously (Bar 1 + Bar 2)
    int y = body.y + 3;
    const SequenceData& seq = s.active_seq();
    int cur_st = (s.is_playing() && s.song_beat() >= 0.0f) ? s.current_step_seq() : -1;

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
    memset(out_rgb, 0, kNumPads * 3);
    const PadLabSub sub = ctx.lesson.pad_lab_sub;
    float breath = 0.72f + 0.28f * sinf(ctx.studio.time_sec() * 3.6f);

    if (sub == PadLabSub::ScalePads) {
        for (int i = 0; i < 8; ++i) {
            bool is_root = (i == 0 || i == 5);
            Rgb base = is_root ? Rgb{122, 42, 26} : Rgb{30, 82, 124};
            float fl = ctx.studio.pad_flash(i);
            out_rgb[i][0] = static_cast<uint8_t>(clampi(static_cast<int>(base.r * 0.75f + fl * 90), 0, 127));
            out_rgb[i][1] = static_cast<uint8_t>(clampi(static_cast<int>(base.g * 0.75f + fl * 90), 0, 127));
            out_rgb[i][2] = static_cast<uint8_t>(clampi(static_cast<int>(base.b * 0.75f + fl * 90), 0, 127));
        }
        return;
    }

    if (sub == PadLabSub::ChopFlip) {
        int n = ctx.state.chop_count;
        for (int i = 0; i < n; ++i) {
            bool act = (i == ctx.state.active_chop);
            Rgb base = act ? Rgb{124, 52, 24} : Rgb{30, 84, 118};
            float fl = ctx.studio.pad_flash(i);
            out_rgb[i][0] = static_cast<uint8_t>(clampi(static_cast<int>(base.r * 0.78f + fl * 80), 0, 127));
            out_rgb[i][1] = static_cast<uint8_t>(clampi(static_cast<int>(base.g * 0.78f + fl * 80), 0, 127));
            out_rgb[i][2] = static_cast<uint8_t>(clampi(static_cast<int>(base.b * 0.78f + fl * 80), 0, 127));
        }
        return;
    }

    int count = clampi(ctx.lesson.lab_pad_count, 1, 4);
    for (int i = 0; i < count; ++i) {
        Rgb base = role_rgb(i);
        float fl = ctx.studio.pad_flash(i);
        if (fl > 0.05f) {
            out_rgb[i][0] = static_cast<uint8_t>(clampi(static_cast<int>(base.r + fl * 95), 0, 127));
            out_rgb[i][1] = static_cast<uint8_t>(clampi(static_cast<int>(base.g + fl * 95), 0, 127));
            out_rgb[i][2] = static_cast<uint8_t>(clampi(static_cast<int>(base.b + fl * 95), 0, 127));
        } else {
            bool untapped = (sub == PadLabSub::MeetSounds || sub == PadLabSub::ChordBuilder) &&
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
    const PadLabSub sub = ctx.lesson.pad_lab_sub;

    if (sub == PadLabSub::MeetSounds || sub == PadLabSub::ChordBuilder) {
        out_btn[static_cast<int>(Button::Play)] = ctx.state.preview_playing ? 255 : 50;
        out_btn[static_cast<int>(Button::Stop)] = ctx.state.preview_playing ? 120 : 0;
        return;
    }
    if (sub == PadLabSub::ScalePads || sub == PadLabSub::ChopFlip) {
        out_btn[static_cast<int>(Button::Play)] = ctx.studio.is_playing() ? 255 : 65;
        out_btn[static_cast<int>(Button::Stop)] = ctx.studio.is_playing() ? 130 : 30;
        return;
    }
    if (sub == PadLabSub::DynamicsRolls) {
        out_btn[static_cast<int>(Button::Play)] = ctx.studio.is_playing() ? 255 : 65;
        out_btn[static_cast<int>(Button::Stop)] = ctx.studio.is_playing() ? 130 : 30;
        out_btn[static_cast<int>(Button::NoteRepeat)] = ctx.studio.note_repeat_on() ? 255 : (blink ? 110 : 50);
        return;
    }

    out_btn[static_cast<int>(Button::Play)] = ctx.studio.is_playing() ? 255 : 55;
    out_btn[static_cast<int>(Button::Stop)] = ctx.studio.is_playing() ? 130 : 35;
    out_btn[static_cast<int>(Button::SeqRecord)] = ctx.studio.is_recording() ? 255 : (blink ? 200 : 50);
    out_btn[static_cast<int>(Button::Erase)] = ctx.studio.erase_held() ? 255 : 45;
}

} // namespace mm
