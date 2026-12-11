// SPDX-License-Identifier: MIT
// Comprehensive native C++17 test suite for MPC Method OS (v0.2.0 Ableton-meets-MPC):
// 1. Stereo SampleStore (24-bit WAVE_FORMAT_EXTENSIBLE 48k->44.1k sinc resample & leak-free swap)
// 2. DspEngine transparency (60Hz sine THD < 0.05%, isolated demo, PolyBLEP synth + ReleaseVoice + SVF)
// 3. 24-voice worst-case stereo + per-pad SVF + reverb + delay 60s CPU benchmark (<25% real-time)
// 4. Ableton-style progressive lessons: Zero-jargon ChromeSpec, dark unused buttons/pads,
//    Option 1 1-Beat-per-Row StepGrid (4/8/16 + Swing), SoundShaper (Tempo/Filter/Envelope/Space),
//    WhyCard + Topics + Settings (Dark/Light, Normal/Large/XL font), Playground Step Cursor ERASE,
//    Knob Pickup soft-takeover, .mpm Project Save/Reload, and Offline WAV Mixdown!

#include "../src/core/studio.h"
#include "../src/core/ui_paper.h"
#include "../src/core/math_util.h"

#include <chrono>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

namespace {

void wr16(uint8_t* p, uint16_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
void wr32(uint8_t* p, uint32_t v) {
    p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = (v >> 24) & 0xFF;
}

std::vector<uint8_t> make_extensible_24bit_48k_stereo_wav(uint32_t frames) {
    uint32_t data_bytes = frames * 2u * 3u;
    std::vector<uint8_t> buf(12 + 8 + 40 + 8 + data_bytes, 0);
    memcpy(buf.data(), "RIFF", 4);
    wr32(buf.data() + 4, static_cast<uint32_t>(buf.size() - 8));
    memcpy(buf.data() + 8, "WAVEfmt ", 8);
    wr32(buf.data() + 16, 40);
    wr16(buf.data() + 20, 0xFFFE);
    wr16(buf.data() + 22, 2);
    wr32(buf.data() + 24, 48000);
    wr32(buf.data() + 28, 48000 * 6);
    wr16(buf.data() + 32, 6);
    wr16(buf.data() + 34, 24);
    wr16(buf.data() + 36, 22);
    wr16(buf.data() + 38, 24);
    wr32(buf.data() + 40, 3);
    wr16(buf.data() + 44, 1);
    memcpy(buf.data() + 60, "data", 4);
    wr32(buf.data() + 64, data_bytes);
    uint8_t* dst = buf.data() + 68;
    for (uint32_t i = 0; i < frames; ++i) {
        float fl = sinf(2.0f * mm::kPi * 440.0f * i / 48000.0f) * 0.5f;
        float fr = sinf(2.0f * mm::kPi * 660.0f * i / 48000.0f) * 0.5f;
        int32_t il = static_cast<int32_t>(fl * 8388607.0f);
        int32_t ir = static_cast<int32_t>(fr * 8388607.0f);
        dst[i * 6 + 0] = il & 0xFF; dst[i * 6 + 1] = (il >> 8) & 0xFF; dst[i * 6 + 2] = (il >> 16) & 0xFF;
        dst[i * 6 + 3] = ir & 0xFF; dst[i * 6 + 4] = (ir >> 8) & 0xFF; dst[i * 6 + 5] = (ir >> 16) & 0xFF;
    }
    return buf;
}

int test_sample_store_formats_and_memory() {
    mm::SampleStore store;
    auto w24 = make_extensible_24bit_48k_stereo_wav(4800);
    CHECK(store.load_wav_memory(0, w24.data(), w24.size()));
    CHECK(store.is_loaded(0));
    CHECK(store.slot(0).channels == 2);
    CHECK(store.slot(0).frames >= 4380 && store.slot(0).frames <= 4420);
    CHECK(store.slot(0).peaks.valid);

    size_t ram1 = store.total_ram_bytes();
    CHECK(ram1 > 10000);
    for (int i = 0; i < 40; ++i) {
        CHECK(store.load_wav_memory(0, w24.data(), w24.size()));
    }
    CHECK(store.total_ram_bytes() == ram1);
    store.unload_slot(0);
    CHECK(store.total_ram_bytes() == 0);

    puts("[PASS] Stereo SampleStore: 24-bit WAVE_FORMAT_EXTENSIBLE 48k->44.1k sinc resample & leak-free swap");
    return 0;
}

int test_dsp_thd_polyblep_and_release() {
    mm::SampleStore store;
    mm::DspEngine dsp;
    dsp.init(&store);
    dsp.set_master_volume(1.0f);
    dsp.set_master_fx(1.0f, 0.14f, 0.0f, 0.0f, 0.0f, 90.0f);

    const uint32_t n = 44100;
    std::vector<int16_t> sine(n);
    for (uint32_t i = 0; i < n; ++i) {
        sine[i] = static_cast<int16_t>(sinf(mm::kTwoPi * 60.0f * i / 44100.0f) * 0.65f * 32767.0f);
    }
    CHECK(store.load_pcm(0, sine.data(), n, 1));
    CHECK(store.load_pcm(24, sine.data(), n, 1));

    dsp.trigger_raw(0, 1.0f, 1.0f, 0.0f, -1, 1, 1.0f, 0, 0);
    float ol[256], orr[256];
    for (int b = 0; b < 20; ++b) dsp.render_f32(ol, orr, 256);

    std::vector<float> win;
    while (win.size() < 4410) {
        dsp.render_f32(ol, orr, 256);
        for (int i = 0; i < 256 && win.size() < 4410; ++i) {
            CHECK(isfinite(ol[i]) && isfinite(orr[i]));
            win.push_back(ol[i]);
        }
    }

    auto dft_mag = [&](int harm) {
        double re = 0.0, im = 0.0;
        double f = 60.0 * harm;
        for (size_t i = 0; i < win.size(); ++i) {
            double ang = mm::kTwoPi * f * static_cast<double>(i) / 44100.0;
            re += win[i] * cos(ang);
            im -= win[i] * sin(ang);
        }
        return 2.0 * sqrt(re * re + im * im) / static_cast<double>(win.size());
    };
    double h1 = dft_mag(1), h2 = dft_mag(2), h3 = dft_mag(3);
    double thd_pct = (h1 > 1e-6) ? (100.0 * sqrt(h2 * h2 + h3 * h3) / h1) : 99.0;
    CHECK(h1 > 0.30);
    CHECK(thd_pct < 0.05);

    // Test built-in PolyBLEP Saw Synth + Sustain + ReleaseVoice + live telemetry!
    dsp.stop_all_voices();
    for (int b = 0; b < 20; ++b) dsp.render_f32(ol, orr, 256);
    dsp.trigger_synth(220.0f, mm::SynthWave::Saw, 0.9f, 0.7f, 0.0f, -1, 42,
                      10.0f, 200.0f, 0.65f, 40.0f, 1.0f, 0.14f, true);
    double synth_e = 0.0;
    for (int b = 0; b < 30; ++b) {
        dsp.render_f32(ol, orr, 256);
        for (int i = 0; i < 256; ++i) {
            CHECK(isfinite(ol[i]) && isfinite(orr[i]));
            synth_e += ol[i] * ol[i] + orr[i] * orr[i];
        }
    }
    CHECK(synth_e > 5.0);
    CHECK(dsp.active_env_level() > 0.2f);

    // Release tag 42 -> must smoothly decay to silence!
    dsp.release_tag(42);
    for (int b = 0; b < 40; ++b) dsp.render_f32(ol, orr, 256);
    CHECK(dsp.active_env_level() < 0.05f);

    printf("[PASS] DspEngine purity: 60Hz THD=%.4f%% + PolyBLEP Saw synth & ReleaseVoice ADSR\n", thd_pct);
    return 0;
}

int test_dsp_24_voice_cpu_benchmark() {
    mm::SampleStore store;
    mm::DspEngine dsp;
    dsp.init(&store);

    const uint32_t n = 44100 * 2;
    std::vector<int16_t> st(n * 2);
    for (uint32_t i = 0; i < n; ++i) {
        float l = sinf(mm::kTwoPi * 220.0f * i / 44100.0f) * 0.25f;
        float r = sinf(mm::kTwoPi * 330.0f * i / 44100.0f) * 0.25f;
        st[i * 2 + 0] = static_cast<int16_t>(l * 32767.0f);
        st[i * 2 + 1] = static_cast<int16_t>(r * 32767.0f);
    }
    CHECK(store.load_pcm(0, st.data(), n, 2));
    dsp.set_master_fx(0.75f, 0.35f, 0.15f, 0.35f, 0.25f, 118.0f);

    mm::PadParams pp = {};
    pp.level = 0.20f;
    pp.tune_semi = 3.5f;
    pp.lpf_norm = 0.62f;
    pp.hpf_norm = 0.18f;
    pp.mute_group = -1;
    pp.track_idx = 1;

    constexpr int kTotalSec = 60;
    constexpr int kBlocks = (44100 * kTotalSec) / 128;
    float ol[128], orr[128];

    auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < kBlocks; ++b) {
        if ((b % 300) == 0) {
            for (int v = 0; v < mm::kMaxVoices; ++v) dsp.trigger_pad(0, pp, 0.85f);
        }
        dsp.render_f32(ol, orr, 128);
        CHECK(isfinite(ol[0]) && fabsf(ol[0]) <= 1.0f);
    }
    auto t1 = std::chrono::steady_clock::now();
    double elapsed_s = std::chrono::duration<double>(t1 - t0).count();
    double rt_pct = (elapsed_s / static_cast<double>(kTotalSec)) * 100.0;
    CHECK(rt_pct < 25.0);
    printf("[PASS] DSP 24-voice stereo worst-case 60s render: %.2fs (%.2f%% real-time, budget <25%%)\n",
           elapsed_s, rt_pct);
    return 0;
}

int test_ableton_lessons_and_playground() {
    static mm::Studio st;
    static uint32_t fb[mm::kScreenW * mm::kScreenH];
    uint8_t pad_leds[mm::kNumPads][3];
    uint8_t btn_leds[static_cast<int>(mm::Button::Count)];

    st.init();
    CHECK(st.load_course_from_dir("courses/01-mpc-fundamentals"));
    CHECK(st.samples().is_loaded(0));  // Real acoustic kick
    CHECK(st.samples().is_loaded(3));  // Real 1977 Fender Rhodes Dm9

    // -------------------------------------------------------------------------
    // BootSplash (Lotus loader) -> Welcome ("Never show again") -> Lesson 1.1!
    // -------------------------------------------------------------------------
    CHECK(st.view() == mm::ViewMode::BootSplash);
    for (int i = 0; i < 15; ++i) st.tick(0.05f);
    mm::render_studio_frame(st, fb); // Renders blooming Lotus splash!
    for (int i = 0; i < 25; ++i) st.tick(0.05f); // Boot completes (>1.65s) -> first-time Welcome screen!
    CHECK(st.view() == mm::ViewMode::Welcome);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::B2, true); // Toggle "[x] Hide Intro"
    CHECK(st.profile().intro_dismissed == 1);
    st.on_button(mm::Button::B3, true); // Start 1.1!

    // -------------------------------------------------------------------------
    // Lesson 1.1: Meet the Sounds — ZERO jargon, 0 knobs, dark unused buttons & pads!
    // -------------------------------------------------------------------------
    CHECK(st.view() == mm::ViewMode::Lesson);
    CHECK(st.theme() == mm::UiTheme::StudioSlate);
    CHECK(st.font_size() == mm::FontSize::Large);
    CHECK(st.lesson_idx() == 0);
    {
        mm::ChromeSpec ch;
        st.active_chrome(ch);
        CHECK(ch.knob_count == 0);
        CHECK((ch.top_badges & mm::kTopBpm) == 0);
        CHECK((ch.top_badges & mm::kTopQuantize) == 0);
        CHECK((ch.top_badges & mm::kTopSwing) == 0);
    }
    st.get_pad_leds_127(pad_leds);
    CHECK(pad_leds[0][0] > 0); // P1 Kick lit
    CHECK(pad_leds[3][2] > 0); // P4 Rhodes lit
    for (int p = 4; p < 16; ++p) {
        CHECK(pad_leds[p][0] == 0 && pad_leds[p][1] == 0 && pad_leds[p][2] == 0); // P5..P16 100% OFF!
    }
    st.get_button_leds(btn_leds);
    CHECK(btn_leds[static_cast<int>(mm::Button::SeqRecord)] == 0);
    CHECK(btn_leds[static_cast<int>(mm::Button::Erase)] == 0);
    CHECK(btn_leds[static_cast<int>(mm::Button::Mute)] == 0);
    mm::render_studio_frame(st, fb);

    // Tap all 4 kit pads -> completes Lesson 1.1!
    for (int p = 0; p < 4; ++p) st.on_pad(p, 110, true);
    CHECK(st.widget_state().goal_met);
    CHECK((st.profile().completed_mask & (1u << 0)) != 0);

    // Open WhyCard via WheelPush and toggle Font Size via B2!
    st.on_button(mm::Button::WheelPush, true);
    CHECK(st.view() == mm::ViewMode::WhyCard);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::B2, true); // Large -> XL (16px)
    CHECK(st.font_size() == mm::FontSize::ExtraLarge);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::B2, true); // XL -> Normal
    st.on_button(mm::Button::B2, true); // Normal -> Large
    st.on_button(mm::Button::B3, true); // Back to Lesson
    CHECK(st.view() == mm::ViewMode::Lesson);

    // -------------------------------------------------------------------------
    // Lesson 1.2: The Kick Pulse (Option 1: 1 Beat per Row -> ONLY Col 0 lit!)
    // -------------------------------------------------------------------------
    st.on_button(mm::Button::B3, true); // Next -> 1.2
    CHECK(st.lesson_idx() == 1);
    st.get_pad_leds_127(pad_leds);
    // Col 0 = P13 (12), P9 (8), P5 (4), P1 (0). Non-Col-0 pads MUST be OFF!
    CHECK(pad_leds[12][0] > 0);
    CHECK(pad_leds[13][0] == 0 && pad_leds[13][1] == 0 && pad_leds[13][2] == 0);
    CHECK(pad_leds[1][0] == 0 && pad_leds[1][1] == 0 && pad_leds[1][2] == 0);
    // Tap P9 (pad 8 = Beat 2 = step 4) and P1 (pad 0 = Beat 4 = step 12) -> Four-on-the-Floor!
    st.on_pad(8, 110, true);
    st.on_pad(0, 110, true);
    CHECK(st.has_step_for_slot(0, 0));
    CHECK(st.has_step_for_slot(4, 0));
    CHECK(st.has_step_for_slot(8, 0));
    CHECK(st.has_step_for_slot(12, 0));
    CHECK(st.is_playing());
    CHECK(st.widget_state().goal_met);
    mm::render_studio_frame(st, fb);

    // -------------------------------------------------------------------------
    // Lesson 1.3: Backbeat Snare (Carries Kick forward! Snare on Rows 2 & 4!)
    // -------------------------------------------------------------------------
    st.on_button(mm::Button::B3, true); // Next -> 1.3
    CHECK(st.lesson_idx() == 2);
    CHECK(st.has_step_for_slot(0, 0));  // Kick carried forward!
    CHECK(st.widget_state().active_lane == 1); // Starts on Snare!
    st.on_pad(8, 115, true); // Row 2 Col 0 (P9) = Beat 2 Snare (step 4)
    st.on_pad(0, 115, true); // Row 4 Col 0 (P1) = Beat 4 Snare (step 12)
    CHECK(st.has_step_for_slot(4, 1));
    CHECK(st.has_step_for_slot(12, 1));
    CHECK(st.widget_state().goal_met);
    mm::render_studio_frame(st, fb);

    // -------------------------------------------------------------------------
    // Lesson 1.4: Hi-Hats & Genres (Subdiv 8 -> Cols 0 & 2 lit, B2 Genre recipes!)
    // -------------------------------------------------------------------------
    st.on_button(mm::Button::B3, true); // Next -> 1.4
    CHECK(st.lesson_idx() == 3);
    st.on_button(mm::Button::B2, true); // Load Boom-Bap genre preset!
    CHECK(st.widget_state().goal_met);
    mm::render_studio_frame(st, fb);

    // -------------------------------------------------------------------------
    // Lesson 1.5: Tempo (BPM) — First time BPM appears, Wheel & K1 instant change!
    // -------------------------------------------------------------------------
    st.on_button(mm::Button::B3, true); // Next -> 1.5
    CHECK(st.lesson_idx() == 4);
    {
        mm::ChromeSpec ch;
        st.active_chrome(ch);
        CHECK((ch.top_badges & mm::kTopBpm) != 0);
        CHECK(ch.knob_count == 1);
    }
    float b0 = st.bpm();
    st.on_button(mm::Button::B2, true); // First B2 -> 124 House!
    CHECK(st.bpm() >= 120.0f && st.bpm() != b0);
    st.on_encoder(1); // Wheel cycles genre speed preset (165 DnB)!
    CHECK(st.bpm() >= 160.0f);
    st.on_knob(mm::Knob::K1, 40); // K1 directly controls Tempo smoothly!
    CHECK(st.bpm() < 120.0f);
    CHECK(st.widget_state().goal_met);
    mm::render_studio_frame(st, fb);

    // -------------------------------------------------------------------------
    // Lesson 1.6: 16th Bounce & Swing (Wheel switches lanes! K1 dials Swing!)
    // -------------------------------------------------------------------------
    st.on_button(mm::Button::B3, true); // Next -> 1.6
    CHECK(st.lesson_idx() == 5);
    int ln0 = st.widget_state().active_lane;
    st.on_encoder(1); // Wheel MUST switch drum lane in 1.6 too!
    CHECK(st.widget_state().active_lane != ln0);
    st.on_knob(mm::Knob::K1, 80); // K1 dials Swing smoothly!
    CHECK(st.swing_pct() >= 58.0f);
    CHECK(st.widget_state().goal_met);
    mm::render_studio_frame(st, fb);

    // -------------------------------------------------------------------------
    // Lesson 1.7: Play It Live & Snap (Live SEQ REC + Quantize)
    // -------------------------------------------------------------------------
    st.on_button(mm::Button::B3, true); // Next -> 1.7
    CHECK(st.lesson_idx() == 6);
    CHECK(!st.has_recorded_notes());
    CHECK(st.swing_pct() == 50.0f);
    st.on_button(mm::Button::Shift, true);
    st.on_pad(3, 100, true); // SHIFT + P4 Count-In OFF
    st.on_button(mm::Button::Shift, false);
    st.on_button(mm::Button::SeqRecord, true);
    CHECK(st.is_playing() && st.is_recording());
    for (int i = 0; i < 4; ++i) {
        st.tick(0.16f);
        st.on_pad(i & 1, 112, true);
    }
    CHECK(st.widget_state().goal_met);
    mm::render_studio_frame(st, fb);

    // -------------------------------------------------------------------------
    // Unit 2: Shape Sound (2.1 Filter, 2.2 Envelope, 2.3 Space — K1/K2 knobs, Wheel=Presets!)
    // -------------------------------------------------------------------------
    st.on_button(mm::Button::B3, true); // 2.1 Low-Pass Filter
    CHECK(st.lesson_idx() == 7);
    st.on_encoder(1); // Wheel switches Saw -> Square sound!
    CHECK(st.widget_state().sound_source_idx == 1);
    st.on_knob(mm::Knob::K1, 44); // K1 sweeps Cutoff down!
    CHECK(st.master_lpf() < 0.50f);
    CHECK(st.widget_state().goal_met);
    st.tick(0.05f);
    mm::render_studio_frame(st, fb);

    st.on_button(mm::Button::B3, true); // 2.2 Attack & Decay Envelope
    CHECK(st.lesson_idx() == 8);
    st.on_knob(mm::Knob::K1, 90); // K1 raises Attack!
    CHECK(st.synth_attack_ms() > 200.0f);
    CHECK(st.widget_state().goal_met);
    st.on_pad(0, 108, true);
    st.tick(0.05f);
    mm::render_studio_frame(st, fb);

    st.on_button(mm::Button::B3, true); // 2.3 Space: Reverb & Echo
    CHECK(st.lesson_idx() == 9);
    st.on_knob(mm::Knob::K1, 95); // K1 raises Delay Echo!
    CHECK(st.widget_state().goal_met);
    st.tick(0.05f);
    mm::render_studio_frame(st, fb);

    // -------------------------------------------------------------------------
    // MPC Playground (Visible 4-Track Presets, Step Cursor ERASE, SHIFT+P14, .mpm & WAV!)
    // -------------------------------------------------------------------------
    st.on_button(mm::Button::B3, true); // -> Lesson 10: MPC Playground
    CHECK(st.lesson_idx() == 10);
    CHECK(st.active_lesson().widget == mm::WidgetKind::Playground);
    st.on_button(mm::Button::B2, true); // Load Neo-Soul 90 4-track visible preset!
    CHECK(st.active_seq().tracks[1][0].pad_mask != 0); // Chords visibly populated in Track 1!
    CHECK(st.active_seq().tracks[2][0].pad_mask != 0); // Bass visibly populated in Track 2!

    // Put a Kick on step 0 and Snare on step 4, verify Step Cursor ERASE deletes step 4 ONLY!
    st.set_playing(false);
    st.clear_active_sequence();
    st.apply_ascii_lane(0, "x.......x.......");
    st.apply_ascii_lane(1, "....x.......x...");
    CHECK(st.has_step_for_slot(0, 0));
    CHECK(st.has_step_for_slot(4, 1));
    for (int k = 0; k < 4; ++k) {
        st.on_button(mm::Button::Plus, true);
        st.on_button(mm::Button::Plus, false);
    }
    CHECK(st.edit_step() == 4);
    st.on_button(mm::Button::Erase, true);
    st.on_button(mm::Button::Erase, false);
    CHECK(!st.has_step_for_slot(4, 1)); // Erased exact step we stood on!
    CHECK(st.has_step_for_slot(0, 0));  // Other steps untouched!
    // SHIFT + (-) restores cleanly!
    st.on_button(mm::Button::Shift, true);
    st.on_button(mm::Button::Minus, true);
    st.on_button(mm::Button::Shift, false);
    CHECK(st.has_step_for_slot(4, 1));

    // Official SHIFT+P14 Time Correct + Knob Pickup soft-takeover on K3 Swing!
    st.set_swing_pct(50.0f);
    st.on_button(mm::Button::Shift, true);
    st.on_pad(13, 100, true);
    st.on_button(mm::Button::Shift, false);
    CHECK(st.console_mode() == mm::ConsoleMode::TimeCorrect);
    CHECK(!st.knob_pickup(2).hooked);
    st.on_knob(mm::Knob::K3, 100); // Away from target -> MUST NOT jump!
    CHECK(st.swing_pct() == 50.0f);
    st.on_knob(mm::Knob::K3, 0);   // Catch target -> hooks!
    CHECK(st.knob_pickup(2).hooked);
    st.on_knob(mm::Knob::K3, 72);  // Smoothly dials Swing!
    CHECK(st.swing_pct() >= 58.0f);
    mm::render_studio_frame(st, fb);

    // Render Sample, Mute, GrooveCheck, Topics, Settings (WarmPaper + XL), PowerMenu!
    st.on_button(mm::Button::Sample, true);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::Mute, true);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::B3, true); // GrooveCheck
    CHECK(st.view() == mm::ViewMode::GrooveCheck);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::B1, true); // Back to Playground
    st.on_button(mm::Button::B1, true); // Seq
    st.on_button(mm::Button::B1, true); // Topics
    CHECK(st.view() == mm::ViewMode::Topics);
    st.on_encoder(-2); // Highlight an earlier lesson in Topics
    int sel_topic = st.topics_cursor();
    st.on_button(mm::Button::B2, true); // Read Why -> opens selected topic's Why card!
    CHECK(st.view() == mm::ViewMode::WhyCard);
    CHECK(st.why_lesson_idx() == sel_topic);
    st.on_button(mm::Button::B1, true); // Back to Topics
    CHECK(st.view() == mm::ViewMode::Topics);
    mm::render_studio_frame(st, fb);

    // SHIFT + P16 opens Settings directly from Topics!
    st.on_button(mm::Button::Shift, true);
    st.on_pad(15, 100, true);
    st.on_button(mm::Button::Shift, false);
    CHECK(st.view() == mm::ViewMode::Settings);
    st.on_button(mm::Button::B3, true); // Toggle WarmPaper
    CHECK(st.theme() == mm::UiTheme::WarmPaper);
    st.on_encoder(1); // Font Size
    st.on_button(mm::Button::B3, true); // Large -> XL
    CHECK(st.font_size() == mm::FontSize::ExtraLarge);
    mm::render_studio_frame(st, fb);

    st.on_button(mm::Button::Power, true);
    CHECK(st.view() == mm::ViewMode::PowerMenu);
    mm::render_studio_frame(st, fb);

    // .mpm Save/Reload + Offline WAV Mixdown + profile.json roundtrip
    CHECK(st.save_active_project("/tmp/mm_test_beat.mpm"));
    CHECK(st.export_mix_wav("/tmp/mm_test_mix.wav"));

    mm::Studio st2;
    st2.init();
    CHECK(st2.load_active_project("/tmp/mm_test_beat.mpm"));
    CHECK(fabsf(st2.swing_pct() - st.swing_pct()) < 0.1f);
    CHECK(st2.has_step_for_slot(0, 0));

    char pbuf[512];
    size_t pn = st.export_profile_json(pbuf, sizeof(pbuf));
    CHECK(pn > 10);
    CHECK(st2.load_profile_json(pbuf, pn));
    CHECK(st2.profile().completed_mask == st.profile().completed_mask);
    CHECK(st2.profile().intro_dismissed == 1);
    CHECK(st2.theme() == mm::UiTheme::WarmPaper);
    CHECK(st2.font_size() == mm::FontSize::ExtraLarge);

    puts("[PASS] Ableton-style v0.2.0: 10 interactive lessons, Zero-Jargon ChromeSpec, Option 1 StepGrid, SoundShaper, Playground, .mpm & WAV!");
    return 0;
}

} // namespace

int main() {
    if (test_sample_store_formats_and_memory() != 0) return 1;
    if (test_dsp_thd_polyblep_and_release() != 0) return 1;
    if (test_dsp_24_voice_cpu_benchmark() != 0) return 1;
    if (test_ableton_lessons_and_playground() != 0) return 1;
    puts("ALL MPC METHOD v0.2.0 TESTS PASSED!");
    return 0;
}
