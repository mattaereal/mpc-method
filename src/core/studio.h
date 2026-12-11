// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"
#include "math_util.h"
#include "sample_store.h"
#include "dsp.h"
#include "curriculum.h"
#include "evaluator.h"
#include "sd_browser.h"
#include "widgets.h"

namespace mm {

class Studio {
public:
    void init();
    void set_sd_root(const char* sd_root);
    bool load_course_from_dir(const char* course_dir);
    int scan_courses_dir(const char* courses_dir);
    bool switch_course_pack(int pack_idx);
    bool load_sd_wav_to_pad(int pad_slot, const char* wav_path);
    bool copy_sample_slot(int dst_slot, int src_slot);
    bool resample_pad_with_fx(int pad_slot);
    SdBrowser& sd_browser() { return sd_browser_; }
    const SdBrowser& sd_browser() const { return sd_browser_; }

    // Hardware / Platform inputs (unchanged API for AC50 platform layer)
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

    // Persistence & Platform hooks
    bool load_profile_json(const char* json, size_t len);
    size_t export_profile_json(char* out, size_t cap) const;
    bool consume_profile_dirty();
    bool save_active_project(const char* path) const;
    bool load_active_project(const char* path);
    bool export_mix_wav(const char* path, int only_track = -1) const;
    bool export_stems_and_xpm(const char* out_dir) const;

    // Platform coordination hooks for In-OS USB SD Card Access & WAV Export
    bool consume_usb_sd_enter();
    bool consume_usb_sd_exit();
    void set_usb_sd_state(UsbSdStatus st, const char* msg);
    void finish_usb_sd_exit(bool ok, const char* msg);
    UsbSdStatus usb_sd_status() const { return usb_sd_status_; }
    const char* usb_sd_msg() const { return usb_sd_msg_; }
    bool consume_export_wav_request();

    // Core session helpers used by IWidget implementations
    void trigger_kit_pad(int phys_pad, uint8_t velocity, bool record_if_armed = false);
    bool trigger_slot_record(int slot, uint8_t velocity, int flash_pad, bool record_if_armed);
    void trigger_slot_direct(int slot, uint8_t velocity, int flash_pad = -1);
    void trigger_synth_chord(int chord_idx, SynthWave wave, float vel,
                             bool hold_sustain = false, int note_tag = -1);
    void release_synth_tag(int note_tag);

    bool toggle_step_for_slot(int step_0_15, uint8_t pad_slot, uint8_t vel = 112);
    bool has_step_for_slot(int step_0_15, uint8_t pad_slot) const;
    int count_steps_for_slot(uint8_t pad_slot) const;
    uint16_t step_mask_for_slot(uint8_t pad_slot) const;
    void apply_ascii_lane(uint8_t pad_slot, const char* pattern16);
    void clear_active_sequence();
    void double_active_sequence();
    void erase_step_at(int step);
    void erase_pad_slot_all(int slot);
    void mark_erase_used() { erase_used_ = true; }
    void undo_last();
    void redo_last();

    // Transport & Parameter control
    void set_playing(bool p, bool with_count_in = false);
    void set_recording(bool r);
    void set_bpm(float b);
    void set_swing_pct(float s);
    void set_quant_strength(QuantizeStrength q);
    void set_micro_shift_ms(int8_t ms);
    void set_master_fx_state(float lpf, float reso, float hpf, float rev, float dly);
    void set_synth_env(float atk_ms, float dec_ms);
    void reset_master_fx_neutral();
    void handle_tap_tempo();

    void apply_param_norm(KnobParam param, float norm);
    float get_param_norm(KnobParam param) const;
    void format_param_value(KnobParam param, char* out, size_t cap) const;
    void sync_knob_targets();
    void active_chrome(ChromeSpec& out) const;
    bool is_button_enabled(Button btn) const;

    // Lesson & View navigation
    void select_lesson(uint8_t idx);
    void advance_lesson();
    void mark_current_lesson_completed();
    void open_view(ViewMode v);
    void finish_boot_splash();
    float boot_progress() const { return clampf(boot_timer_ / 1.65f, 0.0f, 1.0f); }
    void run_groove_check();

    // State accessors for UI renderer, widgets & tests
    const CourseData& course() const { return course_; }
    const LessonSpec& active_lesson() const { return course_.lessons[lesson_idx_]; }
    uint8_t lesson_idx() const { return lesson_idx_; }
    const WidgetState& widget_state() const { return wstate_; }
    const IWidget* active_widget() const { return active_widget_; }

    int course_pack_count() const { return course_pack_count_; }
    int active_course_pack_idx() const { return active_course_pack_idx_; }
    const CoursePackInfo& course_pack(int i) const { return course_packs_[clampi(i, 0, kMaxCourses - 1)]; }
    const char* active_course_dir() const { return active_course_dir_; }

    ViewMode view() const { return view_; }
    ConsoleMode console_mode() const { return console_mode_; }
    void set_console_mode(ConsoleMode m);
    UiTheme theme() const { return static_cast<UiTheme>(profile_.theme); }
    FontSize font_size() const { return static_cast<FontSize>(clampi(profile_.font_size, 0, 2)); }
    PadLayout layout() const { return static_cast<PadLayout>(profile_.layout); }
    bool metronome_on() const { return profile_.metronome_on != 0; }
    bool is_playing() const { return playing_; }
    bool is_recording() const { return recording_; }
    bool count_in_on() const { return count_in_on_; }
    bool full_level_on() const { return full_level_on_; }
    bool bed_muted() const { return bed_muted_; }
    void toggle_bed_mute();
    bool track_muted(int tr) const { return (tr >= 0 && tr < kNumTracks) ? track_muted_[tr] : false; }
    void toggle_track_mute(int tr);

    float bpm() const { return bpm_; }
    float song_beat() const { return song_beat_; }
    int current_step_16() const;
    int current_step_seq() const;
    float swing_pct() const { return swing_pct_; }
    int8_t micro_shift_ms() const { return micro_shift_ms_; }
    QuantizeStrength quant_strength() const { return quant_strength_; }
    float master_lpf() const { return master_lpf_; }
    float master_reso() const { return master_reso_; }
    float master_hpf() const { return master_hpf_; }
    float master_rev() const { return master_rev_; }
    float master_dly() const { return master_dly_; }
    float synth_attack_ms() const { return synth_attack_ms_; }
    float synth_decay_ms() const { return synth_decay_ms_; }

    bool note_repeat_on() const { return note_repeat_on_; }
    void set_note_repeat(bool on);
    int note_repeat_div() const { return note_repeat_div_; } // 0=1/8, 1=1/16, 2=1/32
    void cycle_note_repeat_div(int dir = 1);

    // Song Mode chain (SHIFT+P12 in Playground)
    bool song_mode_active() const { return song_mode_active_; }
    void set_song_mode_active(bool on) { song_mode_active_ = on; song_play_idx_ = 0; }
    int song_len() const { return song_len_; }
    int song_cursor() const { return song_cursor_; }
    int song_play_idx() const { return song_play_idx_; }
    uint8_t song_slot(int i) const { return song_chain_[clampi(i, 0, kMaxSongSlots - 1)]; }
    void set_song_cursor(int idx) { song_cursor_ = clampi(idx, 0, song_len_ - 1); }
    void set_song_slot_seq(int idx, uint8_t seq_0_3);
    void cycle_song_len();

    int active_seq_idx() const { return active_seq_; }
    void set_active_seq(int idx);
    const SequenceData& active_seq() const { return seqs_[active_seq_]; }
    SequenceData& active_seq_mut() { return seqs_[active_seq_]; }
    int edit_step() const { return edit_step_; }
    bool edit_cursor_active() const { return edit_cursor_active_; }
    void set_edit_step(int st, bool active);
    void step_edit_cursor(int dir);
    int selected_pad() const { return selected_pad_; }
    void set_selected_pad(int p);
    int sample_page() const { return sample_page_; }
    void toggle_sample_page();
    const PadParams& pad_param(int slot) const { return pads_[clampi(slot, 0, kTotalSlots - 1)]; }
    PadParams& pad_param_mut(int slot) { return pads_[clampi(slot, 0, kTotalSlots - 1)]; }
    int physical_to_kit_slot(int pad) const;
    bool has_recorded_notes() const;

    // Live pocket & visual feedback
    int8_t last_hit_offset_ms() const { return last_hit_offset_ms_; }
    uint8_t last_hit_vel() const { return last_hit_vel_; }
    float last_hit_timer() const { return last_hit_timer_; }
    float pad_flash(int p) const { return (p >= 0 && p < kNumPads) ? pad_flash_[p] : 0.0f; }
    void set_pad_flash(int p, float v) { if (p >= 0 && p < kNumPads) pad_flash_[p] = v; }
    float time_sec() const { return time_sec_; }

    // Modal state accessors
    const StudioReport& report() const { return report_; }
    int topics_cursor() const { return topics_cursor_; }
    uint8_t why_lesson_idx() const { return why_lesson_idx_; }
    int why_scroll() const { return why_scroll_; }
    int why_max_scroll() const;
    int settings_cursor() const { return settings_cursor_; }
    bool settings_reset_confirm() const { return settings_reset_confirm_; }
    bool credits_view() const { return credits_view_; }
    int credits_scroll() const { return credits_scroll_; }
    int power_cursor() const { return power_cursor_; }
    bool power_confirm() const { return power_confirm_target_ == power_cursor_ && power_confirm_target_ >= 0; }
    ExitAction exit_action() const { return exit_action_; }
    void clear_exit_action() { exit_action_ = ExitAction::None; }

    // Knob Pickup soft-takeover telemetry
    const KnobPickup& knob_pickup(int k_idx_0_2) const { return knob_pickups_[clampi(k_idx_0_2, 0, 2)]; }
    bool shift_held() const { return shift_held_; }
    bool erase_held() const { return erase_held_; }

    // Non-blocking toast strip
    float toast_timer() const { return toast_timer_; }
    const char* toast_text() const { return toast_text_; }
    void show_toast(const char* msg, float dur = 1.8f);

    const UserProfile& profile() const { return profile_; }

private:
    IWidget* widget_for(WidgetKind k);
    void push_master_fx();
    void trigger_step_audio(int step);
    void trigger_step_slot(DspEngine& target_dsp, int step, int slot, float vf, bool bass_follow) const;
    void trigger_bed_window(DspEngine& target_dsp, float prev_beat, float cur_beat) const;
    void execute_power_selection();
    void activate_settings_row(int dir);
    void begin_usb_sd_mode(ViewMode return_to);
    void snapshot_playground_state();
    void restore_playground_state();
    void reload_custom_playground_samples();
    void restore_course_kit_samples();
    void save_course_progress(const char* cid, uint32_t mask);
    uint32_t load_course_progress(const char* cid) const;

    CourseData course_;
    SampleStore samples_;
    DspEngine dsp_;
    SdBrowser sd_browser_;
    UserProfile profile_;
    StudioReport report_;

    CoursePackInfo course_packs_[kMaxCourses] = {};
    int course_pack_count_ = 0;
    int active_course_pack_idx_ = 0;
    char active_course_dir_[256] = {};

    PadParams pads_[kTotalSlots];
    SequenceData seqs_[kNumSequences];
    int active_seq_ = 0;

    // Dedicated Playground project buffer so Unit 1-5 lessons never corrupt autosave.mpm (fixes P0 #5!)
    SequenceData pg_seqs_[kNumSequences] = {};
    PadParams pg_pads_[kNumPads] = {};
    bool pg_track_muted_[kNumTracks] = {};
    float pg_bpm_ = 90.0f;
    float pg_swing_ = 50.0f;
    QuantizeStrength pg_quant_ = QuantizeStrength::Half50;
    bool has_pg_project_ = false;
    bool in_playground_ctx_ = false;

    struct CourseProg { char id[32]; uint32_t mask; };
    CourseProg course_prog_[kMaxCourses] = {};

    uint8_t lesson_idx_ = 0;
    ViewMode view_ = ViewMode::Lesson;
    ViewMode settings_return_view_ = ViewMode::Lesson;
    ViewMode power_return_view_ = ViewMode::Lesson;
    ViewMode usb_return_view_ = ViewMode::Lesson;
    ConsoleMode console_mode_ = ConsoleMode::Seq;

    // Static zero-heap widget instances
    PadLabWidget w_pad_lab_;
    StepGridWidget w_step_grid_;
    SoundShaperWidget w_sound_shaper_;
    CompareQuizWidget w_compare_quiz_;
    ArrangeSlotsWidget w_arrange_slots_;
    PlaygroundWidget w_playground_;
    IWidget* active_widget_ = nullptr;
    WidgetState wstate_;

    bool playing_ = false;
    bool recording_ = false;
    bool seq_just_started_ = false;
    bool count_in_on_ = true;
    bool full_level_on_ = false;
    bool bed_muted_ = false;
    bool track_muted_[kNumTracks] = {};

    float bpm_ = 90.0f;
    float song_beat_ = 0.0f;
    int last_step_ = -1;
    int last_click_beat_ = -999;
    float swing_pct_ = 50.0f;
    int8_t micro_shift_ms_ = 0;
    QuantizeStrength quant_strength_ = QuantizeStrength::Half50;

    // Master FX & Synth Shaper state
    float master_lpf_ = 1.0f;
    float master_reso_ = 0.14f;
    float master_hpf_ = 0.0f;
    float master_rev_ = 0.12f;
    float master_dly_ = 0.0f;
    float synth_attack_ms_ = 12.0f;
    float synth_decay_ms_ = 450.0f;

    int selected_pad_ = 0;
    int edit_step_ = 0;
    bool edit_cursor_active_ = false;
    int sample_page_ = 0;

    // Input & modifiers
    bool shift_held_ = false;
    bool erase_held_ = false;
    bool erase_used_ = false;
    bool erase_started_in_lesson_ = false;

    // Live NOTE REPEAT + Poly-Aftertouch swelling
    bool note_repeat_on_ = false;
    int note_repeat_div_ = 1; // 0=1/8, 1=1/16, 2=1/32
    uint16_t held_pads_mask_ = 0;
    uint8_t held_pad_vel_[kNumPads] = {};
    float nr_phase_ = 0.0f;

    // Song Mode Chain (SHIFT+P12)
    uint8_t song_chain_[kMaxSongSlots] = {0, 0, 1, 1, 0, 2, 1, 3};
    int song_len_ = 4;
    int song_cursor_ = 0;
    int song_play_idx_ = 0;
    bool song_mode_active_ = false;

    // Tap tempo
    float tap_times_[4] = {};
    int tap_count_ = 0;
    float last_tap_time_ = -10.0f;

    // Knob Pickup soft-takeover for physical analog pots K1..K3
    KnobPickup knob_pickups_[3] = {};
    uint8_t knob_enter_raw_[3] = {64, 64, 64};
    uint8_t fader_raw_ = 110;
    uint8_t main_vol_raw_ = 112;
    float boot_timer_ = 0.0f;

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

    // Modals & platform requests state
    int topics_cursor_ = 0;
    uint8_t why_lesson_idx_ = 0;
    int why_scroll_ = 0;
    int settings_cursor_ = 0;
    bool settings_reset_confirm_ = false;
    bool credits_view_ = false;
    int credits_scroll_ = 0;
    int power_cursor_ = 1;
    int power_confirm_target_ = -1;
    ExitAction exit_action_ = ExitAction::None;

    UsbSdStatus usb_sd_status_ = UsbSdStatus::Idle;
    char usb_sd_msg_[64] = {};
    bool usb_sd_enter_req_ = false;
    bool usb_sd_exit_req_ = false;
    bool export_wav_req_ = false;

    bool profile_dirty_ = false;
    float toast_timer_ = 0.0f;
    char toast_text_[56] = {};
};

} // namespace mm
