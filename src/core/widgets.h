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
    int last_lab_pad = 0;       // Last highlighted pad index 0..3 (PadLab)
    bool preview_playing = false;
    float preview_timer = 0.0f;
    int preview_step = -1;

    int active_lane = 0;        // Currently edited drum lane 0..3 (StepGrid)
    int preset_idx = 0;         // Active genre/example preset index (StepGrid / SoundShaper / Playground)
    int edits_made = 0;         // Count of user toggles/records in current lesson
    int live_hits_recorded = 0; // Live SEQ REC hits recorded in Lesson 1.7
    float last_lane_audition = -10.0f; // Debounce timer so spinning Wheel never stutters audio!

    float param_start_val = 0.0f; // Initial value for MoveParam delta tracking
    float param_min_seen = 1.0f;
    float param_max_seen = 0.0f;
    int sound_source_idx = 0;   // SoundShaper 2.1: 0=Saw Synth, 1=Square Synth, 2=Rhodes + Drums
    float synth_loop_beat = 0.0f;
    int last_synth_trig = -1;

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
