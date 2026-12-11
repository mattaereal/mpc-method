// SPDX-License-Identifier: MIT
// Unit 3.4 Blind Ear Training Check widget (CompareQuiz):
// 3 real producer listening tests (MPC Swing, Low-Pass Tone, Echo & Reverb Space).
// Zero auto-pass on button mash: user auditions Clip A (P1) vs Clip B (P2), then commits with B3/P3!
#include "widgets.h"
#include "studio.h"

#include <stdio.h>

namespace mm {

namespace {

struct QuizRoundDef {
    const char* title;
    const char* question;
    const char* hint_wrong;
    const char* win_msg;
    bool default_correct_b;
};

constexpr QuizRoundDef kRounds[3] = {
    {
        "Round 1/3: MPC Swing",
        "Which clip has Swung 16th-note bounce?",
        "Listen to the offbeat hats pulling back, then try again!",
        "Spot on! Swung offbeats pull late into pocket.",
        true,
    },
    {
        "Round 2/3: Low-Pass Filter",
        "Which clip has the Low-Pass Filter closed (warm)?",
        "Listen for the softer, darker highs without bright sizzle.",
        "Great ear! Low-Pass rolls off bright upper highs.",
        false,
    },
    {
        "Round 3/3: Space (Echo & Reverb)",
        "Which clip has Dub Echo + Reverb room space?",
        "Listen to the tail after the snare & Rhodes hit!",
        "All 3 passed! Your producer ears are locked in.",
        true,
    },
};

void start_round_audio(WidgetContext& ctx) {
    Studio& s = ctx.studio;
    WidgetState& st = ctx.state;
    int r = clampi(st.quiz_round, 0, 2);
    bool target_active = (st.quiz_listening_b == st.quiz_correct_b);

    s.dsp().stop_all_voices();
    s.dsp().stop_demo();
    s.dsp().clear_fx_buffers();

    if (r == 0) {
        // Require BOTH Straight (26) and Swung (27) demo WAVs so A/B stay matched; keep playing=true for PLAY badge!
        int demo_slot = target_active ? 27 : 26;
        if (s.samples().is_loaded(26) && s.samples().is_loaded(27)) {
            s.reset_master_fx_neutral();
            s.set_playing(true, false);
            s.dsp().play_demo(demo_slot, true, 0.88f);
        } else {
            s.clear_active_sequence();
            s.apply_ascii_lane(0, "x..x....x.x....x");
            s.apply_ascii_lane(1, "....x.......x...");
            s.apply_ascii_lane(2, "x.o.x.oxx.o.x.ox");
            s.set_swing_pct(target_active ? 62.0f : 50.0f);
            s.reset_master_fx_neutral();
            s.set_playing(true, false);
        }
    } else if (r == 1) {
        // Round 2: Bright Open Synth Chord vs Warm 620 Hz Low-Pass Muffled!
        s.set_playing(true, false);
        s.set_synth_env(14.0f, 750.0f);
        s.set_master_fx_state(target_active ? 0.36f : 0.98f, target_active ? 0.28f : 0.10f,
                              0.0f, 0.14f, 0.0f);
        st.synth_loop_beat = 0.0f;
        st.last_synth_trig = -1;
    } else {
        // Round 3: Dry Close vs Dub Echo + Hall Reverb!
        s.set_playing(true, false);
        s.set_master_fx_state(0.95f, 0.12f, 0.0f,
                              target_active ? 0.62f : 0.0f,
                              target_active ? 0.62f : 0.0f);
        st.synth_loop_beat = 0.0f;
        st.last_synth_trig = -1;
    }
}

void setup_round(WidgetContext& ctx, int round_idx) {
    WidgetState& st = ctx.state;
    st.quiz_round = clampi(round_idx, 0, 2);
    st.quiz_listening_b = false;
    st.quiz_correct_b = kRounds[st.quiz_round].default_correct_b;
    st.quiz_tries = 0;
    st.quiz_answered_wrong = false;
    str_copy(st.quiz_feedback, sizeof(st.quiz_feedback), "Tap P1 (A) or P2 (B) to compare, then Lock In!");
    start_round_audio(ctx);
}

void commit_answer(WidgetContext& ctx) {
    Studio& s = ctx.studio;
    WidgetState& st = ctx.state;
    if (st.goal_met) {
        s.advance_lesson();
        return;
    }

    int r = clampi(st.quiz_round, 0, 2);
    bool correct = (st.quiz_listening_b == st.quiz_correct_b);
    st.quiz_tries++;

    if (correct) {
        st.quiz_passed++;
        st.quiz_answered_wrong = false;
        str_copy(st.quiz_feedback, sizeof(st.quiz_feedback), kRounds[r].win_msg);
        s.show_toast(kRounds[r].win_msg, 1.8f);
        s.dsp().trigger_click(true, 0.32f);
        if (st.quiz_round + 1 < 3) {
            setup_round(ctx, st.quiz_round + 1);
            s.show_toast(kRounds[r].win_msg, 1.6f);
        } else {
            st.goal_met = true;
            s.dsp().stop_demo();
            s.set_playing(false);
            s.mark_current_lesson_completed();
        }
    } else {
        st.quiz_answered_wrong = true;
        str_copy(st.quiz_feedback, sizeof(st.quiz_feedback), kRounds[r].hint_wrong);
        s.show_toast("Not quite - switch A/B and listen again!", 1.5f);
        s.dsp().trigger_click(false, 0.25f);
    }
}

} // namespace

void CompareQuizWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.studio.set_recording(false);
    setup_round(ctx, 0);
}

void CompareQuizWidget::on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) {
    (void)velocity;
    if (!pressed) return;
    if (pad == 0) {
        ctx.state.quiz_listening_b = false;
        ctx.studio.set_pad_flash(0, 1.0f);
        start_round_audio(ctx);
    } else if (pad == 1) {
        ctx.state.quiz_listening_b = true;
        ctx.studio.set_pad_flash(1, 1.0f);
        start_round_audio(ctx);
    } else if (pad == 2) {
        ctx.studio.set_pad_flash(2, 1.0f);
        commit_answer(ctx);
    } else {
        ctx.studio.show_toast("P1 = Clip A, P2 = Clip B, P3/B3 = Lock In", 1.3f);
    }
}

void CompareQuizWidget::on_button(WidgetContext& ctx, Button btn, bool pressed) {
    if (!pressed) return;
    if (btn == Button::B2) {
        ctx.state.quiz_listening_b = !ctx.state.quiz_listening_b;
        ctx.studio.set_pad_flash(ctx.state.quiz_listening_b ? 1 : 0, 1.0f);
        start_round_audio(ctx);
    } else if (btn == Button::B3) {
        commit_answer(ctx);
    } else if (btn == Button::Play) {
        if (ctx.studio.is_playing()) {
            ctx.studio.dsp().stop_demo();
            ctx.studio.dsp().stop_all_voices();
            ctx.studio.set_playing(false);
        } else {
            start_round_audio(ctx);
        }
    } else if (btn == Button::Stop) {
        ctx.studio.dsp().stop_demo();
        ctx.studio.dsp().stop_all_voices();
        ctx.studio.set_playing(false);
    }
}

void CompareQuizWidget::on_param_changed(WidgetContext& ctx, KnobParam param, float norm) {
    (void)ctx; (void)param; (void)norm;
}

void CompareQuizWidget::on_encoder(WidgetContext& ctx, int delta) {
    (void)delta;
    ctx.state.quiz_listening_b = !ctx.state.quiz_listening_b;
    start_round_audio(ctx);
}

void CompareQuizWidget::on_tick(WidgetContext& ctx, float dt) {
    if (!ctx.studio.is_playing()) return;
    int r = clampi(ctx.state.quiz_round, 0, 2);
    if (r == 0) return; // Round 1 uses demo WAV or sequencer

    float bps = ctx.studio.bpm() / 60.0f;
    ctx.state.synth_loop_beat += dt * bps;
    if (ctx.state.synth_loop_beat >= 8.0f) {
        ctx.state.synth_loop_beat -= 8.0f;
        ctx.state.last_synth_trig = -1;
    }
    int slot2 = static_cast<int>(floorf(ctx.state.synth_loop_beat / 2.0f));
    if (slot2 != ctx.state.last_synth_trig && slot2 >= 0 && slot2 < 4) {
        ctx.state.last_synth_trig = slot2;
        if (r == 1) {
            ctx.studio.trigger_synth_chord(slot2, SynthWave::Saw, 0.88f, false, -1);
        } else {
            if (slot2 == 0) {
                ctx.studio.trigger_slot_direct(12, 108, -1);
                ctx.studio.trigger_slot_direct(0, 100, -1);
            } else if (slot2 == 2) {
                ctx.studio.trigger_slot_direct(1, 110, -1);
                ctx.studio.trigger_slot_direct(13, 96, -1);
            }
        }
    }
}

void CompareQuizWidget::render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const {
    const WidgetState& st = ctx.state;
    int r = clampi(st.quiz_round, 0, 2);
    int y = body.y + 4;

    // Header progress card
    c.fill(8, y, 304, 42, p.card);
    c.rect(8, y, 304, 42, st.goal_met ? p.green : p.border);
    c.text(kFont11B, 16, y + 4, kRounds[r].title, p.accent);
    // 3 progress dots on right
    for (int i = 0; i < 3; ++i) {
        int dx = 258 + i * 16;
        uint32_t dc = (i < st.quiz_passed) ? p.green : (i == r ? p.amber : p.inset);
        c.fill_circle(dx, y + 11, 5, dc);
        c.draw_circle(dx, y + 11, 5, p.border);
    }
    c.text(kFont10, 16, y + 23, kRounds[r].question, p.ink, 304);

    // Big side-by-side Clip A vs Clip B cards
    int cy = y + 48;
    int ch = 64;
    bool sel_b = st.quiz_listening_b;

    // Card A
    c.fill(8, cy, 148, ch, !sel_b ? p.card_hi : p.card);
    c.rect(8, cy, 148, ch, !sel_b ? p.sky : p.border);
    if (!sel_b) c.rect(9, cy + 1, 146, ch - 2, p.sky);
    c.text_center(kFont16, 82, cy + 8, "CLIP A", !sel_b ? p.sky : p.ink_dim);
    c.text_center(kFont10, 82, cy + 32, !sel_b ? "NOW PLAYING (Pad 1)" : "Tap Pad 1 to hear",
                  !sel_b ? p.ink : p.ink_dim);
    if (!sel_b) c.pill(kFont10, 44, cy + 46, 76, 14, p.sky, p.sky, "SELECTED", p.accent_ink);

    // Card B
    c.fill(164, cy, 148, ch, sel_b ? p.card_hi : p.card);
    c.rect(164, cy, 148, ch, sel_b ? p.amber : p.border);
    if (sel_b) c.rect(165, cy + 1, 146, ch - 2, p.amber);
    c.text_center(kFont16, 238, cy + 8, "CLIP B", sel_b ? p.amber : p.ink_dim);
    c.text_center(kFont10, 238, cy + 32, sel_b ? "NOW PLAYING (Pad 2)" : "Tap Pad 2 to hear",
                  sel_b ? p.ink : p.ink_dim);
    if (sel_b) c.pill(kFont10, 200, cy + 46, 76, 14, p.amber, p.amber, "SELECTED", p.accent_ink);

    // Coaching / Feedback strip
    int fy = cy + ch + 6;
    int fh = body.y + body.h - fy - 4;
    if (fh >= 24) {
        c.fill(8, fy, 304, fh, p.card);
        c.rect(8, fy, 304, fh, st.goal_met ? p.green : (st.quiz_answered_wrong ? p.amber : p.border));
        c.draw_wrapped(kFont10, 14, fy + 4, 292, fy + fh - 2, st.quiz_feedback,
                       st.goal_met ? p.green : (st.quiz_answered_wrong ? p.amber : p.ink_dim), 0, 1);
    }
}

void CompareQuizWidget::get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3);
    bool b = ctx.state.quiz_listening_b;
    // Pad 1 = Sky Blue (Clip A), Pad 2 = Amber (Clip B), Pad 3 = Emerald Green (Lock In!)
    out_rgb[0][0] = b ? 14 : 32;  out_rgb[0][1] = b ? 30 : 96;  out_rgb[0][2] = b ? 46 : 126;
    out_rgb[1][0] = b ? 124 : 44; out_rgb[1][1] = b ? 84 : 28;  out_rgb[1][2] = b ? 18 : 6;
    out_rgb[2][0] = 22;           out_rgb[2][1] = 108;          out_rgb[2][2] = 62;
}

void CompareQuizWidget::get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    memset(out_btn, 0, static_cast<int>(Button::Count));
    out_btn[static_cast<int>(Button::Play)] = ctx.studio.is_playing() ? 255 : 65;
    out_btn[static_cast<int>(Button::Stop)] = ctx.studio.is_playing() ? 130 : 30;
}

} // namespace mm
