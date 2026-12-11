// SPDX-License-Identifier: MIT
// Visual Learning-Synths, Tempo, Sample Trim & Pitch-Sync Sound Shaper widget:
//   - TempoGauge    (1.5): 4 live beat circles + giant BPM genre gauge
//   - FilterCurve   (2.1): Real-time 20Hz-20kHz Cytomic SVF Cutoff + Resonance curve over PolyBLEP synth
//   - EnvelopeGraph (2.2): Real-time Attack + Decay envelope polygon + live amplitude dot
//   - SpaceTail     (2.3): Dotted-8th ping-pong Echo bars + Plate Reverb room halo
//   - WaveformTrim  (4.1): Zoomed sample trim + Auto-Zero zero-crossing click audit
//   - PitchSync     (4.3): Vinyl-style pitch-to-BPM bar length sync lock (90 -> 102 BPM)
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

// Independent per-knob goal tracking (fixes P1 #10 cross-knob false completion!)
void track_shaper_goal_k1(WidgetContext& ctx, float norm) {
    if (norm < ctx.state.param_min_seen) ctx.state.param_min_seen = norm;
    if (norm > ctx.state.param_max_seen) ctx.state.param_max_seen = norm;
    if (!ctx.state.goal_met && (ctx.state.param_max_seen - ctx.state.param_min_seen) >= ctx.lesson.goal.min_delta) {
        ctx.state.goal_met = true;
        ctx.studio.mark_current_lesson_completed();
        ctx.studio.show_toast("Nice ear! Press B3 to continue", 1.8f);
    }
}

void track_shaper_goal_k2(WidgetContext& ctx, float norm) {
    if (norm < ctx.state.p2_min_seen) ctx.state.p2_min_seen = norm;
    if (norm > ctx.state.p2_max_seen) ctx.state.p2_max_seen = norm;
    if (!ctx.state.goal_met && (ctx.state.p2_max_seen - ctx.state.p2_min_seen) >= ctx.lesson.goal.min_delta) {
        ctx.state.goal_met = true;
        ctx.studio.mark_current_lesson_completed();
        ctx.studio.show_toast("Nice ear! Press B3 to continue", 1.8f);
    }
}

int trim_slot_for(int idx) {
    static const int kTrimSlots[3] = {12, 16, 17}; // Rhodes Dm9, Soul Loop, Finger Bass
    return kTrimSlots[idx % 3];
}

struct MixRoundSpec {
    const char* tab;
    const char* problem;
    KnobParam param;
    float broken_val;
    float pro_val;
    float zone_lo;
    float zone_hi;
};

constexpr MixRoundSpec kMixRounds[3] = {
    {"1: Mud",   "Sub mud clashes with Kick -> Raise HPF",   KnobParam::MasterHpf, 0.00f, 0.38f, 0.24f, 0.56f},
    {"2: Harsh", "Buzzy saw synth hurts ears -> Lower LPF",  KnobParam::MasterLpf, 1.00f, 0.46f, 0.30f, 0.64f},
    {"3: Snare", "Snare is buried in mix -> Raise Level",    KnobParam::PadLevel,  0.16f, 0.80f, 0.62f, 0.96f},
};

void apply_mix_round(WidgetContext& ctx, int round) {
    round = clampi(round, 0, 2);
    ctx.state.mix_round = round;
    ctx.state.mix_hearing_pro = false;
    ctx.studio.reset_master_fx_neutral();
    ctx.studio.pad_param_mut(1).level = 0.92f;
    ctx.studio.clear_active_sequence();
    ctx.studio.apply_ascii_lane(0, "x.......x.x.....");
    ctx.studio.apply_ascii_lane(1, "....x.......x...");
    ctx.studio.apply_ascii_lane(2, "x.o.x.o.x.o.x.o.");
    if (round == 0) {
        ctx.studio.apply_ascii_lane(4, "x...x...x...x...");
        ctx.studio.apply_ascii_lane(12, "x...............");
    } else if (round == 1) {
        ctx.studio.set_master_fx_state(1.0f, 0.34f, 0.0f, 0.14f, 0.0f);
        ctx.studio.set_synth_env(10.0f, 700.0f);
    } else {
        ctx.studio.apply_ascii_lane(12, "x.......x.......");
        ctx.studio.set_selected_pad(1); // Snare pad
    }
    const MixRoundSpec& sp = kMixRounds[round];
    ctx.studio.apply_param_norm(sp.param, sp.broken_val);
    ctx.state.p2_start_val = sp.broken_val;
    ctx.studio.sync_knob_targets();
    ctx.state.last_synth_trig = -1;
}

void check_mix_round_zone(WidgetContext& ctx, float norm) {
    int r = clampi(ctx.state.mix_round, 0, 2);
    const MixRoundSpec& sp = kMixRounds[r];
    if (norm >= sp.zone_lo && norm <= sp.zone_hi) {
        int bit = (1 << r);
        if ((ctx.state.mix_passed & bit) == 0) {
            ctx.state.mix_passed |= bit;
            int cnt = ((ctx.state.mix_passed & 1) ? 1 : 0) +
                      ((ctx.state.mix_passed & 2) ? 1 : 0) +
                      ((ctx.state.mix_passed & 4) ? 1 : 0);
            if (cnt >= 3) {
                ctx.state.goal_met = true;
                ctx.studio.mark_current_lesson_completed();
                ctx.studio.show_toast("All 3 mixes fixed! Press B3: Next >", 1.8f);
            } else {
                char msg[44];
                snprintf(msg, sizeof(msg), "Round %d fixed! Turn Wheel for next flaw", r + 1);
                ctx.studio.show_toast(msg, 1.6f);
                ctx.studio.dsp().trigger_click(true, 0.28f);
            }
        }
    }
}

} // namespace

void SoundShaperWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.state.preset_idx = -1; // Next B2 or Wheel +1 loads Preset 0!
    ctx.studio.set_recording(false);
    ctx.studio.reset_master_fx_neutral();

    const LessonSpec& l = ctx.lesson;
    ctx.state.p2_start_val = l.shaper_init_p2;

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
        ctx.state.p2_start_val = ctx.studio.get_param_norm(KnobParam::MasterReso);
    } else if (l.shaper_viz == ShaperViz::EnvelopeGraph) {
        ctx.studio.set_playing(false);
        ctx.studio.apply_param_norm(KnobParam::SynthAttack, l.shaper_init_p1);
        ctx.studio.apply_param_norm(KnobParam::SynthDecay, l.shaper_init_p2);
        ctx.studio.set_master_fx_state(0.76f, 0.18f, 0.0f, 0.16f, 0.0f);
        ctx.state.param_start_val = l.shaper_init_p1;
        ctx.state.p2_start_val = l.shaper_init_p2;
    } else if (l.shaper_viz == ShaperViz::SpaceTail) {
        ctx.studio.set_playing(false);
        ctx.studio.set_synth_env(6.0f, 240.0f);
        ctx.studio.set_master_fx_state(0.95f, 0.14f, 0.0f, 0.0f, 0.0f);
        ctx.studio.apply_param_norm(KnobParam::MasterDelay, l.shaper_init_p1);
        ctx.studio.apply_param_norm(KnobParam::MasterReverb, l.shaper_init_p2);
        ctx.state.param_start_val = l.shaper_init_p1;
        ctx.state.p2_start_val = l.shaper_init_p2;
    } else if (l.shaper_viz == ShaperViz::WaveformTrim) {
        ctx.studio.set_playing(false);
        ctx.state.sound_source_idx = 0;
        int sl = trim_slot_for(0);
        ctx.studio.set_selected_pad(sl);
        PadParams& pm = ctx.studio.pad_param_mut(sl);
        pm.start_frame = 0;
        pm.end_frame = 0;
        ctx.state.param_start_val = 0.0f;
        ctx.state.p2_start_val = 1.0f;
    } else if (l.shaper_viz == ShaperViz::PitchSync) {
        ctx.studio.clear_active_sequence();
        ctx.studio.apply_ascii_lane(0, "x.......x.x.....");
        ctx.studio.apply_ascii_lane(1, "....x.......x...");
        ctx.studio.apply_ascii_lane(2, "x.o.x.o.x.o.x.o.");
        ctx.studio.set_bpm(102.0f);
        ctx.studio.set_selected_pad(16); // Soul Bed 90 BPM loop
        ctx.studio.pad_param_mut(16).tune_semi = 0.0f;
        ctx.state.param_start_val = 0.50f;
        ctx.studio.set_playing(false);
    } else if (l.shaper_viz == ShaperViz::MixFix) {
        ctx.state.mix_passed = 0;
        apply_mix_round(ctx, 0);
        ctx.studio.set_playing(false);
    } else if (l.shaper_viz == ShaperViz::ResampleLab) {
        ctx.studio.set_playing(false);
        ctx.studio.clear_active_sequence();
        int src = ctx.studio.samples().is_loaded(12) ? 12 : 3;
        ctx.studio.copy_sample_slot(31, src);
        ctx.studio.apply_param_norm(KnobParam::MasterLpf, l.shaper_init_p1);
        ctx.studio.apply_param_norm(KnobParam::MasterDelay, l.shaper_init_p2);
        ctx.state.param_start_val = l.shaper_init_p1;
        ctx.state.p2_start_val = l.shaper_init_p2;
        ctx.state.resample_count = 0;
    }

    ctx.state.param_min_seen = ctx.state.param_start_val;
    ctx.state.param_max_seen = ctx.state.param_start_val;
    ctx.state.p2_min_seen = ctx.state.p2_start_val;
    ctx.state.p2_max_seen = ctx.state.p2_start_val;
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

    if (viz == ShaperViz::WaveformTrim) {
        if (!pressed) return;
        int sl = trim_slot_for(ctx.state.sound_source_idx);
        ctx.studio.trigger_slot_direct(sl, velocity, pad);
        return;
    }

    if (viz == ShaperViz::PitchSync) {
        if (!pressed) return;
        ctx.studio.trigger_slot_direct(16, velocity, pad);
        return;
    }

    if (viz == ShaperViz::MixFix) {
        if (!pressed) return;
        static const int kMixPads[4] = {0, 1, 2, 12};
        ctx.studio.trigger_slot_direct(kMixPads[pad], velocity, pad);
        return;
    }

    if (viz == ShaperViz::ResampleLab) {
        if (!pressed) return;
        int sl = (pad == 3) ? 31 : pad;
        ctx.studio.trigger_slot_direct(sl, velocity, pad);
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
        static const int kSpaceSlots[4] = {0, 1, 7, 12};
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
        else if (l.shaper_viz == ShaperViz::WaveformTrim) {
            ctx.studio.trigger_slot_direct(trim_slot_for(ctx.state.sound_source_idx), 112, 0);
            ctx.studio.set_playing(false);
        } else if (l.shaper_viz == ShaperViz::ResampleLab) {
            ctx.studio.trigger_slot_direct(31, 114, 3);
            ctx.studio.set_playing(false);
        }
    } else if (btn == Button::Stop) {
        ctx.studio.set_playing(false);
        ctx.studio.dsp().stop_all_voices();
    } else if (btn == Button::TapTempo && l.shaper_viz == ShaperViz::TempoGauge) {
        ctx.studio.handle_tap_tempo();
        ctx.studio.sync_knob_targets();
        track_shaper_goal_k1(ctx, ctx.studio.get_param_norm(KnobParam::Bpm));
    } else if (btn == Button::B2) {
        if (l.shaper_viz == ShaperViz::WaveformTrim) {
            int sl = trim_slot_for(ctx.state.sound_source_idx);
            PadParams& pm = ctx.studio.pad_param_mut(sl);
            if (ctx.studio.samples().is_loaded(sl)) {
                pm.start_frame = ctx.studio.samples().find_zero_crossing(sl, pm.start_frame, 128);
                ctx.studio.sync_knob_targets();
                ctx.studio.trigger_slot_direct(sl, 112, 0);
                ctx.studio.show_toast("Auto-Zero snapped! Click-free attack", 1.5f);
                if (!ctx.state.goal_met) {
                    ctx.state.goal_met = true;
                    ctx.studio.mark_current_lesson_completed();
                }
            }
            return;
        }
        if (l.shaper_viz == ShaperViz::PitchSync) {
            // Exact vinyl tempo-lock from 90 BPM -> 102 BPM: 12 * log2(102/90) = +2.17 st!
            ctx.studio.pad_param_mut(16).tune_semi = 2.0f;
            ctx.studio.sync_knob_targets();
            if (!ctx.studio.is_playing()) {
                ctx.studio.set_playing(true, false);
                ctx.state.synth_loop_beat = 0.0f;
                ctx.state.last_synth_trig = -1;
            }
            track_shaper_goal_k1(ctx, ctx.studio.get_param_norm(KnobParam::PadTune));
            ctx.studio.show_toast("Snapped +2.0 st -> Locked to 102 BPM!", 1.5f);
            return;
        }
        if (l.shaper_viz == ShaperViz::MixFix) {
            int r = clampi(ctx.state.mix_round, 0, 2);
            const MixRoundSpec& sp = kMixRounds[r];
            if (!ctx.state.mix_hearing_pro) {
                ctx.state.p2_start_val = ctx.studio.get_param_norm(sp.param);
                ctx.state.mix_hearing_pro = true;
                ctx.studio.apply_param_norm(sp.param, sp.pro_val);
                if (!ctx.studio.is_playing()) ctx.studio.set_playing(true, false);
                ctx.studio.show_toast("Hearing Pro Fix! Press B2 for Your Mix", 1.5f);
            } else {
                ctx.state.mix_hearing_pro = false;
                ctx.studio.apply_param_norm(sp.param, ctx.state.p2_start_val);
                ctx.studio.show_toast("Back to Your Mix (turn K1 to fix)", 1.3f);
            }
            ctx.studio.sync_knob_targets();
            return;
        }
        if (l.shaper_viz == ShaperViz::ResampleLab) {
            if (ctx.studio.resample_pad_with_fx(31)) {
                ctx.state.resample_count++;
                ctx.studio.trigger_slot_direct(31, 116, 3);
                if (!ctx.state.goal_met) {
                    ctx.state.goal_met = true;
                    ctx.studio.mark_current_lesson_completed();
                }
                ctx.studio.show_toast("Flattened! FX baked into wave (K1/K2 free!)", 1.9f);
            } else {
                ctx.studio.show_toast("Sample not loaded for Flatten", 1.4f);
            }
            return;
        }
        if (l.shaper_preset_count == 0) return;

        ctx.state.preset_idx = (ctx.state.preset_idx + 1) % l.shaper_preset_count;
        int pi = ctx.state.preset_idx;

        if (l.shaper_viz == ShaperViz::TempoGauge) {
            ctx.studio.apply_param_norm(KnobParam::Bpm, l.shaper_preset_p1[pi]);
            if (!ctx.studio.is_playing()) ctx.studio.set_playing(true, false);
            track_shaper_goal_k1(ctx, ctx.studio.get_param_norm(KnobParam::Bpm));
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
            track_shaper_goal_k1(ctx, l.shaper_preset_p1[pi]);
        } else if (l.shaper_viz == ShaperViz::SpaceTail) {
            ctx.studio.apply_param_norm(KnobParam::MasterDelay, l.shaper_preset_p1[pi]);
            ctx.studio.apply_param_norm(KnobParam::MasterReverb, l.shaper_preset_p2[pi]);
            if (!ctx.studio.is_playing()) {
                ctx.studio.set_playing(true, false);
                ctx.state.synth_loop_beat = 0.0f;
                ctx.state.last_synth_trig = -1;
            }
            track_shaper_goal_k1(ctx, l.shaper_preset_p1[pi]);
        }
        ctx.studio.sync_knob_targets();
        char msg[40];
        snprintf(msg, sizeof(msg), "Preset: %s", l.shaper_preset_names[pi % l.shaper_preset_count]);
        ctx.studio.show_toast(msg, 1.4f);
    }
}

void SoundShaperWidget::on_param_changed(WidgetContext& ctx, KnobParam param, float norm) {
    const LessonSpec& l = ctx.lesson;
    if (!ctx.studio.is_playing() && (l.enable_synth_loop || l.shaper_viz == ShaperViz::PitchSync)) {
        ctx.studio.set_playing(true, false);
        ctx.state.synth_loop_beat = 0.0f;
        ctx.state.last_synth_trig = -1;
    }

    if (l.shaper_viz == ShaperViz::PitchSync) {
        // Complete as soon as user tunes near the +2.2 st lock (or sweeps >= min_delta)
        float st = ctx.studio.pad_param(16).tune_semi;
        if (!ctx.state.goal_met && fabsf_mm(st - 2.17f) <= 0.7f) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
            ctx.studio.show_toast("Loop locked to 102 BPM! Press B3 >", 1.8f);
        }
        track_shaper_goal_k1(ctx, norm);
        return;
    }

    if (l.shaper_viz == ShaperViz::MixFix) {
        ctx.state.mix_hearing_pro = false;
        if (!ctx.studio.is_playing()) ctx.studio.set_playing(true, false);
        check_mix_round_zone(ctx, norm);
        return;
    }

    if (l.shaper_viz == ShaperViz::ResampleLab) {
        return;
    }

    if (l.chrome.knob_count >= 2 && param == l.chrome.knobs[1].param) {
        track_shaper_goal_k2(ctx, norm);
    } else {
        track_shaper_goal_k1(ctx, norm);
    }
}

void SoundShaperWidget::on_encoder(WidgetContext& ctx, int delta) {
    const LessonSpec& l = ctx.lesson;
    int dir = (delta > 0) ? 1 : -1;

    if (l.shaper_viz == ShaperViz::WaveformTrim) {
        ctx.state.sound_source_idx = (ctx.state.sound_source_idx + dir + 3) % 3;
        int sl = trim_slot_for(ctx.state.sound_source_idx);
        ctx.studio.set_selected_pad(sl);
        ctx.studio.trigger_slot_direct(sl, 108, 0);
        char msg[40];
        snprintf(msg, sizeof(msg), "Sample: %s", l.shaper_preset_names[ctx.state.sound_source_idx % 3]);
        ctx.studio.show_toast(msg, 1.2f);
        return;
    }

    if (l.shaper_viz == ShaperViz::MixFix) {
        int next_r = (ctx.state.mix_round + dir + 3) % 3;
        apply_mix_round(ctx, next_r);
        char msg[44];
        snprintf(msg, sizeof(msg), "Round %d: %s", next_r + 1, kMixRounds[next_r].tab);
        ctx.studio.show_toast(msg, 1.3f);
        return;
    }

    if (l.shaper_viz == ShaperViz::ResampleLab) {
        int src = ctx.studio.samples().is_loaded(12) ? 12 : 3;
        ctx.studio.copy_sample_slot(31, src);
        ctx.studio.apply_param_norm(KnobParam::MasterLpf, l.shaper_init_p1);
        ctx.studio.apply_param_norm(KnobParam::MasterDelay, l.shaper_init_p2);
        ctx.studio.sync_knob_targets();
        ctx.state.resample_count = 0;
        ctx.studio.trigger_slot_direct(31, 110, 3);
        ctx.studio.show_toast("Reset Pad 4 to Dry Rhodes", 1.2f);
        return;
    }

    if (l.shaper_preset_count == 0) return;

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
        track_shaper_goal_k1(ctx, ctx.studio.get_param_norm(KnobParam::Bpm));
    } else if (l.shaper_viz == ShaperViz::EnvelopeGraph) {
        ctx.studio.apply_param_norm(KnobParam::SynthAttack, l.shaper_preset_p1[pi]);
        ctx.studio.apply_param_norm(KnobParam::SynthDecay, l.shaper_preset_p2[pi]);
        ctx.studio.trigger_synth_chord(0, SynthWave::Saw, 0.92f, false, -1);
        ctx.studio.set_pad_flash(0, 1.0f);
        track_shaper_goal_k1(ctx, l.shaper_preset_p1[pi]);
    } else if (l.shaper_viz == ShaperViz::SpaceTail) {
        ctx.studio.apply_param_norm(KnobParam::MasterDelay, l.shaper_preset_p1[pi]);
        ctx.studio.apply_param_norm(KnobParam::MasterReverb, l.shaper_preset_p2[pi]);
        if (!ctx.studio.is_playing()) {
            ctx.studio.set_playing(true, false);
            ctx.state.synth_loop_beat = 0.0f;
            ctx.state.last_synth_trig = -1;
        }
        track_shaper_goal_k1(ctx, l.shaper_preset_p1[pi]);
    } else if (l.shaper_viz == ShaperViz::PitchSync) {
        ctx.studio.apply_param_norm(KnobParam::PadTune, l.shaper_preset_p1[pi]);
        if (!ctx.studio.is_playing()) {
            ctx.studio.set_playing(true, false);
            ctx.state.synth_loop_beat = 0.0f;
            ctx.state.last_synth_trig = -1;
        }
        track_shaper_goal_k1(ctx, l.shaper_preset_p1[pi]);
    }
    ctx.studio.sync_knob_targets();
    char msg[40];
    snprintf(msg, sizeof(msg), "Preset: %s", l.shaper_preset_names[pi]);
    ctx.studio.show_toast(msg, 1.2f);
}

void SoundShaperWidget::on_tick(WidgetContext& ctx, float dt) {
    if (!ctx.studio.is_playing()) return;

    if (ctx.lesson.shaper_viz == ShaperViz::PitchSync) {
        // Trigger the 2-bar pitched Soul Loop cleanly on every Beat 1 (every 8 beats) against live drums!
        int cur_bar2 = static_cast<int>(floorf(ctx.studio.song_beat() / 8.0f));
        if (ctx.studio.song_beat() < 0.25f && ctx.state.last_synth_trig != 0) {
            ctx.state.last_synth_trig = 0;
            ctx.studio.trigger_slot_direct(16, 108, 0);
        } else if (ctx.studio.song_beat() >= 1.0f && cur_bar2 >= 0) {
            ctx.state.last_synth_trig = -1;
        }
        return;
    }

    if (ctx.lesson.shaper_viz == ShaperViz::MixFix && ctx.state.mix_round == 1) {
        int slot2 = static_cast<int>(floorf(ctx.studio.song_beat() / 2.0f)) & 3;
        if (slot2 != ctx.state.last_synth_trig) {
            ctx.state.last_synth_trig = slot2;
            ctx.studio.trigger_synth_chord(slot2, SynthWave::Saw, 0.90f, false, -1);
            ctx.studio.set_pad_flash(3, 0.7f);
        }
        return;
    }

    if (!ctx.lesson.enable_synth_loop) return;

    float bps = ctx.studio.bpm() / 60.0f;
    ctx.state.synth_loop_beat += dt * bps;
    if (ctx.state.synth_loop_beat >= 8.0f) {
        ctx.state.synth_loop_beat -= 8.0f;
        ctx.state.last_synth_trig = -1;
    }

    int slot2 = static_cast<int>(floorf(ctx.state.synth_loop_beat / 2.0f));
    if (slot2 != ctx.state.last_synth_trig && slot2 >= 0 && slot2 < 4) {
        ctx.state.last_synth_trig = slot2;
        ShaperViz viz = ctx.lesson.shaper_viz;

        if (viz == ShaperViz::FilterCurve) {
            if (ctx.state.sound_source_idx == 2) {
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
            if (slot2 == 0) {
                ctx.studio.trigger_slot_direct(12, 108, 3);
                ctx.studio.trigger_slot_direct(0, 102, 0);
            } else if (slot2 == 2) {
                ctx.studio.trigger_slot_direct(1, 112, 1);
                ctx.studio.trigger_slot_direct(13, 96, 3);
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

    if (viz == ShaperViz::WaveformTrim) {
        int sl = trim_slot_for(ctx.state.sound_source_idx);
        const PadParams& pm = s.pad_param(sl);
        float click_d = s.samples().boundary_click_delta(sl, pm.start_frame);
        bool clean = (click_d <= 0.05f);

        c.text(kFont11B, 14, y0 + 5, pm.name, p.ink);
        c.pill(kFont10, 178, y0 + 4, 126, 15, clean ? p.green : p.amber,
               clean ? p.green : p.amber, clean ? "CLEAN ZERO-CROSS" : "CLICK! Press B2", p.accent_ink);

        int wx = 14, wy = y0 + 24, ww = 292, wh = h - 44;
        c.fill(wx, wy, ww, wh, p.inset);
        c.rect(wx, wy, ww, wh, p.border);
        int mid_y = wy + wh / 2;
        c.fill(wx + 1, mid_y, ww - 2, 1, p.border);

        if (s.samples().is_loaded(sl)) {
            const SampleBuffer& sb = s.samples().slot(sl);
            uint32_t len = sb.frames > 0 ? sb.frames : 1u;
            uint32_t ef = (pm.end_frame > 0 && pm.end_frame <= len) ? pm.end_frame : len;
            int sx = wx + 2 + static_cast<int>((static_cast<float>(pm.start_frame) / len) * (ww - 4));
            int ex = wx + 2 + static_cast<int>((static_cast<float>(ef) / len) * (ww - 4));

            if (sb.peaks.valid) {
                int amp = (wh / 2) - 4;
                for (int px = 0; px < ww - 4; ++px) {
                    int bin = clampi((px * kPeakBins) / (ww - 4), 0, kPeakBins - 1);
                    int hi = (sb.peaks.max_val[bin] * amp) / 127;
                    int lo = (sb.peaks.min_val[bin] * amp) / 127;
                    int absx = wx + 2 + px;
                    uint32_t wcol = (absx >= sx && absx <= ex) ? p.sky : p.border;
                    c.fill(absx, mid_y - hi, 1, (hi - lo) + 1, wcol);
                }
            }
            c.fill(sx, wy + 1, 2, wh - 2, p.green);
            c.fill(ex, wy + 1, 2, wh - 2, p.accent);
        }
        c.text(kFont10, 14, y0 + h - 15, "Tap Pad 1 to audition  |  Wheel switches sample", p.ink_dim);
        return;
    }

    if (viz == ShaperViz::PitchSync) {
        float semi = s.pad_param(16).tune_semi;
        float eff_bpm = 90.0f * semitones_to_rate(semi);
        float target_bpm = s.bpm();
        bool locked = fabsf_mm(eff_bpm - target_bpm) <= 2.5f;

        char hdr[48];
        snprintf(hdr, sizeof(hdr), "Loop: %.1f BPM (%+.1f st)", eff_bpm, semi);
        c.text(kFont11B, 14, y0 + 6, hdr, locked ? p.green : p.amber);
        c.pill(kFont10, 224, y0 + 5, 82, 16, locked ? p.green : p.card_hi,
               locked ? p.green : p.border, locked ? "LOCKED!" : "DRIFTING", locked ? p.accent_ink : p.ink_dim);

        // Visual comparison: Target 2-Bar Beat Grid (green) vs Your Repitched Sample Length (terracotta)
        int bx = 18, bw = 200; // 200px = exact 2-bar length at target BPM
        int y_grid = y0 + 34;
        c.text(kFont10, bx, y_grid, "Target 2-Bar Drum Grid (102 BPM)", p.ink_dim);
        c.fill(bx, y_grid + 14, bw, 16, p.inset);
        c.rect(bx, y_grid + 14, bw, 16, p.green);
        for (int b = 1; b < 4; ++b) c.fill(bx + (bw * b) / 4, y_grid + 15, 1, 14, p.green);

        int y_smp = y0 + 74;
        float ratio = target_bpm / (eff_bpm > 20.0f ? eff_bpm : 20.0f);
        int sw = clampi(static_cast<int>(bw * ratio), 40, 282);
        c.text(kFont10, bx, y_smp, "Your Repitched Soul Sample Length", p.ink_dim);
        c.fill(bx, y_smp + 14, sw, 16, locked ? p.green : p.accent);
        c.rect(bx, y_smp + 14, sw, 16, p.ink);
        // Vertical target lock guide line
        c.fill(bx + bw, y_grid + 12, 2, 62, p.green);
        return;
    }

    if (viz == ShaperViz::MixFix) {
        int r = clampi(ctx.state.mix_round, 0, 2);
        const MixRoundSpec& sp = kMixRounds[r];
        for (int i = 0; i < 3; ++i) {
            int tx = 14 + i * 99;
            bool sel = (i == r);
            bool fixed = (ctx.state.mix_passed & (1 << i)) != 0;
            uint32_t bg = fixed ? p.green : (sel ? p.card_hi : p.inset);
            uint32_t bd = sel ? p.accent : (fixed ? p.green : p.border);
            c.pill(kFont10, tx, y0 + 6, 94, 18, bg, bd, kMixRounds[i].tab,
                   fixed ? p.accent_ink : (sel ? p.ink : p.ink_dim));
        }

        c.text(kFont10, 14, y0 + 30, sp.problem, p.ink, 232);
        c.pill(kFont10, 238, y0 + 28, 68, 16, ctx.state.mix_hearing_pro ? p.sky : p.card_hi,
               ctx.state.mix_hearing_pro ? p.sky : p.border,
               ctx.state.mix_hearing_pro ? "PRO REF" : "YOUR MIX",
               ctx.state.mix_hearing_pro ? p.accent_ink : p.ink_dim);

        float cur_val = s.get_param_norm(sp.param);
        bool in_zone = (cur_val >= sp.zone_lo && cur_val <= sp.zone_hi);

        int bx = 18, by = y0 + 54, bw = 284, bh = 24;
        c.fill(bx, by, bw, bh, p.inset);
        int zx0 = bx + static_cast<int>(sp.zone_lo * bw);
        int zx1 = bx + static_cast<int>(sp.zone_hi * bw);
        c.fill_alpha(zx0, by + 1, zx1 - zx0, bh - 2, p.green, 72);
        c.rect(zx0, by + 1, zx1 - zx0, bh - 2, p.green);
        c.rect(bx, by, bw, bh, p.border);
        c.text_center(kFont10, (zx0 + zx1) / 2, by + 6, "SWEET SPOT", p.green);

        int nx = bx + clampi(static_cast<int>(cur_val * (bw - 6)), 0, bw - 6);
        c.fill(nx, by - 3, 6, bh + 6, ctx.state.mix_hearing_pro ? p.sky : (in_zone ? p.green : p.accent));
        c.rect(nx, by - 3, 6, bh + 6, p.ink);

        if (ctx.state.mix_hearing_pro) {
            c.text(kFont10, 18, y0 + 88, "Listening to Pro Fix reference (B2 returns to Yours)", p.sky);
        } else if (in_zone) {
            c.text(kFont11B, 18, y0 + 88, "Clean balance! Turn Wheel for next mix flaw", p.green);
        } else {
            c.text(kFont10, 18, y0 + 88, "Press PLAY & dial K1 into green zone (B2: Pro A/B)", p.ink_dim);
        }
        return;
    }

    if (viz == ShaperViz::ResampleLab) {
        c.text(kFont11B, 14, y0 + 5, "Pad 4: Rhodes Dm9 (1.4 Flatten)", p.ink, 206);
        char bdg[22];
        if (ctx.state.resample_count > 0) snprintf(bdg, sizeof(bdg), "FLATTENED x%d", ctx.state.resample_count);
        else str_copy(bdg, sizeof(bdg), "DRY + LIVE FX");
        c.pill(kFont10, 212, y0 + 4, 94, 15,
               ctx.state.resample_count > 0 ? p.green : p.card_hi,
               ctx.state.resample_count > 0 ? p.green : p.amber,
               bdg, ctx.state.resample_count > 0 ? p.accent_ink : p.amber);

        int wx = 14, wy = y0 + 24, ww = 292, wh = h - 44;
        c.fill(wx, wy, ww, wh, p.inset);
        c.rect(wx, wy, ww, wh, p.border);
        int mid_y = wy + wh / 2;
        c.fill(wx + 1, mid_y, ww - 2, 1, p.border);
        if (s.samples().is_loaded(31) && s.samples().slot(31).peaks.valid) {
            const WaveformPeaks& pk = s.samples().slot(31).peaks;
            int amp = (wh / 2) - 4;
            uint32_t wcol = (ctx.state.resample_count > 0) ? p.green : p.sky;
            for (int px = 0; px < ww - 4; ++px) {
                int bin = clampi((px * kPeakBins) / (ww - 4), 0, kPeakBins - 1);
                int hi = (pk.max_val[bin] * amp) / 127;
                int lo = (pk.min_val[bin] * amp) / 127;
                c.fill(wx + 2 + px, mid_y - hi, 1, (hi - lo) + 1, wcol);
            }
        }
        c.text(kFont10, 14, y0 + h - 15, "Tap Pad 4 | B2: Flatten FX into Wave | Wheel: Reset", p.ink_dim);
        return;
    }

    if (viz == ShaperViz::TempoGauge) {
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

        char bpm_str[20];
        snprintf(bpm_str, sizeof(bpm_str), "%d BPM", static_cast<int>(s.bpm() + 0.5f));
        c.text(kFont16, 18, y0 + 58, bpm_str, p.ink);
        c.text_right(kFont11B, 302, y0 + 64, tempo_genre_tag(s.bpm()), p.accent);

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

        int px = 16, py = y0 + 24, pw = 288, ph = h - 42;
        c.fill(px, py, pw, ph, p.inset);
        c.rect(px, py, pw, ph, p.border);

        int base_y = py + ph - 6;
        int unity_y = py + (ph * 42) / 100;
        c.fill(px + 1, unity_y, pw - 2, 1, p.border);

        // Exact Q matching DspEngine::compute_svf_coeffs (k = 1.85 - eff_reso * 1.55 -> Q = 1 / k!)
        float eff_reso = reso * clampf((0.99f - lpf) * 10.0f, 0.0f, 1.0f);
        float k_svf = clampf(1.85f - eff_reso * 1.55f, 0.22f, 2.0f);
        float q_val = 1.0f / k_svf;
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
            int cy = unity_y - static_cast<int>(db * (static_cast<float>(ph - 12) / 42.0f));
            cy = clampi(cy, py + 3, base_y);
            int cx = px + 2 + i;

            if (base_y > cy) c.fill_alpha(cx, cy, 2, base_y - cy, p.sky, 68);
            if (i > 0) c.draw_line(prev_x, prev_y, cx, cy, p.accent, 2);
            if (static_cast<float>(cy) < best_y) {
                best_y = static_cast<float>(cy);
                peak_x = cx;
                peak_y = cy;
            }
            prev_x = cx;
            prev_y = cy;
        }
        int cut_x = px + 2 + static_cast<int>((logf(fc_hz / 30.0f) / logf(20000.0f / 30.0f)) * (pw - 4));
        c.fill(clampi(cut_x, px + 2, px + pw - 3), py + 2, 1, ph - 4, p.amber);
        if (reso > 0.22f && lpf < 0.96f) c.fill_circle(peak_x, peak_y, 3, p.amber);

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

        for (int x = x_start; x <= x_end; ++x) {
            float env_y_frac = 0.0f;
            if (x <= x_peak) {
                env_y_frac = static_cast<float>(x - x_start) / static_cast<float>(x_peak - x_start > 0 ? x_peak - x_start : 1);
            } else {
                float t = static_cast<float>(x - x_peak) / static_cast<float>(x_end - x_peak > 0 ? x_end - x_peak : 1);
                env_y_frac = (1.0f - t) * (1.0f - t);
            }
            int yy = base_y - static_cast<int>(env_y_frac * (base_y - top_y));
            if (base_y > yy) c.fill_alpha(x, yy, 1, base_y - yy, p.green, 72);
        }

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

        float live_env = clampf(s.dsp().active_env_level(), 0.0f, 1.0f);
        int ey = base_y - static_cast<int>(live_env * (base_y - top_y));
        c.fill_circle(x_peak, ey, 4, p.ink);

        c.text(kFont10, px, y0 + h - 15, "Tap Pads 1-4 or Press PLAY to hear your shape", p.ink_dim);
        return;
    }

    // SpaceTail (2.3)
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
    int top_bar_y = py + 17;
    int max_bh = base_y - top_bar_y;

    int rev_w = static_cast<int>(rev_norm * (pw - 24));
    if (rev_w > 4) {
        c.fill_alpha(px + 12, top_bar_y, rev_w, max_bh, p.sky, static_cast<uint8_t>(24 + rev_norm * 68));
        c.rect(px + 12, top_bar_y, rev_w, max_bh, p.sky);
    }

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
    memset(out_rgb, 0, kNumPads * 3);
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

    if (viz == ShaperViz::WaveformTrim || viz == ShaperViz::PitchSync) {
        out_rgb[0][0] = 28; out_rgb[0][1] = 112; out_rgb[0][2] = 66;
        return;
    }

    if (viz == ShaperViz::ResampleLab) {
        out_rgb[0][0] = 60; out_rgb[0][1] = 24; out_rgb[0][2] = 16;
        out_rgb[1][0] = 64; out_rgb[1][1] = 44; out_rgb[1][2] = 12;
        out_rgb[2][0] = 20; out_rgb[2][1] = 56; out_rgb[2][2] = 36;
        bool flat = ctx.state.resample_count > 0;
        out_rgb[3][0] = flat ? 24 : 34; out_rgb[3][1] = flat ? 116 : 86; out_rgb[3][2] = flat ? 68 : 124;
        return;
    }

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
