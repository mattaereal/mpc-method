// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"
#include "math_util.h"
#include "sample_store.h"
#include "dsp.h"
#include "curriculum.h"
#include "evaluator.h"

namespace mm {

class Studio {
public:
    void init();
    bool load_course_from_dir(const char* course_dir);

    // Hardware / Platform inputs
    void on_pad(int pad, uint8_t velocity, bool pressed);
    void on_aftertouch(int pad, uint8_t pressure);
    void on_button(Button btn, bool pressed);
    void on_knob(Knob knob, uint8_t val_0_127);
    void on_encoder(int delta);
    void tick(float dt);

    // Audio & Visual outputs
    DspEngine& dsp() { return dsp_; }
    const DspEngine& dsp() const { return dsp_; }
    SampleStore& samples() { return samples_; }
    const SampleStore& samples() const { return samples_; }

    void get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const;
    void get_button_leds(uint8_t out_btn[static_cast<int>(Button::Count)]) const;

    // Persistence hooks
    bool load_profile_json(const char* json, size_t len);
    size_t export_profile_json(char* out, size_t cap) const;
    bool consume_profile_dirty();
    bool save_active_project(const char* path) const;
    bool load_active_project(const char* path);
    bool export_mix_wav(const char* path) const;

    // State accessors for UI renderer & tests
    const CourseData& course() const { return course_; }
    const ChapterDef& active_chapter() const { return course_.chapters[chapter_idx_]; }
    uint8_t chapter_idx() const { return chapter_idx_; }
    ViewMode view() const { return view_; }
    ConsoleMode console_mode() const { return console_mode_; }
    UiTheme theme() const { return static_cast<UiTheme>(profile_.theme); }
    PadLayout layout() const { return static_cast<PadLayout>(profile_.layout); }
    bool free_studio() const { return profile_.free_studio != 0; }
    bool metronome_on() const { return profile_.metronome_on != 0; }
    bool is_playing() const { return playing_; }
    bool is_recording() const { return recording_; }
    bool count_in_on() const { return count_in_on_; }
    bool full_level_on() const { return full_level_on_; }
    bool pro_ref_active() const { return pro_ref_active_; }
    bool bed_muted() const { return bed_muted_; }
    bool track_muted(int tr) const { return (tr >= 0 && tr < kNumTracks) ? track_muted_[tr] : false; }

    float bpm() const { return bpm_; }
    float song_beat() const { return song_beat_; }
    float swing_pct() const { return swing_pct_; }
    int8_t micro_shift_ms() const { return micro_shift_ms_; }
    QuantizeStrength quant_strength() const { return quant_strength_; }
    int active_seq_idx() const { return active_seq_; }
    const SequenceData& active_seq() const { return seqs_[active_seq_]; }
    int selected_pad() const { return selected_pad_; }
    int sample_page() const { return sample_page_; }
    const PadParams& pad_param(int slot) const { return pads_[clampi(slot, 0, kTotalSlots - 1)]; }
    int physical_to_kit_slot(int pad) const;

    // Live pocket feedback for Console View
    int8_t last_hit_offset_ms() const { return last_hit_offset_ms_; }
    uint8_t last_hit_vel() const { return last_hit_vel_; }
    float last_hit_timer() const { return last_hit_timer_; }
    float pad_flash(int p) const { return (p >= 0 && p < kNumPads) ? pad_flash_[p] : 0.0f; }

    // Guide / Check / Menus accessors
    uint8_t guide_page() const { return guide_page_; }
    int8_t active_demo_ab() const { return active_demo_ab_; } // -1=off, 0=A, 1=B
    const StudioReport& report() const { return report_; }
    bool quiz_mode_active() const { return quiz_mode_active_; }
    uint8_t quiz_cursor() const { return quiz_cursor_; }
    uint8_t quiz_tries_left() const { return quiz_tries_left_; }
    bool quiz_passed() const { return quiz_passed_; }
    const char* quiz_feedback() const { return quiz_feedback_; }
    int shelf_cursor() const { return shelf_cursor_; }
    int settings_cursor() const { return settings_cursor_; }
    bool credits_view() const { return credits_view_; }
    int credits_scroll() const { return credits_scroll_; }
    int power_cursor() const { return power_cursor_; }
    bool power_confirm() const { return power_confirm_; }
    ExitAction exit_action() const { return exit_action_; }
    void clear_exit_action() { exit_action_ = ExitAction::None; }

    // Knob Pickup soft-takeover telemetry for UI
    const KnobPickup& knob_pickup(int k_idx_0_2) const { return knob_pickups_[clampi(k_idx_0_2, 0, 2)]; }
    const char* knob_label(int k_idx_0_2) const;
    void format_knob_value(int k_idx_0_2, char* out, size_t cap) const;

    // Non-blocking toast strip
    float toast_timer() const { return toast_timer_; }
    const char* toast_text() const { return toast_text_; }
    void show_toast(const char* msg, float dur = 2.0f);

    const UserProfile& profile() const { return profile_; }
    float time_sec() const { return time_sec_; }

    // Chapter navigation
    void select_chapter(uint8_t idx, bool preserve_beat = true);

private:
    bool is_button_unlocked(Button btn) const;
    void sync_knob_targets_for_mode();
    void apply_knob_param(int k_idx, float norm);
    void undo_last();
    void redo_last();
    void double_active_sequence();
    void clear_active_sequence();
    void handle_tap_tempo();
    void run_chapter_check();
    void submit_ear_quiz();
    void trigger_step_audio(int step, float beat_now);
    void trigger_pro_window(float prev_beat, float cur_beat);
    void execute_power_selection();
    void activate_settings_row(int dir);

    CourseData course_;
    SampleStore samples_;
    DspEngine dsp_;
    UserProfile profile_;
    StudioReport report_;

    PadParams pads_[kTotalSlots];
    SequenceData seqs_[kNumSequences];
    int active_seq_ = 0;

    uint8_t chapter_idx_ = 0;
    ViewMode view_ = ViewMode::Console;
    ViewMode prev_view_ = ViewMode::Console;
    ConsoleMode console_mode_ = ConsoleMode::Seq;

    bool playing_ = false;
    bool recording_ = false;
    bool count_in_on_ = true;
    bool full_level_on_ = false;
    bool pro_ref_active_ = false;
    bool bed_muted_ = false;
    bool track_muted_[kNumTracks] = {};

    float bpm_ = 90.0f;
    float song_beat_ = 0.0f;
    int last_step_ = -1;
    int last_click_beat_ = -999;
    float swing_pct_ = 50.0f; // 50.0 (straight) .. 68.0 (heavy MPC swing)
    int8_t micro_shift_ms_ = 0; // -15 .. +15 ms Time Correct micro shift
    QuantizeStrength quant_strength_ = QuantizeStrength::Half50;

    int selected_pad_ = 0;
    int sample_page_ = 0; // 0 = Start/End/Tune, 1 = Attack/Decay/Level
    int pad_bank_ = 0;

    // Input & modifiers
    bool shift_held_ = false;
    bool erase_held_ = false;
    bool erase_used_ = false;
    Button locked_hold_btn_ = Button::Count;
    float locked_hold_timer_ = 0.0f;
    uint32_t peek_unlocked_mask_ = 0;

    // Tap tempo
    float tap_times_[4] = {};
    int tap_count_ = 0;
    float last_tap_time_ = -10.0f;

    // Knob Pickup soft-takeover for physical analog pots K1..K3
    KnobPickup knob_pickups_[3] = {};
    uint8_t fader_raw_ = 110;
    uint8_t main_vol_raw_ = 112;

    // Live Undo / Redo stacks
    UndoRecord undo_buf_[kMaxUndo] = {};
    int undo_len_ = 0;
    UndoRecord redo_buf_[kMaxUndo] = {};
    int redo_len_ = 0;

    // Pocket feedback & visual flashes
    int8_t last_hit_offset_ms_ = 0;
    uint8_t last_hit_vel_ = 0;
    float last_hit_timer_ = 0.0f;
    float pad_flash_[kNumPads] = {};
    float time_sec_ = 0.0f;

    // Guide / Ear Quiz / Menus state
    uint8_t guide_page_ = 0;
    int8_t active_demo_ab_ = -1;
    bool quiz_mode_active_ = false;
    uint8_t quiz_cursor_ = 0;
    uint8_t quiz_tries_left_ = 3;
    bool quiz_passed_ = false;
    char quiz_feedback_[48] = {};

    int shelf_cursor_ = 0;
    int settings_cursor_ = 0;
    bool settings_reset_confirm_ = false;
    bool credits_view_ = false;
    int credits_scroll_ = 0;
    int power_cursor_ = 1; // Default highlight: Launch Stock MPC
    bool power_confirm_ = false;
    ExitAction exit_action_ = ExitAction::None;

    bool profile_dirty_ = false;
    float toast_timer_ = 0.0f;
    char toast_text_[56] = {};
};

} // namespace mm
