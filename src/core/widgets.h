// SPDX-License-Identifier: MIT
// Reusable Ableton-style interactive widget interface (zero RTTI, zero heap allocation).
#pragma once

#include "types.h"
#include "canvas.h"

namespace mm {

class Studio;

// Transient per-lesson widget state reset cleanly on lesson entry
struct WidgetState {
    uint16_t tapped_mask = 0;   // Pads tapped so far (PadLab)
    int last_lab_pad = 0;       // Last highlighted pad index 0..7 (PadLab)
    bool preview_playing = false;
    float preview_timer = 0.0f;
    int preview_step = -1;

    int active_lane = 0;        // Currently edited drum/bass lane 0..3 (StepGrid)
    int preset_idx = 0;         // Active genre/example preset index
    int edits_made = 0;         // Count of user toggles/records in current lesson
    int live_hits_recorded = 0; // Live SEQ REC hits recorded in Lesson 1.7
    float last_lane_audition = -10.0f; // Debounce timer so spinning Wheel never stutters audio!

    // Independent K1 & K2 parameter delta tracking (fixes P1 #10 cross-knob false completion!)
    float param_start_val = 0.0f;
    float param_min_seen = 1.0f;
    float param_max_seen = 0.0f;
    float p2_start_val = 0.0f;
    float p2_min_seen = 1.0f;
    float p2_max_seen = 0.0f;

    int sound_source_idx = 0;   // SoundShaper 2.1 / ScalePads 3.1 / WaveformTrim 4.1 sound selector
    float synth_loop_beat = 0.0f;
    int last_synth_trig = -1;

    // Unit 4.2 ChopFlip state
    int chop_count = 4;         // 4 or 8 slices of Soul Bed
    int active_chop = 0;

    // Unit 3.4 CompareQuiz state
    int quiz_round = 0;
    bool quiz_listening_b = false;
    bool quiz_correct_b = true;
    int quiz_tries = 0;
    int quiz_passed = 0;
    bool quiz_answered_wrong = false;
    char quiz_feedback[56] = {};

    // Unit 5.1 & 5.2 ArrangeSlots state
    uint8_t arrange_masks[4] = {0x02, 0x07, 0x0A, 0x0F}; // Active track bitmasks per block (Intro/A/Drop/B)
    int arrange_sel_block = 1;
    int arrange_play_block = 0;
    float arrange_beat = 0.0f;
    int arrange_last_step = -1;
    bool drop_muted_drums = false;
    bool drop_swept_lpf = false;
    bool drop_returned_drums = false;

    // Unit 6 Pro Craft state (6.1 Dynamics & Note Repeat, 6.2 Broken Mix Fix, 6.3 Resample Pad)
    bool dyn_soft_hit = false;
    bool dyn_loud_hit = false;
    bool dyn_choked_hat = false;
    bool dyn_used_repeat = false;
    uint8_t last_vel_hit = 0;

    int mix_round = 0;           // 0=Muddy Bass (HPF), 1=Harsh Synth (LPF), 2=Buried Snare (Level)
    int mix_passed = 0;
    bool mix_hearing_pro = false;
    int resample_count = 0;

    bool goal_met = false;
};

struct WidgetContext {
    Studio& studio;
    const LessonSpec& lesson;
    WidgetState& state;
};

class IWidget {
public:
    virtual ~IWidget() = default;
    virtual void on_enter(WidgetContext& ctx) = 0;
    virtual void on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) = 0;
    virtual void on_button(WidgetContext& ctx, Button btn, bool pressed) = 0;
    virtual void on_param_changed(WidgetContext& ctx, KnobParam param, float norm) = 0;
    virtual void on_encoder(WidgetContext& ctx, int delta) = 0;
    virtual void on_tick(WidgetContext& ctx, float dt) = 0;
    virtual void render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const = 0;
    virtual void get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const = 0;
    virtual void get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const = 0;
};

class PadLabWidget final : public IWidget {
public:
    void on_enter(WidgetContext& ctx) override;
    void on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) override;
    void on_button(WidgetContext& ctx, Button btn, bool pressed) override;
    void on_param_changed(WidgetContext& ctx, KnobParam param, float norm) override;
    void on_encoder(WidgetContext& ctx, int delta) override;
    void on_tick(WidgetContext& ctx, float dt) override;
    void render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const override;
    void get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const override;
    void get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const override;
};

class StepGridWidget final : public IWidget {
public:
    void on_enter(WidgetContext& ctx) override;
    void on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) override;
    void on_button(WidgetContext& ctx, Button btn, bool pressed) override;
    void on_param_changed(WidgetContext& ctx, KnobParam param, float norm) override;
    void on_encoder(WidgetContext& ctx, int delta) override;
    void on_tick(WidgetContext& ctx, float dt) override;
    void render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const override;
    void get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const override;
    void get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const override;
};

class SoundShaperWidget final : public IWidget {
public:
    void on_enter(WidgetContext& ctx) override;
    void on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) override;
    void on_button(WidgetContext& ctx, Button btn, bool pressed) override;
    void on_param_changed(WidgetContext& ctx, KnobParam param, float norm) override;
    void on_encoder(WidgetContext& ctx, int delta) override;
    void on_tick(WidgetContext& ctx, float dt) override;
    void render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const override;
    void get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const override;
    void get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const override;
};

class CompareQuizWidget final : public IWidget {
public:
    void on_enter(WidgetContext& ctx) override;
    void on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) override;
    void on_button(WidgetContext& ctx, Button btn, bool pressed) override;
    void on_param_changed(WidgetContext& ctx, KnobParam param, float norm) override;
    void on_encoder(WidgetContext& ctx, int delta) override;
    void on_tick(WidgetContext& ctx, float dt) override;
    void render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const override;
    void get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const override;
    void get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const override;
};

class ArrangeSlotsWidget final : public IWidget {
public:
    void on_enter(WidgetContext& ctx) override;
    void on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) override;
    void on_button(WidgetContext& ctx, Button btn, bool pressed) override;
    void on_param_changed(WidgetContext& ctx, KnobParam param, float norm) override;
    void on_encoder(WidgetContext& ctx, int delta) override;
    void on_tick(WidgetContext& ctx, float dt) override;
    void render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const override;
    void get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const override;
    void get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const override;
};

class PlaygroundWidget final : public IWidget {
public:
    void on_enter(WidgetContext& ctx) override;
    void on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) override;
    void on_button(WidgetContext& ctx, Button btn, bool pressed) override;
    void on_param_changed(WidgetContext& ctx, KnobParam param, float norm) override;
    void on_encoder(WidgetContext& ctx, int delta) override;
    void on_tick(WidgetContext& ctx, float dt) override;
    void render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const override;
    void get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const override;
    void get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const override;
};

} // namespace mm
