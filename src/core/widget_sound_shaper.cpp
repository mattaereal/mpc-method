// SPDX-License-Identifier: MIT
// Visual Learning-Synths & Tempo Sound Shaper widget:
//   - TempoGauge   (1.5): 4 live beat circles + giant BPM genre gauge
//   - FilterCurve  (2.1): Real-time 20Hz-20kHz Cytomic SVF Cutoff + Resonance curve over PolyBLEP synth
//   - EnvelopeGraph(2.2): Real-time Attack + Decay envelope polygon + live amplitude dot
//   - SpaceTail    (2.3): Dotted-8th ping-pong Echo bars + Plate Reverb room halo
#include "widgets.h"
#include "studio.h"

#include <math.h>
#include <stdio.h>

namespace mm {

namespace {

const char* tempo_genre_tag(float bpm) {
    if (bpm < 82.0f) return "Lo-Fi / Dub";
    if (bpm < 106.0f) return "Hip-Hop / Boom-Bap";
    if (bpm < 134.0f) return "House / Dance";
    if (bpm < 152.0f) return "Trap / Double-Time";
    return "Drum & Bass";
}

const char* filter_tone_tag(float lpf_norm) {
    if (lpf_norm < 0.25f) return "Underwater / Muffled";
    if (lpf_norm < 0.55f) return "Warm & Smooth";
    if (lpf_norm < 0.82f) return "Present & Clear";
    return "Bright & Open";
}

void track_shaper_goal(WidgetContext& ctx, float norm) {
    if (norm < ctx.state.param_min_seen) ctx.state.param_min_seen = norm;
    if (norm > ctx.state.param_max_seen) ctx.state.param_max_seen = norm;
    if (!ctx.state.goal_met && (ctx.state.param_max_seen - ctx.state.param_min_seen) >= ctx.lesson.goal.min_delta) {
        ctx.state.goal_met = true;
        ctx.studio.mark_current_lesson_completed();
        ctx.studio.show_toast("Nice ear! Press B3 to continue", 1.8f);
    }
}

} // namespace

void SoundShaperWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.state.preset_idx = -1; // Next B2 or Wheel +1 loads Preset 0!
    ctx.studio.set_recording(false);
    ctx.studio.reset_master_fx_neutral();

    const LessonSpec& l = ctx.lesson;
    if (l.shaper_viz == ShaperViz::TempoGauge) {
        if (!ctx.studio.has_recorded_notes()) {
            ctx.studio.apply_ascii_lane(0, "x.......x.x.....");
            ctx.studio.apply_ascii_lane(1, "....x.......x...");
            ctx.studio.apply_ascii_lane(2, "x.o.x.o.x.o.x.o.");
        }
        ctx.state.param_start_val = ctx.studio.get_param_norm(KnobParam::Bpm);
    } else if (l.shaper_viz == ShaperViz::FilterCurve) {
        ctx.studio.set_playing(false);
        ctx.studio.set_synth_env(18.0f, 1100.0f);
        ctx.studio.set_master_fx_state(l.shaper_init_p1, l.shaper_init_p2, 0.0f, 0.14f, 0.0f);
        ctx.state.param_start_val = l.shaper_init_p1;
    } else if (l.shaper_viz == ShaperViz::EnvelopeGraph) {
        ctx.studio.set_playing(false);
        ctx.studio.apply_param_norm(KnobParam::SynthAttack, l.shaper_init_p1);
        ctx.studio.apply_param_norm(KnobParam::SynthDecay, l.shaper_init_p2);
        ctx.studio.set_master_fx_state(0.76f, 0.18f, 0.0f, 0.16f, 0.0f);
        ctx.state.param_start_val = l.shaper_init_p1;
    } else if (l.shaper_viz == ShaperViz::SpaceTail) {
        ctx.studio.set_playing(false);
        ctx.studio.set_synth_env(6.0f, 240.0f);
        ctx.studio.set_master_fx_state(0.95f, 0.14f, 0.0f, 0.0f, 0.0f);
        ctx.studio.apply_param_norm(KnobParam::MasterDelay, l.shaper_init_p1);
        ctx.studio.apply_param_norm(KnobParam::MasterReverb, l.shaper_init_p2);
        ctx.state.param_start_val = l.shaper_init_p1;
    }

    ctx.state.param_min_seen = ctx.state.param_start_val;
    ctx.state.param_max_seen = ctx.state.param_start_val;
    ctx.state.synth_loop_beat = 0.0f;
    ctx.state.last_synth_trig = -1;
}

void SoundShaperWidget::on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= 4) {
        if (pressed) ctx.studio.show_toast("Tap Pads 1-4 to play live!", 1.1f);
        return;
    }

    const ShaperViz viz = ctx.lesson.shaper_viz;
    if (viz == ShaperViz::TempoGauge) {
        if (!pressed) return;
        ctx.studio.trigger_slot_direct(pad, velocity, pad);
        return;
    }

    if (viz == ShaperViz::FilterCurve) {
        if (!pressed) {
            ctx.studio.release_synth_tag(100 + pad);
            return;
        }
        ctx.studio.set_pad_flash(pad, 1.0f);
        if (ctx.state.sound_source_idx == 2) {
            ctx.studio.trigger_slot_direct(12 + pad, velocity, pad);
        } else {
            SynthWave w = (ctx.state.sound_source_idx == 1) ? SynthWave::Square : SynthWave::Saw;
            ctx.studio.trigger_synth_chord(pad, w, velocity / 127.0f, true, 100 + pad);
        }
        return;
    }

    if (viz == ShaperViz::EnvelopeGraph) {
        if (!pressed) {
            ctx.studio.release_synth_tag(100 + pad);
            return;
        }
        ctx.studio.set_pad_flash(pad, 1.0f);
        ctx.studio.trigger_synth_chord(pad, SynthWave::Saw, velocity / 127.0f, false, 100 + pad);
        return;
    }

    if (viz == ShaperViz::SpaceTail) {
        if (!pressed) return;
        static const int kSpaceSlots[4] = {0, 1, 7, 12}; // Kick, Snare, Rimshot, Rhodes Dm9
        ctx.studio.trigger_slot_direct(kSpaceSlots[pad], velocity, pad);
    }
}

void SoundShaperWidget::on_button(WidgetContext& ctx, Button btn, bool pressed) {
    if (!pressed) return;
    const LessonSpec& l = ctx.lesson;

    if (btn == Button::Play) {
        bool next_p = !ctx.studio.is_playing();
        ctx.studio.set_playing(next_p, false);
        ctx.state.synth_loop_beat = 0.0f;
        ctx.state.last_synth_trig = -1;
        if (!next_p) ctx.studio.dsp().stop_all_voices();
    } else if (btn == Button::Stop) {
        ctx.studio.set_playing(false);
        ctx.studio.dsp().stop_all_voices();
    } else if (btn == Button::TapTempo && l.shaper_viz == ShaperViz::TempoGauge) {
        ctx.studio.handle_tap_tempo();
        ctx.studio.sync_knob_targets();
        track_shaper_goal(ctx, ctx.studio.get_param_norm(KnobParam::Bpm));
    } else if (btn == Button::B2 && l.shaper_preset_count > 0) {
        ctx.state.preset_idx = (ctx.state.preset_idx + 1) % l.shaper_preset_count;
        int pi = ctx.state.preset_idx;

        if (l.shaper_viz == ShaperViz::TempoGauge) {
            ctx.studio.apply_param_norm(KnobParam::Bpm, l.shaper_preset_p1[pi]);
            if (!ctx.studio.is_playing()) ctx.studio.set_playing(true, false);
            track_shaper_goal(ctx, ctx.studio.get_param_norm(KnobParam::Bpm));
        } else if (l.shaper_viz == ShaperViz::FilterCurve) {
            ctx.state.sound_source_idx = (ctx.state.sound_source_idx + 1) % 3;
            pi = ctx.state.sound_source_idx;
            if (!ctx.studio.is_playing()) {
                ctx.studio.set_playing(true, false);
                ctx.state.synth_loop_beat = 0.0f;
                ctx.state.last_synth_trig = -1;
            }
        } else if (l.shaper_viz == ShaperViz::EnvelopeGraph) {
            ctx.studio.apply_param_norm(KnobParam::SynthAttack, l.shaper_preset_p1[pi]);
            ctx.studio.apply_param_norm(KnobParam::SynthDecay, l.shaper_preset_p2[pi]);
            ctx.studio.trigger_synth_chord(0, SynthWave::Saw, 0.92f, false, -1);
            ctx.studio.set_pad_flash(0, 1.0f);
            track_shaper_goal(ctx, l.shaper_preset_p1[pi]);
        } else if (l.shaper_viz == ShaperViz::SpaceTail) {
            ctx.studio.apply_param_norm(KnobParam::MasterDelay, l.shaper_preset_p1[pi]);
            ctx.studio.apply_param_norm(KnobParam::MasterReverb, l.shaper_preset_p2[pi]);
            if (!ctx.studio.is_playing()) {
                ctx.studio.set_playing(true, false);
                ctx.state.synth_loop_beat = 0.0f;
                ctx.state.last_synth_trig = -1;
            }
            track_shaper_goal(ctx, l.shaper_preset_p1[pi]);
        }
        ctx.studio.sync_knob_targets();
        char msg[40];
        snprintf(msg, sizeof(msg), "Preset: %s", l.shaper_preset_names[pi % l.shaper_preset_count]);
        ctx.studio.show_toast(msg, 1.4f);
    }
}

void SoundShaperWidget::on_param_changed(WidgetContext& ctx, KnobParam param, float norm) {
    (void)param;
    if (!ctx.studio.is_playing() && ctx.lesson.enable_synth_loop) {
        ctx.studio.set_playing(true, false);
        ctx.state.synth_loop_beat = 0.0f;
        ctx.state.last_synth_trig = -1;
    }
    track_shaper_goal(ctx, norm);
}

void SoundShaperWidget::on_encoder(WidgetContext& ctx, int delta) {
    // Dedicated Data Wheel job in SoundShaper: browse Presets / Sounds (NEVER duplicates Knob 1!)
    const LessonSpec& l = ctx.lesson;
    if (l.shaper_preset_count == 0) return;
    int dir = (delta > 0) ? 1 : -1;
    if (l.shaper_viz == ShaperViz::FilterCurve) {
        ctx.state.sound_source_idx = (ctx.state.sound_source_idx + dir + 3) % 3;
        int pi = ctx.state.sound_source_idx;
        if (!ctx.studio.is_playing()) {
            ctx.studio.set_playing(true, false);
            ctx.state.synth_loop_beat = 0.0f;
            ctx.state.last_synth_trig = -1;
        }
        char msg[40];
        snprintf(msg, sizeof(msg), "Sound: %s", l.shaper_preset_names[pi % l.shaper_preset_count]);
        ctx.studio.show_toast(msg, 1.2f);
        return;
    }

    if (ctx.state.preset_idx < 0) {
        ctx.state.preset_idx = (dir > 0) ? 0 : (l.shaper_preset_count - 1);
    } else {
        ctx.state.preset_idx = (ctx.state.preset_idx + dir + l.shaper_preset_count) % l.shaper_preset_count;
    }
    int pi = ctx.state.preset_idx;
    if (l.shaper_viz == ShaperViz::TempoGauge) {
        ctx.studio.apply_param_norm(KnobParam::Bpm, l.shaper_preset_p1[pi]);
        if (!ctx.studio.is_playing()) ctx.studio.set_playing(true, false);
        track_shaper_goal(ctx, ctx.studio.get_param_norm(KnobParam::Bpm));
    } else if (l.shaper_viz == ShaperViz::EnvelopeGraph) {
        ctx.studio.apply_param_norm(KnobParam::SynthAttack, l.shaper_preset_p1[pi]);
        ctx.studio.apply_param_norm(KnobParam::SynthDecay, l.shaper_preset_p2[pi]);
        ctx.studio.trigger_synth_chord(0, SynthWave::Saw, 0.92f, false, -1);
        ctx.studio.set_pad_flash(0, 1.0f);
        track_shaper_goal(ctx, l.shaper_preset_p1[pi]);
    } else if (l.shaper_viz == ShaperViz::SpaceTail) {
        ctx.studio.apply_param_norm(KnobParam::MasterDelay, l.shaper_preset_p1[pi]);
        ctx.studio.apply_param_norm(KnobParam::MasterReverb, l.shaper_preset_p2[pi]);
        if (!ctx.studio.is_playing()) {
            ctx.studio.set_playing(true, false);
            ctx.state.synth_loop_beat = 0.0f;
            ctx.state.last_synth_trig = -1;
        }
        track_shaper_goal(ctx, l.shaper_preset_p1[pi]);
    }
    ctx.studio.sync_knob_targets();
    char msg[40];
    snprintf(msg, sizeof(msg), "Preset: %s", l.shaper_preset_names[pi]);
    ctx.studio.show_toast(msg, 1.2f);
}

void SoundShaperWidget::on_tick(WidgetContext& ctx, float dt) {
    if (!ctx.lesson.enable_synth_loop || !ctx.studio.is_playing()) return;

    float bps = ctx.studio.bpm() / 60.0f;
    ctx.state.synth_loop_beat += dt * bps;
    if (ctx.state.synth_loop_beat >= 8.0f) {
        ctx.state.synth_loop_beat -= 8.0f;
        ctx.state.last_synth_trig = -1;
    }

    int slot2 = static_cast<int>(floorf(ctx.state.synth_loop_beat / 2.0f)); // 0, 1, 2, 3 (every 2 beats!)
    if (slot2 != ctx.state.last_synth_trig && slot2 >= 0 && slot2 < 4) {
        ctx.state.last_synth_trig = slot2;
        ShaperViz viz = ctx.lesson.shaper_viz;

        if (viz == ShaperViz::FilterCurve) {
            if (ctx.state.sound_source_idx == 2) {
                // Rhodes + Kick/Snare pulse!
                ctx.studio.trigger_slot_direct(12 + slot2, 108, slot2);
                ctx.studio.trigger_slot_direct((slot2 % 2 == 0) ? 0 : 1, 104, -1);
            } else {
                SynthWave w = (ctx.state.sound_source_idx == 1) ? SynthWave::Square : SynthWave::Saw;
                ctx.studio.trigger_synth_chord(slot2, w, 0.88f, false, -1);
                ctx.studio.set_pad_flash(slot2, 0.85f);
            }
        } else if (viz == ShaperViz::EnvelopeGraph) {
            ctx.studio.trigger_synth_chord(slot2, SynthWave::Saw, 0.90f, false, -1);
            ctx.studio.set_pad_flash(slot2, 0.85f);
        } else if (viz == ShaperViz::SpaceTail) {
            // Spacious Dub stab ONLY on Beats 1 and 5 so Echo & Reverb tails bloom cleanly in the gap!
            if (slot2 == 0) {
                ctx.studio.trigger_slot_direct(12, 108, 3); // Rhodes Dm9
                ctx.studio.trigger_slot_direct(0, 102, 0);  // Warm Kick
            } else if (slot2 == 2) {
                ctx.studio.trigger_slot_direct(1, 112, 1);  // Dub Snare!
                ctx.studio.trigger_slot_direct(13, 96, 3);  // Rhodes G13
            }
        }
    }
}

void SoundShaperWidget::render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const {
    const Studio& s = ctx.studio;
    const ShaperViz viz = ctx.lesson.shaper_viz;
    int y0 = body.y + 4;
    int h = body.h - 8;

    c.fill(8, y0, 304, h, p.card);
    c.rect(8, y0, 304, h, p.border);

    if (viz == ShaperViz::TempoGauge) {
        // 4 pulsing Beat Circles (1, 2, 3, 4)
        int cur_beat = s.is_playing() ? (static_cast<int>(floorf(s.song_beat())) & 3) : -1;
        for (int b = 0; b < 4; ++b) {
            int cx = 56 + b * 69;
            int cy = y0 + 28;
            bool on = (b == cur_beat);
            uint32_t col = (b == 0) ? p.accent : p.amber;
            c.fill_circle(cx, cy, 18, on ? col : p.inset);
            c.draw_circle(cx, cy, 18, on ? col : p.border);
            char bn[4];
            snprintf(bn, sizeof(bn), "%d", b + 1);
            c.text_center(kFont13, cx, cy - 8, bn, on ? p.accent_ink : p.ink);
        }

        // Giant BPM readout + Genre tag
        char bpm_str[20];
        snprintf(bpm_str, sizeof(bpm_str), "%d BPM", static_cast<int>(s.bpm() + 0.5f));
        c.text(kFont16, 18, y0 + 58, bpm_str, p.ink);
        c.text_right(kFont11B, 302, y0 + 64, tempo_genre_tag(s.bpm()), p.accent);

        // Genre BPM Ruler (60..175 BPM)
        int rx = 18, ry = y0 + 92, rw = 284;
        c.fill(rx, ry, rw, 8, p.inset);
        c.rect(rx, ry, rw, 8, p.border);
        float norm = clampf((s.bpm() - 60.0f) / 115.0f, 0.0f, 1.0f);
        int fill_w = static_cast<int>(norm * rw);
        c.fill(rx + 1, ry + 1, clampi(fill_w, 0, rw - 2), 6, p.accent);
        c.fill(rx + clampi(fill_w - 2, 0, rw - 4), ry - 3, 4, 14, p.ink);

        static const struct { float b; const char* lbl; int align; } kTicks[4] = {
            {75.0f, "75 LoFi", 0}, {95.0f, "95 HipHop", 1}, {124.0f, "124 House", 1}, {165.0f, "165 DnB", 2}
        };
        for (int i = 0; i < 4; ++i) {
            int tx = rx + static_cast<int>(((kTicks[i].b - 60.0f) / 115.0f) * rw);
            c.fill(tx, ry + 8, 1, 4, p.ink_dim);
            if (kTicks[i].align == 0) c.text(kFont10, rx, ry + 13, kTicks[i].lbl, p.ink_dim);
            else if (kTicks[i].align == 2) c.text_right(kFont10, rx + rw, ry + 13, kTicks[i].lbl, p.ink_dim);
            else c.text_center(kFont10, tx, ry + 13, kTicks[i].lbl, p.ink_dim);
        }
        return;
    }

    if (viz == ShaperViz::FilterCurve) {
        // Real-time 20 Hz .. 20 kHz Low-Pass SVF Magnitude Curve!
        float lpf = s.dsp().master_lpf_norm();
        float reso = s.dsp().master_reso_norm();
        float fc_hz = 80.0f * powf(245.0f, clampf(lpf, 0.0f, 1.0f));

        char hz_lbl[32];
        if (fc_hz >= 1000.0f) snprintf(hz_lbl, sizeof(hz_lbl), "%.1f kHz", fc_hz / 1000.0f);
        else snprintf(hz_lbl, sizeof(hz_lbl), "%d Hz", static_cast<int>(fc_hz + 0.5f));
        c.text(kFont11B, 16, y0 + 5, hz_lbl, p.accent);
        c.text_center(kFont10, 166, y0 + 6, filter_tone_tag(lpf), p.ink);

        static const char* kSrcNames[3] = {"Saw", "Square", "Rhodes"};
        c.pill(kFont10, 248, y0 + 4, 58, 15, p.card_hi, p.sky, kSrcNames[ctx.state.sound_source_idx % 3], p.sky);

        // Plot inset area (x=16..304, y=y0+24..y0+h-18)
        int px = 16, py = y0 + 24, pw = 288, ph = h - 42;
        c.fill(px, py, pw, ph, p.inset);
        c.rect(px, py, pw, ph, p.border);

        // Subtle horizontal 0dB reference line
        int base_y = py + ph - 6;
        int unity_y = py + (ph * 42) / 100;
        c.fill(px + 1, unity_y, pw - 2, 1, p.border);

        // Plot smooth 2-pole SVF response across log frequency axis 30 Hz .. 20 kHz
        float q_val = 0.65f + reso * 4.8f * clampf((0.99f - lpf) * 10.0f, 0.0f, 1.0f);
        int prev_x = px + 2, prev_y = unity_y;
        int peak_x = px + 2, peak_y = unity_y;
        float best_y = 999.0f;

        for (int i = 0; i < pw - 4; i += 2) {
            float xn = static_cast<float>(i) / static_cast<float>(pw - 4);
            float f = 30.0f * powf(20000.0f / 30.0f, xn);
            float w = f / fc_hz;
            float w2 = w * w;
            float denom = sqrtf((1.0f - w2) * (1.0f - w2) + (w / q_val) * (w / q_val));
            float mag = 1.0f / (denom > 0.08f ? denom : 0.08f);
            float db = 20.0f * log10f(mag > 0.01f ? mag : 0.01f);
            // Map +14 dB (top) .. 0 dB (unity_y) .. -28 dB (bottom)
            int cy = unity_y - static_cast<int>(db * (static_cast<float>(ph - 12) / 42.0f));
            cy = clampi(cy, py + 3, base_y);
            int cx = px + 2 + i;

            // Soft shaded passband fill below curve
            if (base_y > cy) {
                c.fill_alpha(cx, cy, 2, base_y - cy, p.sky, 68);
            }
            if (i > 0) c.draw_line(prev_x, prev_y, cx, cy, p.accent, 2);
            if (static_cast<float>(cy) < best_y) {
                best_y = static_cast<float>(cy);
                peak_x = cx;
                peak_y = cy;
            }
            prev_x = cx;
            prev_y = cy;
        }
        // Highlight cutoff knee / resonance peak dot
        int cut_x = px + 2 + static_cast<int>((logf(fc_hz / 30.0f) / logf(20000.0f / 30.0f)) * (pw - 4));
        c.fill(clampi(cut_x, px + 2, px + pw - 3), py + 2, 1, ph - 4, p.amber);
        if (reso > 0.22f && lpf < 0.96f) {
            c.fill_circle(peak_x, peak_y, 3, p.amber);
        }

        c.text(kFont10, px, y0 + h - 15, "Low (Bass)", p.ink_dim);
        c.text_center(kFont10, px + pw / 2, y0 + h - 15, "Mid", p.ink_dim);
        c.text_right(kFont10, px + pw, y0 + h - 15, "High (Air)", p.ink_dim);
        return;
    }

    if (viz == ShaperViz::EnvelopeGraph) {
        float atk = s.synth_attack_ms();
        float dec = s.synth_decay_ms();
        char hdr[48];
        snprintf(hdr, sizeof(hdr), "Attack: %d ms   |   Decay: %d ms",
                 static_cast<int>(atk + 0.5f), static_cast<int>(dec + 0.5f));
        c.text(kFont11B, 16, y0 + 5, hdr, p.green);
        const char* shape_lbl = (atk < 25.0f && dec < 320.0f) ? "Pluck"
                              : (atk > 120.0f ? "Pad Swell" : "Keys");
        c.pill(kFont10, 242, y0 + 4, 64, 15, p.card_hi, p.green, shape_lbl, p.green);

        int px = 16, py = y0 + 24, pw = 288, ph = h - 42;
        c.fill(px, py, pw, ph, p.inset);
        c.rect(px, py, pw, ph, p.border);

        int base_y = py + ph - 6;
        int top_y = py + 10;
        float atk_norm = clampf((atk - 2.0f) / 448.0f, 0.0f, 1.0f);
        float dec_norm = clampf((dec - 40.0f) / 1760.0f, 0.0f, 1.0f);

        int x_start = px + 10;
        int x_peak = x_start + 8 + static_cast<int>(atk_norm * 110.0f);
        int x_end = x_peak + 24 + static_cast<int>(dec_norm * (pw - 24 - (x_peak - x_start)));
        x_end = clampi(x_end, x_peak + 16, px + pw - 8);

        // Translucent fill inside Attack -> Decay envelope polygon
        for (int x = x_start; x <= x_end; ++x) {
            float env_y_frac = 0.0f;
            if (x <= x_peak) {
                env_y_frac = static_cast<float>(x - x_start) / static_cast<float>(x_peak - x_start > 0 ? x_peak - x_start : 1);
            } else {
                float t = static_cast<float>(x - x_peak) / static_cast<float>(x_end - x_peak > 0 ? x_end - x_peak : 1);
                env_y_frac = (1.0f - t) * (1.0f - t); // Natural exponential decay curve!
            }
            int yy = base_y - static_cast<int>(env_y_frac * (base_y - top_y));
            if (base_y > yy) c.fill_alpha(x, yy, 1, base_y - yy, p.green, 72);
        }

        // Crisp Attack ramp + exponential Decay outline
        c.draw_line(x_start, base_y, x_peak, top_y, p.green, 2);
        int lx = x_peak, ly = top_y;
        for (int i = 1; i <= 24; ++i) {
            float t = static_cast<float>(i) / 24.0f;
            int nx = x_peak + static_cast<int>(t * (x_end - x_peak));
            int ny = base_y - static_cast<int>((1.0f - t) * (1.0f - t) * (base_y - top_y));
            c.draw_line(lx, ly, nx, ny, p.sky, 2);
            lx = nx; ly = ny;
        }
        c.fill_circle(x_peak, top_y, 4, p.amber);

        // Live DSP amplitude dot bouncing in real time!
        float live_env = clampf(s.dsp().active_env_level(), 0.0f, 1.0f);
        int ey = base_y - static_cast<int>(live_env * (base_y - top_y));
        c.fill_circle(x_peak, ey, 4, p.ink);

        c.text(kFont10, px, y0 + h - 15, "Tap Pads 1-4 or Press PLAY to hear your shape", p.ink_dim);
        return;
    }

    // SpaceTail (2.3): Live Echo Ping-Pong Bars + Reverb Room Halo (matching knob % exactly!)
    float dly_norm = clampf(s.dsp().master_dly_send() / 0.85f, 0.0f, 1.0f);
    float rev_norm = clampf(s.dsp().master_rev_send() / 0.85f, 0.0f, 1.0f);
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "Echo: %d%%   |   Reverb Room: %d%%",
             static_cast<int>(dly_norm * 100.0f + 0.5f), static_cast<int>(rev_norm * 100.0f + 0.5f));
    c.text(kFont11B, 16, y0 + 5, hdr, p.sky);

    int px = 16, py = y0 + 24, pw = 288, ph = h - 42;
    c.fill(px, py, pw, ph, p.inset);
    c.rect(px, py, pw, ph, p.border);

    int base_y = py + ph - 4;
    int top_bar_y = py + 17; // Clean label zone above bars & reverb halo!
    int max_bh = base_y - top_bar_y;

    // Shimmering Reverb room halo cleanly below the top label zone
    int rev_w = static_cast<int>(rev_norm * (pw - 24));
    if (rev_w > 4) {
        c.fill_alpha(px + 12, top_bar_y, rev_w, max_bh, p.sky, static_cast<uint8_t>(24 + rev_norm * 68));
        c.rect(px + 12, top_bar_y, rev_w, max_bh, p.sky);
    }

    // Original Dry Hit bar + 5 fading Ping-Pong dotted-8th Echo bars (L / R alternating!)
    int hit_x = px + 24;
    c.fill(hit_x, top_bar_y, 14, max_bh, p.accent);
    c.text_center(kFont10, hit_x + 7, py + 1, "HIT", p.accent);

    float decay_g = dly_norm * 0.90f;
    for (int t = 1; t <= 5; ++t) {
        int ex = hit_x + t * 48;
        int bh = static_cast<int>(decay_g * max_bh);
        if (bh >= 3) {
            bool right_ch = (t % 2) == 1;
            uint32_t ecol = right_ch ? p.amber : p.green;
            c.fill(ex, base_y - bh, 12, bh, ecol);
            c.text_center(kFont10, ex + 6, clampi(base_y - bh - 15, py + 1, base_y - 15),
                          right_ch ? "R" : "L", ecol);
        }
        decay_g *= 0.56f;
    }

    c.text(kFont10, px, y0 + h - 15, "Tap Pads 1-4 (Kick, Snare, Rim, Rhodes) or PLAY", p.ink_dim);
}

void SoundShaperWidget::get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3); // Unused P5..P16 completely OFF!
    const Studio& s = ctx.studio;
    const ShaperViz viz = ctx.lesson.shaper_viz;

    if (viz == ShaperViz::TempoGauge) {
        int cur_b = s.is_playing() ? (static_cast<int>(floorf(s.song_beat())) & 3) : -1;
        for (int i = 0; i < 4; ++i) {
            bool on = (i == cur_b) || (s.pad_flash(i) > 0.1f);
            out_rgb[i][0] = on ? 127 : 38;
            out_rgb[i][1] = on ? (i == 0 ? 52 : 95) : 22;
            out_rgb[i][2] = on ? 24 : 12;
        }
        return;
    }

    // Filter, Envelope, Space: bottom 4 pads glow Sky / Emerald / Role colors
    static const Rgb kSpaceCols[4] = {
        {110, 38, 22}, {116, 78, 18}, {32, 102, 66}, {36, 84, 122}
    };
    for (int i = 0; i < 4; ++i) {
        Rgb base = (viz == ShaperViz::SpaceTail) ? kSpaceCols[i]
                 : (viz == ShaperViz::EnvelopeGraph ? Rgb{28, 104, 68} : Rgb{36, 84, 124});
        float fl = s.pad_flash(i);
        out_rgb[i][0] = static_cast<uint8_t>(clampi(static_cast<int>(base.r * 0.75f + fl * 90), 0, 127));
        out_rgb[i][1] = static_cast<uint8_t>(clampi(static_cast<int>(base.g * 0.75f + fl * 90), 0, 127));
        out_rgb[i][2] = static_cast<uint8_t>(clampi(static_cast<int>(base.b * 0.75f + fl * 90), 0, 127));
    }
}

void SoundShaperWidget::get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    memset(out_btn, 0, static_cast<int>(Button::Count));
    out_btn[static_cast<int>(Button::Play)] = ctx.studio.is_playing() ? 255 : 65;
    out_btn[static_cast<int>(Button::Stop)] = ctx.studio.is_playing() ? 130 : 30;
    if (ctx.lesson.shaper_viz == ShaperViz::TempoGauge) {
        out_btn[static_cast<int>(Button::TapTempo)] = 75;
    }
}

} // namespace mm
