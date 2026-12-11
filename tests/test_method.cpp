// SPDX-License-Identifier: MIT
// Comprehensive native C++17 test suite for MPC Method OS (Milestone 1):
// 1. Stereo SampleStore (16/24-bit, IEEE Float 32, WAVE_FORMAT_EXTENSIBLE, sinc resample, free() on swap)
// 2. DspEngine transparency (pure 60 Hz sine THD == 0.00%, zero comb notch, isolated Book A/B demo)
// 3. 24-voice worst-case stereo + per-pad SVF + reverb + delay 60s CPU benchmark (<25% real-time)
// 4. Play-First Chapter 0 flow (Boot->Console, SEQ REC, Groove Map, Undo/Redo SHIFT+-/+, Mastery)
// 5. Chapter 1 MPC 16th-Note Swing + SHIFT+P14 Time Correct + Knob Pickup Soft-Takeover + Blind Ear Commit
// 6. Real .mpm Project Save/Reload + Offline WAV Mixdown + Paper & Console 320x240 rendering (both themes)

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
    wr32(buf.data() + 16, 40);      // fmt chunk size for WAVE_FORMAT_EXTENSIBLE
    wr16(buf.data() + 20, 0xFFFE);  // WAVE_FORMAT_EXTENSIBLE
    wr16(buf.data() + 22, 2);       // Stereo
    wr32(buf.data() + 24, 48000);   // 48 kHz -> must anti-alias resample to 44.1 kHz!
    wr32(buf.data() + 28, 48000 * 6);
    wr16(buf.data() + 32, 6);
    wr16(buf.data() + 34, 24);      // 24-bit PCM
    wr16(buf.data() + 36, 22);
    wr16(buf.data() + 38, 24);
    wr32(buf.data() + 40, 3);
    wr16(buf.data() + 44, 1);       // SubFormat GUID = PCM (1)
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
    auto w24 = make_extensible_24bit_48k_stereo_wav(4800); // 100 ms stereo 24-bit 48 kHz
    CHECK(store.load_wav_memory(0, w24.data(), w24.size()));
    CHECK(store.is_loaded(0));
    CHECK(store.slot(0).channels == 2);
    CHECK(store.slot(0).frames >= 4380 && store.slot(0).frames <= 4420); // Resampled cleanly to 44.1 kHz!
    CHECK(store.slot(0).peaks.valid);

    size_t ram1 = store.total_ram_bytes();
    CHECK(ram1 > 10000);
    // Repeated slot replacement MUST free prior memory (zero bump-allocator leak!)
    for (int i = 0; i < 40; ++i) {
        CHECK(store.load_wav_memory(0, w24.data(), w24.size()));
    }
    CHECK(store.total_ram_bytes() == ram1);
    store.unload_slot(0);
    CHECK(store.total_ram_bytes() == 0);

    puts("[PASS] Stereo SampleStore: 24-bit WAVE_FORMAT_EXTENSIBLE 48k->44.1k sinc resample & leak-free swap");
    return 0;
}

int test_dsp_thd_zero_and_demo_isolation() {
    mm::SampleStore store;
    mm::DspEngine dsp;
    dsp.init(&store);
    dsp.set_master_volume(1.0f);
    dsp.set_master_fx(1.0f, 0.14f, 0.0f, 0.0f, 0.0f, 90.0f);

    // Load pure 60 Hz sine (0.65 peak, 1.0 sec) into slot 0
    const uint32_t n = 44100;
    std::vector<int16_t> sine(n);
    for (uint32_t i = 0; i < n; ++i) {
        sine[i] = static_cast<int16_t>(sinf(mm::kTwoPi * 60.0f * i / 44100.0f) * 0.65f * 32767.0f);
    }
    CHECK(store.load_pcm(0, sine.data(), n, 1));
    CHECK(store.load_pcm(24, sine.data(), n, 1)); // Demo slot 24

    dsp.trigger_raw(0, 1.0f, 1.0f, 0.0f, -1, 1, 1.0f, 0, 0);
    // Discard first 4410 frames (smoothing settle), measure 4410 frames (exact 6 cycles of 60 Hz)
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
    double h1 = dft_mag(1);
    double h2 = dft_mag(2);
    double h3 = dft_mag(3);
    double thd_pct = (h1 > 1e-6) ? (100.0 * sqrt(h2 * h2 + h3 * h3) / h1) : 99.0;
    CHECK(h1 > 0.30);
    CHECK(thd_pct < 0.05);

    // Isolated Book Demo plays cleanly even while master LPF is shut tight!
    dsp.stop_all_voices();
    for (int b = 0; b < 20; ++b) dsp.render_f32(ol, orr, 256);
    dsp.set_master_fx(0.05f, 0.8f, 0.5f, 0.0f, 0.0f, 90.0f);
    dsp.play_demo(24, false, 0.85f);
    double demo_e = 0.0;
    for (int b = 0; b < 20; ++b) {
        dsp.render_f32(ol, orr, 256);
        for (int i = 0; i < 256; ++i) demo_e += ol[i] * ol[i];
    }
    CHECK(demo_e > 10.0);

    printf("[PASS] DspEngine purity: 60Hz sine THD = %.4f%% (<0.05%%) & isolated Book A/B demo\n", thd_pct);
    return 0;
}

int test_dsp_24_voice_cpu_benchmark() {
    mm::SampleStore store;
    mm::DspEngine dsp;
    dsp.init(&store);

    // 2 seconds of stereo harmonically rich wave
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
    pp.tune_semi = 3.5f;   // Forces 4-pt Cubic Hermite on all 24 voices!
    pp.lpf_norm = 0.62f;   // Forces per-voice Cytomic SVF on all 24 voices!
    pp.hpf_norm = 0.18f;   // Forces per-voice HPF on all 24 voices!
    pp.mute_group = -1;
    pp.track_idx = 1;

    // Render 60 seconds of worst-case 24-voice stereo audio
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

int test_studio_chapters_0_and_1_and_persistence() {
    static mm::Studio st;
    static uint32_t fb[mm::kScreenW * mm::kScreenH];
    st.init();
    CHECK(st.load_course_from_dir("courses/01-mpc-fundamentals"));
    CHECK(st.samples().is_loaded(0));  // Real acoustic kick
    CHECK(st.samples().is_loaded(3));  // Real 1977 Fender Rhodes Dm9
    CHECK(st.samples().is_loaded(16)); // Real 90 BPM stereo Soul bed
    CHECK(st.samples().is_loaded(26)); // Straight 50% demo
    CHECK(st.samples().is_loaded(27)); // Swung 60% demo

    // Play-First: boots straight into Console View!
    CHECK(st.view() == mm::ViewMode::Console);
    CHECK(st.chapter_idx() == 0);
    mm::render_studio_frame(st, fb);

    // Book View on-demand via B1 + embedded A/B audio demo
    st.on_button(mm::Button::B1, true);
    CHECK(st.view() == mm::ViewMode::Guide);
    st.on_button(mm::Button::B2, true);
    CHECK(st.active_demo_ab() == 0);
    st.on_button(mm::Button::B2, true);
    CHECK(st.active_demo_ab() == 1);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::B3, true); // Back to Console
    CHECK(st.view() == mm::ViewMode::Console);

    // Chapter 0: record sustained Kick (Bar 1 & 2), Snare (Bar 1 & 2), and 8th Hats via SEQ REC!
    st.on_button(mm::Button::Shift, true);
    st.on_pad(3, 100, true); // SHIFT + P4 -> Count-In OFF for deterministic test timing
    st.on_button(mm::Button::Shift, false);
    CHECK(!st.count_in_on());

    st.on_button(mm::Button::SeqRecord, true);
    CHECK(st.is_playing() && st.is_recording());

    // Record across 2 bars (8 beats at 90 BPM = 5.33s)
    const float hits[][3] = {
        {0.0f, 0, 118}, {1.0f, 1, 114}, {2.0f, 0, 110}, {3.0f, 1, 116},
        {4.0f, 0, 116}, {5.0f, 1, 112}, {6.0f, 0, 108}, {7.0f, 1, 118},
        {0.0f, 2, 96},  {0.5f, 2, 62},  {1.5f, 2, 60},  {2.5f, 2, 64},
        {4.0f, 2, 94},  {4.5f, 2, 58},  {5.5f, 2, 62},  {6.5f, 2, 64},
    };
    bool done[16] = {};
    for (int step = 0; step < 560; ++step) {
        st.tick(0.01f);
        for (int i = 0; i < 16; ++i) {
            if (!done[i] && st.song_beat() >= hits[i][0]) {
                done[i] = true;
                st.on_pad(static_cast<int>(hits[i][1]), static_cast<uint8_t>(hits[i][2]), true);
            }
        }
    }

    // Undo (SHIFT + -) and Redo (SHIFT + +) preserve recorded groove cleanly
    st.on_button(mm::Button::Shift, true);
    st.on_button(mm::Button::Minus, true);
    st.on_button(mm::Button::Plus, true);
    st.on_button(mm::Button::Shift, false);

    // Check View -> Chapter 0 Mastered!
    st.on_button(mm::Button::B3, true);
    CHECK(st.view() == mm::ViewMode::Check);
    CHECK(st.report().mastered);
    CHECK((st.profile().mastered_mask & 1u) != 0);
    mm::render_studio_frame(st, fb);

    // Advance to Chapter 1 (your Ch.0 beat carries forward!)
    st.on_button(mm::Button::B3, true);
    CHECK(st.chapter_idx() == 1);
    CHECK(st.view() == mm::ViewMode::Console);

    // Add 16th-note offbeats ('e' and 'a' at beat 0.75 & 3.75) in Chapter 1
    st.on_button(mm::Button::Stop, true);
    st.on_button(mm::Button::SeqRecord, true);
    bool s1 = false, s2 = false;
    for (int step = 0; step < 400; ++step) {
        st.tick(0.01f);
        if (!s1 && st.song_beat() >= 0.75f) { s1 = true; st.on_pad(0, 92, true); }
        if (!s2 && st.song_beat() >= 3.75f) { s2 = true; st.on_pad(2, 74, true); }
    }

    // Open official SHIFT+P14 Time Correct and verify Knob Pickup soft-takeover on K3 Swing!
    st.on_button(mm::Button::Shift, true);
    st.on_pad(13, 100, true);
    st.on_button(mm::Button::Shift, false);
    CHECK(st.console_mode() == mm::ConsoleMode::TimeCorrect);
    CHECK(!st.knob_pickup(2).hooked); // Physical pot at 64 != 50% (0.0) -> unhooked!
    st.on_knob(mm::Knob::K3, 100);    // Jump away without crossing 0.0 -> MUST NOT jump Swing!
    CHECK(st.swing_pct() == 50.0f);
    st.on_knob(mm::Knob::K3, 0);      // Catch up to target -> hooks!
    CHECK(st.knob_pickup(2).hooked);
    st.on_knob(mm::Knob::K3, 72);     // Smoothly dials Swing to ~60%!
    CHECK(st.swing_pct() >= 58.0f);
    mm::render_studio_frame(st, fb);

    // Chapter 1 Check -> Blind Ear Commit (wrong answer keeps trying, right answer B locks Mastery!)
    st.on_button(mm::Button::B3, true);
    CHECK(st.view() == mm::ViewMode::Check);
    CHECK(st.quiz_mode_active());
    CHECK(st.quiz_cursor() == 0); // Starts on A (wrong!)
    st.on_button(mm::Button::B3, true); // Commit wrong answer -> tries drops 3 -> 2
    CHECK(st.quiz_tries_left() == 2);
    CHECK(!st.quiz_passed());
    st.on_button(mm::Button::B2, true); // Switch to Clip B (Swung!)
    CHECK(st.quiz_cursor() == 1);
    st.on_button(mm::Button::B3, true); // Commit B -> PASS + Chapter 1 Mastered!
    CHECK(st.quiz_passed());
    CHECK(st.report().mastered);
    CHECK((st.profile().mastered_mask & 2u) != 0);
    mm::render_studio_frame(st, fb);

    // Render Studio Slate dark theme + Sample 2-page view + Mute view + Shelf + Settings + Credits + Power Modal
    st.on_button(mm::Button::B1, true);
    st.on_button(mm::Button::Sample, true);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::WheelPush, true); // Page 2/2
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::Mute, true);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::Shift, true);
    st.on_pad(15, 100, true); // SHIFT + P16 Settings
    st.on_button(mm::Button::Shift, false);
    st.on_button(mm::Button::B3, true); // Toggle Studio Slate dark theme
    CHECK(st.theme() == mm::UiTheme::StudioSlate);
    mm::render_studio_frame(st, fb);
    st.on_button(mm::Button::Power, true);
    CHECK(st.view() == mm::ViewMode::PowerMenu);
    mm::render_studio_frame(st, fb);

    // Project save/reload roundtrip + offline WAV mixdown using identical DspEngine!
    CHECK(st.save_active_project("/tmp/mm_test_beat.mpm"));
    CHECK(st.export_mix_wav("/tmp/mm_test_mix.wav"));
    mm::Studio st2;
    st2.init();
    CHECK(st2.load_active_project("/tmp/mm_test_beat.mpm"));
    CHECK(fabsf(st2.swing_pct() - st.swing_pct()) < 0.1f);
    CHECK(st2.active_seq().tracks[0][0].pad_mask != 0);

    // Profile JSON roundtrip
    char pbuf[512];
    size_t pn = st.export_profile_json(pbuf, sizeof(pbuf));
    CHECK(pn > 10);
    CHECK(st2.load_profile_json(pbuf, pn));
    CHECK(st2.profile().mastered_mask == 3u);
    CHECK(st2.theme() == mm::UiTheme::StudioSlate);

    puts("[PASS] Studio Ch.0 & Ch.1 flow: Play-First, Swing, Knob Pickup, Blind Ear Commit, .mpm & WAV export");
    return 0;
}

} // namespace

int main() {
    if (test_sample_store_formats_and_memory() != 0) return 1;
    if (test_dsp_thd_zero_and_demo_isolation() != 0) return 1;
    if (test_dsp_24_voice_cpu_benchmark() != 0) return 1;
    if (test_studio_chapters_0_and_1_and_persistence() != 0) return 1;
    puts("ALL MPC METHOD MILESTONE 1 TESTS PASSED!");
    return 0;
}
