// SPDX-License-Identifier: MIT
#include "studio.h"
#include "math_util.h"

#include <stdio.h>

namespace mm {

namespace {

// Mirrored 2-hand finger-drumming pad remap (configured in SHIFT+P16 Settings)
constexpr int kMirroredMap[16] = {
    0, 1, 1, 0, // Row 1: Kick, Snare, Snare, Kick
    2, 5, 2, 6, // Row 2: ClHat, Clap, ClHat, OpHat
    8, 7, 10, 9, // Row 3: LoTom, Rim, HiTom, Shaker
    12, 13, 14, 15, // Row 4: Rhodes Chords
};

inline float norm_to_lpf_hz_ui(float norm) {
    return 80.0f * powf(245.0f, clampf(norm, 0.0f, 1.0f));
}

} // namespace

IWidget* Studio::widget_for(WidgetKind k) {
    switch (k) {
        case WidgetKind::PadLab:      return &w_pad_lab_;
        case WidgetKind::StepGrid:    return &w_step_grid_;
        case WidgetKind::SoundShaper: return &w_sound_shaper_;
        case WidgetKind::Playground:  return &w_playground_;
    }
    return &w_pad_lab_;
}

void Studio::init() {
    load_builtin_course(course_);
    samples_.clear_all();
    dsp_.init(&samples_);

    memset(&profile_, 0, sizeof(profile_));
    profile_.theme = static_cast<uint8_t>(UiTheme::StudioSlate);
    profile_.layout = static_cast<uint8_t>(PadLayout::Standard);
    profile_.free_studio = 0;
    profile_.metronome_on = 1;
    profile_.font_size = static_cast<uint8_t>(FontSize::Large);
    profile_.intro_dismissed = 0;
    profile_.completed_mask = 0;
    profile_.last_lesson = 0;

    memset(&report_, 0, sizeof(report_));
    for (int s = 0; s < kTotalSlots; ++s) pads_[s] = course_.kit[s];
    for (int i = 0; i < kNumSequences; ++i) {
        memset(&seqs_[i], 0, sizeof(SequenceData));
        seqs_[i].step_count = kSeqSteps2Bar;
    }

    active_seq_ = 0;
    lesson_idx_ = 0;
    view_ = ViewMode::Lesson;
    prev_view_ = ViewMode::Lesson;
    console_mode_ = ConsoleMode::Seq;

    playing_ = false;
    recording_ = false;
    count_in_on_ = true;
    full_level_on_ = false;
    bed_muted_ = false;
    for (int t = 0; t < kNumTracks; ++t) track_muted_[t] = false;

    bpm_ = 90.0f;
    song_beat_ = 0.0f;
    last_step_ = -1;
    last_click_beat_ = -999;
    swing_pct_ = 50.0f;
    micro_shift_ms_ = 0;
    quant_strength_ = QuantizeStrength::Half50;

    master_lpf_ = 1.0f;
    master_reso_ = 0.14f;
    master_hpf_ = 0.0f;
    master_rev_ = 0.12f;
    master_dly_ = 0.0f;
    synth_attack_ms_ = 12.0f;
    synth_decay_ms_ = 450.0f;

    selected_pad_ = 0;
    edit_step_ = 0;
    edit_cursor_active_ = false;
    sample_page_ = 0;
    shift_held_ = false;
    erase_held_ = false;
    erase_used_ = false;

    tap_count_ = 0;
    last_tap_time_ = -10.0f;
    for (int k = 0; k < 3; ++k) {
        knob_pickups_[k] = {64, 0.5f, false};
        knob_enter_raw_[k] = 64;
    }
    boot_timer_ = 0.0f;
    undo_len_ = 0;
    redo_len_ = 0;
    last_hit_offset_ms_ = 0;
    last_hit_vel_ = 0;
    last_hit_timer_ = 0.0f;
    for (int p = 0; p < kNumPads; ++p) pad_flash_[p] = 0.0f;
    time_sec_ = 0.0f;

    topics_cursor_ = 0;
    why_scroll_ = 0;
    settings_cursor_ = 0;
    settings_reset_confirm_ = false;
    credits_view_ = false;
    credits_scroll_ = 0;
    power_cursor_ = 1;
    power_confirm_ = false;
    exit_action_ = ExitAction::None;
    profile_dirty_ = false;
    toast_timer_ = 0.0f;
    toast_text_[0] = '\0';

    dsp_.set_master_volume(0.86f);
    push_master_fx();
    select_lesson(0);
    view_ = ViewMode::BootSplash; // Start with blooming Lotus boot splash!
    boot_timer_ = 0.0f;
}

bool Studio::load_course_from_dir(const char* course_dir) {
    if (!course_dir || !course_dir[0]) return false;
    dsp_.begin_reload();
    int loaded = load_course_samples(course_, course_dir, samples_);
    char prov[384];
    snprintf(prov, sizeof(prov), "%s/PROVENANCE.csv", course_dir);
    load_provenance_csv(prov, course_);
    dsp_.end_reload();
    return loaded > 0;
}

void Studio::show_toast(const char* msg, float dur) {
    if (!msg) return;
    str_copy(toast_text_, sizeof(toast_text_), msg);
    toast_timer_ = dur;
}

int Studio::physical_to_kit_slot(int pad) const {
    pad = clampi(pad, 0, kNumPads - 1);
    if (layout() == PadLayout::Mirrored) return kMirroredMap[pad];
    return pad;
}

bool Studio::has_recorded_notes() const {
    const SequenceData& seq = seqs_[active_seq_];
    int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
    for (int tr = 0; tr < kNumTracks; ++tr) {
        for (int st = 0; st < sc; ++st) {
            if (seq.tracks[tr][st].pad_mask != 0) return true;
        }
    }
    return false;
}

int Studio::current_step_seq() const {
    const LessonSpec& l = active_lesson();
    const int sc = (l.widget == WidgetKind::StepGrid) ? 16 : clampi(seqs_[active_seq_].step_count, 16, kSeqMaxSteps);
    if (song_beat_ < 0.0f) return 0;
    const float loop_beats = static_cast<float>(sc) * 0.25f;
    const float bps = bpm_ / 60.0f;
    const float swing_frac = clampf(swing_pct_, 50.0f, 68.0f) * 0.01f;
    float eval_beat = song_beat_ - (static_cast<float>(micro_shift_ms_) * 0.001f) * bps;
    while (eval_beat < 0.0f) eval_beat += loop_beats;
    while (eval_beat >= loop_beats) eval_beat -= loop_beats;
    float eighth_pos = eval_beat * 2.0f;
    int eighth_idx = static_cast<int>(floorf(eighth_pos));
    int sub = ((eighth_pos - static_cast<float>(eighth_idx)) >= swing_frac) ? 1 : 0;
    return (eighth_idx * 2 + sub) % sc;
}

int Studio::current_step_16() const {
    return current_step_seq() & 15;
}

void Studio::push_master_fx() {
    dsp_.set_master_fx(master_lpf_, master_reso_, master_hpf_, master_rev_, master_dly_, bpm_);
}

void Studio::reset_master_fx_neutral() {
    master_lpf_ = 1.0f;
    master_reso_ = 0.14f;
    master_hpf_ = 0.0f;
    master_rev_ = 0.12f;
    master_dly_ = 0.0f;
    push_master_fx();
}

void Studio::set_master_fx_state(float lpf, float reso, float hpf, float rev, float dly) {
    master_lpf_ = clampf(lpf, 0.0f, 1.0f);
    master_reso_ = clampf(reso, 0.0f, 0.92f);
    master_hpf_ = clampf(hpf, 0.0f, 1.0f);
    master_rev_ = clampf(rev, 0.0f, 0.95f);
    master_dly_ = clampf(dly, 0.0f, 0.92f);
    push_master_fx();
}

void Studio::set_synth_env(float atk_ms, float dec_ms) {
    synth_attack_ms_ = clampf(atk_ms, 2.0f, 450.0f);
    synth_decay_ms_ = clampf(dec_ms, 40.0f, 1800.0f);
}

void Studio::set_playing(bool p, bool with_count_in) {
    playing_ = p;
    if (p) {
        song_beat_ = with_count_in ? -4.0f : 0.0f;
        last_step_ = -1;
        last_click_beat_ = -999;
        edit_cursor_active_ = false;
    } else {
        recording_ = false;
    }
}

void Studio::set_recording(bool r) {
    recording_ = r;
}

void Studio::set_bpm(float b) {
    bpm_ = clampf(b, 60.0f, 190.0f);
    push_master_fx();
}

void Studio::set_swing_pct(float s) {
    swing_pct_ = clampf(s, 50.0f, 68.0f);
}

void Studio::set_quant_strength(QuantizeStrength q) {
    quant_strength_ = q;
}

void Studio::set_micro_shift_ms(int8_t ms) {
    micro_shift_ms_ = static_cast<int8_t>(clampi(ms, -15, 15));
}

void Studio::set_console_mode(ConsoleMode m) {
    console_mode_ = m;
    sync_knob_targets();
}

void Studio::toggle_bed_mute() {
    bed_muted_ = !bed_muted_;
    show_toast(bed_muted_ ? "Backing Bed Muted" : "Backing Bed Active", 1.1f);
}

void Studio::toggle_track_mute(int tr) {
    if (tr < 0 || tr >= kNumTracks) return;
    track_muted_[tr] = !track_muted_[tr];
    dsp_.trigger_click(!track_muted_[tr], 0.25f);
}

void Studio::set_edit_step(int st, bool active) {
    int sc = clampi(seqs_[active_seq_].step_count, 16, kSeqMaxSteps);
    edit_step_ = ((st % sc) + sc) % sc;
    edit_cursor_active_ = active;
}

void Studio::step_edit_cursor(int dir) {
    int sc = clampi(seqs_[active_seq_].step_count, 16, kSeqMaxSteps);
    if (!edit_cursor_active_ && playing_ && song_beat_ >= 0.0f) {
        edit_step_ = current_step_seq();
    }
    edit_step_ = (edit_step_ + dir + sc) % sc;
    edit_cursor_active_ = true;
    bool has_note = false;
    for (int t = 0; t < kNumTracks; ++t) {
        if (seqs_[active_seq_].tracks[t][edit_step_].pad_mask != 0) { has_note = true; break; }
    }
    if (has_note) trigger_step_audio(edit_step_);
    else dsp_.trigger_click(false, 0.16f);

    char buf[36];
    snprintf(buf, sizeof(buf), "Step %d / %d (ERASE to delete)", edit_step_ + 1, sc);
    show_toast(buf, 1.0f);
}

void Studio::set_selected_pad(int p) {
    selected_pad_ = clampi(p, 0, kNumPads - 1);
    sync_knob_targets();
}

void Studio::toggle_sample_page() {
    sample_page_ = (sample_page_ + 1) % 2;
    sync_knob_targets();
    show_toast(sample_page_ == 0 ? "Sample Page 1: Start/End/Tune" : "Sample Page 2: Atk/Dec/Level", 1.2f);
}

void Studio::trigger_slot_direct(int slot, uint8_t velocity, int flash_pad) {
    slot = clampi(slot, 0, kTotalSlots - 1);
    uint8_t vel = full_level_on_ ? 127 : clampi(velocity, 20, 127);
    dsp_.trigger_pad(slot, pads_[slot], static_cast<float>(vel) / 127.0f, 1.0f);
    if (flash_pad >= 0 && flash_pad < kNumPads) pad_flash_[flash_pad] = 1.0f;
}

void Studio::trigger_synth_chord(int chord_idx, SynthWave wave, float vel,
                                 bool hold_sustain, int note_tag) {
    // Musical Dm7 -> G9 -> Cmaj7 -> A7 voicings (matching the 1977 Fender Rhodes key!)
    static const float kChords[4][4] = {
        {146.83f, 174.61f, 220.00f, 261.63f}, // Dm7
        {196.00f, 246.94f, 293.66f, 349.23f}, // G7
        {130.81f, 164.81f, 196.00f, 246.94f}, // Cmaj7
        {110.00f, 138.59f, 196.00f, 220.00f}, // A7
    };
    const float* notes = kChords[chord_idx & 3];
    static const float kPans[4] = {-0.32f, 0.28f, -0.14f, 0.18f};
    float sus = hold_sustain ? 0.62f : 0.0f;
    for (int i = 0; i < 4; ++i) {
        dsp_.trigger_synth(notes[i], wave, vel, 0.34f, kPans[i], -1, note_tag,
                           synth_attack_ms_, synth_decay_ms_, sus, 95.0f,
                           1.0f, 0.14f, hold_sustain);
    }
}

void Studio::release_synth_tag(int note_tag) {
    dsp_.release_tag(note_tag);
}

void Studio::trigger_kit_pad(int phys_pad, uint8_t velocity, bool record_if_armed) {
    phys_pad = clampi(phys_pad, 0, kNumPads - 1);
    int slot = physical_to_kit_slot(phys_pad);
    trigger_slot_record(slot, velocity, phys_pad, record_if_armed);
}

void Studio::trigger_slot_record(int slot, uint8_t velocity, int flash_pad, bool record_if_armed) {
    slot = clampi(slot, 0, kNumPads - 1);
    uint8_t vel = full_level_on_ ? 127 : clampi(velocity, 16, 127);
    dsp_.trigger_pad(slot, pads_[slot], static_cast<float>(vel) / 127.0f, 1.0f);
    if (flash_pad >= 0 && flash_pad < kNumPads) pad_flash_[flash_pad] = 1.0f;

    if (record_if_armed && recording_ && playing_ && song_beat_ >= 0.0f) {
        SequenceData& seq = seqs_[active_seq_];
        int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
        float exact_step = song_beat_ * 4.0f;
        int nearest = static_cast<int>(floorf(exact_step + 0.5f));
        float step_err = exact_step - static_cast<float>(nearest);
        float sec_per_step = 15.0f / bpm_;
        float raw_off_ms = step_err * sec_per_step * 1000.0f;

        int step = ((nearest % sc) + sc) % sc;
        float stored_off = raw_off_ms;
        if (quant_strength_ == QuantizeStrength::Full100) stored_off = 0.0f;
        else if (quant_strength_ == QuantizeStrength::Half50) stored_off = raw_off_ms * 0.5f;

        last_hit_offset_ms_ = static_cast<int8_t>(clampi(static_cast<int>(roundf(raw_off_ms)), -45, 45));
        last_hit_vel_ = vel;
        last_hit_timer_ = 1.6f;

        int tr = pads_[slot].track_idx % kNumTracks;
        StepCell& cell = seq.tracks[tr][step];
        uint16_t bit = static_cast<uint16_t>(1u << slot);
        bool is_new = (cell.pad_mask & bit) == 0;
        cell.pad_mask |= bit;
        cell.vel = vel;
        cell.micro_ms = static_cast<int8_t>(clampi(static_cast<int>(roundf(stored_off)), -45, 45));

        if (is_new) {
            if (undo_len_ >= kMaxUndo) {
                memmove(undo_buf_, undo_buf_ + 1, sizeof(UndoRecord) * (kMaxUndo - 1));
                undo_len_ = kMaxUndo - 1;
            }
            undo_buf_[undo_len_++] = {
                static_cast<uint8_t>(active_seq_), static_cast<uint8_t>(tr),
                static_cast<uint8_t>(step), static_cast<uint8_t>(slot),
                cell.vel, cell.micro_ms, true
            };
            redo_len_ = 0;
        }
    }
}

bool Studio::toggle_step_for_slot(int step_0_15, uint8_t pad_slot, uint8_t vel) {
    step_0_15 &= 15;
    pad_slot = static_cast<uint8_t>(clampi(pad_slot, 0, kNumPads - 1));
    int tr = pads_[pad_slot].track_idx % kNumTracks;
    uint16_t bit = static_cast<uint16_t>(1u << pad_slot);
    SequenceData& seq = seqs_[active_seq_];

    bool was_on = (seq.tracks[tr][step_0_15].pad_mask & bit) != 0;
    for (int bar = 0; bar < 2; ++bar) {
        int s = step_0_15 + bar * 16;
        if (was_on) {
            seq.tracks[tr][s].pad_mask &= static_cast<uint16_t>(~bit);
        } else {
            seq.tracks[tr][s].pad_mask |= bit;
            seq.tracks[tr][s].vel = vel;
            seq.tracks[tr][s].micro_ms = 0;
        }
    }
    return !was_on;
}

bool Studio::has_step_for_slot(int step_0_15, uint8_t pad_slot) const {
    step_0_15 &= 15;
    pad_slot = static_cast<uint8_t>(clampi(pad_slot, 0, kNumPads - 1));
    int tr = pads_[pad_slot].track_idx % kNumTracks;
    uint16_t bit = static_cast<uint16_t>(1u << pad_slot);
    return (seqs_[active_seq_].tracks[tr][step_0_15].pad_mask & bit) != 0;
}

int Studio::count_steps_for_slot(uint8_t pad_slot) const {
    int c = 0;
    for (int s = 0; s < 16; ++s) {
        if (has_step_for_slot(s, pad_slot)) c++;
    }
    return c;
}

uint16_t Studio::step_mask_for_slot(uint8_t pad_slot) const {
    uint16_t m = 0;
    for (int s = 0; s < 16; ++s) {
        if (has_step_for_slot(s, pad_slot)) m |= static_cast<uint16_t>(1u << s);
    }
    return m;
}

void Studio::apply_ascii_lane(uint8_t pad_slot, const char* pattern16) {
    if (!pattern16) return;
    pad_slot = static_cast<uint8_t>(clampi(pad_slot, 0, kNumPads - 1));
    int tr = pads_[pad_slot].track_idx % kNumTracks;
    uint16_t bit = static_cast<uint16_t>(1u << pad_slot);
    SequenceData& seq = seqs_[active_seq_];

    for (int i = 0; i < 16; ++i) {
        char ch = pattern16[i];
        if (!ch) break;
        bool on = (ch == 'x' || ch == 'X' || ch == 'o');
        uint8_t vel = (ch == 'X') ? 124 : (ch == 'o' ? 66 : 108);
        for (int bar = 0; bar < 2; ++bar) {
            int s = i + bar * 16;
            if (on) {
                seq.tracks[tr][s].pad_mask |= bit;
                seq.tracks[tr][s].vel = vel;
                seq.tracks[tr][s].micro_ms = 0;
            } else {
                seq.tracks[tr][s].pad_mask &= static_cast<uint16_t>(~bit);
            }
        }
    }
}

void Studio::clear_active_sequence() {
    memset(seqs_[active_seq_].tracks, 0, sizeof(seqs_[active_seq_].tracks));
    seqs_[active_seq_].step_count = kSeqSteps2Bar;
    undo_len_ = 0;
    redo_len_ = 0;
    edit_step_ = 0;
    edit_cursor_active_ = false;
}

void Studio::double_active_sequence() {
    SequenceData& seq = seqs_[active_seq_];
    if (seq.step_count >= kSeqMaxSteps) {
        show_toast("Already 4 bars (64 steps)", 1.3f);
        return;
    }
    for (int tr = 0; tr < kNumTracks; ++tr) {
        for (int s = 0; s < kSeqSteps2Bar; ++s) {
            seq.tracks[tr][s + kSeqSteps2Bar] = seq.tracks[tr][s];
        }
    }
    seq.step_count = kSeqMaxSteps;
    show_toast("Doubled Sequence: 2 -> 4 bars", 1.5f);
}

void Studio::erase_step_at(int step) {
    SequenceData& seq = seqs_[active_seq_];
    int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
    step = ((step % sc) + sc) % sc;
    bool removed = false;
    for (int tr = 0; tr < kNumTracks; ++tr) {
        StepCell& cell = seq.tracks[tr][step];
        if (cell.pad_mask == 0) continue;
        for (int s = 0; s < kNumPads; ++s) {
            uint16_t bit = static_cast<uint16_t>(1u << s);
            if (cell.pad_mask & bit) {
                if (undo_len_ >= kMaxUndo) {
                    memmove(undo_buf_, undo_buf_ + 1, sizeof(UndoRecord) * (kMaxUndo - 1));
                    undo_len_ = kMaxUndo - 1;
                }
                undo_buf_[undo_len_++] = {
                    static_cast<uint8_t>(active_seq_), static_cast<uint8_t>(tr),
                    static_cast<uint8_t>(step), static_cast<uint8_t>(s),
                    cell.vel, cell.micro_ms, false
                };
                redo_len_ = 0;
                removed = true;
            }
        }
        cell.pad_mask = 0;
    }
    if (removed) dsp_.trigger_click(false, 0.24f);
}

void Studio::erase_pad_slot_all(int slot) {
    slot = clampi(slot, 0, kNumPads - 1);
    SequenceData& seq = seqs_[active_seq_];
    uint16_t bit = static_cast<uint16_t>(1u << slot);
    int cleared = 0;
    for (int tr = 0; tr < kNumTracks; ++tr) {
        for (int st = 0; st < seq.step_count; ++st) {
            StepCell& cell = seq.tracks[tr][st];
            if (cell.pad_mask & bit) {
                if (undo_len_ >= kMaxUndo) {
                    memmove(undo_buf_, undo_buf_ + 1, sizeof(UndoRecord) * (kMaxUndo - 1));
                    undo_len_ = kMaxUndo - 1;
                }
                undo_buf_[undo_len_++] = {
                    static_cast<uint8_t>(active_seq_), static_cast<uint8_t>(tr),
                    static_cast<uint8_t>(st), static_cast<uint8_t>(slot),
                    cell.vel, cell.micro_ms, false
                };
                redo_len_ = 0;
                cell.pad_mask &= static_cast<uint16_t>(~bit);
                cleared++;
            }
        }
    }
    erase_used_ = true;
    if (cleared > 0) {
        dsp_.trigger_click(false, 0.24f);
        char msg[40];
        snprintf(msg, sizeof(msg), "Cleared %s (%d hits)", pads_[slot].name, cleared);
        show_toast(msg, 1.3f);
    }
}

void Studio::undo_last() {
    if (undo_len_ <= 0) { show_toast("Nothing to Undo", 1.0f); return; }
    UndoRecord r = undo_buf_[--undo_len_];
    StepCell& cell = seqs_[r.seq_idx].tracks[r.track_idx][r.step];
    uint16_t bit = static_cast<uint16_t>(1u << r.pad_slot);
    if (r.was_add) {
        cell.pad_mask &= static_cast<uint16_t>(~bit);
    } else {
        cell.pad_mask |= bit;
        cell.vel = r.prev_vel ? r.prev_vel : 104;
        cell.micro_ms = r.prev_micro_ms;
    }
    if (redo_len_ < kMaxUndo) redo_buf_[redo_len_++] = r;
    dsp_.trigger_click(false, 0.22f);
    show_toast("Undo applied", 1.0f);
}

void Studio::redo_last() {
    if (redo_len_ <= 0) { show_toast("Nothing to Redo", 1.0f); return; }
    UndoRecord r = redo_buf_[--redo_len_];
    StepCell& cell = seqs_[r.seq_idx].tracks[r.track_idx][r.step];
    uint16_t bit = static_cast<uint16_t>(1u << r.pad_slot);
    if (r.was_add) {
        cell.pad_mask |= bit;
        cell.vel = r.prev_vel ? r.prev_vel : 104;
        cell.micro_ms = r.prev_micro_ms;
    } else {
        cell.pad_mask &= static_cast<uint16_t>(~bit);
    }
    if (undo_len_ < kMaxUndo) undo_buf_[undo_len_++] = r;
    dsp_.trigger_click(true, 0.22f);
    show_toast("Redo applied", 1.0f);
}

void Studio::handle_tap_tempo() {
    if (time_sec_ - last_tap_time_ > 2.2f) tap_count_ = 0;
    last_tap_time_ = time_sec_;
    if (tap_count_ < 4) {
        tap_times_[tap_count_++] = time_sec_;
    } else {
        tap_times_[0] = tap_times_[1];
        tap_times_[1] = tap_times_[2];
        tap_times_[2] = tap_times_[3];
        tap_times_[3] = time_sec_;
    }
    if (tap_count_ >= 2) {
        float avg = (tap_times_[tap_count_ - 1] - tap_times_[0]) / static_cast<float>(tap_count_ - 1);
        if (avg > 0.25f && avg < 1.5f) {
            set_bpm(roundf(60.0f / avg));
            char buf[24];
            snprintf(buf, sizeof(buf), "Tap: %d BPM", static_cast<int>(bpm_));
            show_toast(buf, 1.1f);
        }
    }
    dsp_.trigger_click(true, 0.28f);
}

void Studio::active_chrome(ChromeSpec& out) const {
    const LessonSpec& l = active_lesson();
    out = l.chrome;
    if (l.widget != WidgetKind::Playground) return;

    // Dynamic Playground knob assignments per MPC ConsoleMode
    out.knob_count = 0;
    if (console_mode_ == ConsoleMode::Seq) {
        out.knob_count = 3;
        out.knobs[0] = {KnobParam::Quantize,  "Snap"};
        out.knobs[1] = {KnobParam::MasterLpf, "Filter"};
        out.knobs[2] = {KnobParam::Swing,     "Swing"};
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Topics");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Preset");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    } else if (console_mode_ == ConsoleMode::TimeCorrect) {
        out.knob_count = 3;
        out.knobs[0] = {KnobParam::Quantize,   "Snap"};
        out.knobs[1] = {KnobParam::MicroShift, "Shift"};
        out.knobs[2] = {KnobParam::Swing,      "Swing"};
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Preset");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    } else if (console_mode_ == ConsoleMode::Sample) {
        out.knob_count = 3;
        if (sample_page_ == 0) {
            out.knobs[0] = {KnobParam::PadStart, "Start"};
            out.knobs[1] = {KnobParam::PadEnd,   "End"};
            out.knobs[2] = {KnobParam::PadTune,  "Tune"};
        } else {
            out.knobs[0] = {KnobParam::PadAttack, "Attack"};
            out.knobs[1] = {KnobParam::PadDecay,  "Decay"};
            out.knobs[2] = {KnobParam::PadLevel,  "Level"};
        }
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Page");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    } else { // Mute
        out.knob_count = 0;
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Preset");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    }
}

bool Studio::is_button_enabled(Button btn) const {
    if (btn == Button::Power || btn == Button::Shift ||
        btn == Button::B1 || btn == Button::B2 || btn == Button::B3) {
        return true;
    }
    ChromeSpec ch;
    active_chrome(ch);
    return (ch.enabled_buttons & btn_bit(btn)) != 0;
}

float Studio::get_param_norm(KnobParam param) const {
    const PadParams& sp = pads_[selected_pad_];
    uint32_t slen = samples_.is_loaded(selected_pad_) ? samples_.slot(selected_pad_).frames : 1u;
    if (slen == 0) slen = 1u;

    switch (param) {
        case KnobParam::Bpm:          return clampf((bpm_ - 60.0f) / 115.0f, 0.0f, 1.0f);
        case KnobParam::Swing:        return clampf((swing_pct_ - 50.0f) / 18.0f, 0.0f, 1.0f);
        case KnobParam::Quantize:     return static_cast<float>(quant_strength_) * 0.5f;
        case KnobParam::MasterLpf:    return master_lpf_;
        case KnobParam::MasterReso:   return clampf(master_reso_ / 0.88f, 0.0f, 1.0f);
        case KnobParam::MasterHpf:    return master_hpf_;
        case KnobParam::SynthAttack:  return clampf((synth_attack_ms_ - 2.0f) / 448.0f, 0.0f, 1.0f);
        case KnobParam::SynthDecay:   return clampf((synth_decay_ms_ - 40.0f) / 1760.0f, 0.0f, 1.0f);
        case KnobParam::MasterDelay:  return clampf(master_dly_ / 0.85f, 0.0f, 1.0f);
        case KnobParam::MasterReverb: return clampf(master_rev_ / 0.85f, 0.0f, 1.0f);
        case KnobParam::BedLevel:     return clampf(pads_[16].level, 0.0f, 1.0f);
        case KnobParam::MicroShift:   return clampf((static_cast<float>(micro_shift_ms_) + 15.0f) / 30.0f, 0.0f, 1.0f);
        case KnobParam::PadStart:     return clampf(static_cast<float>(sp.start_frame) / slen, 0.0f, 0.9f);
        case KnobParam::PadEnd:       return (sp.end_frame > 0) ? clampf(static_cast<float>(sp.end_frame) / slen, 0.1f, 1.0f) : 1.0f;
        case KnobParam::PadTune:      return clampf((sp.tune_semi + 12.0f) / 24.0f, 0.0f, 1.0f);
        case KnobParam::PadAttack:    return clampf(sp.attack_ms / 120.0f, 0.0f, 1.0f);
        case KnobParam::PadDecay:     return (sp.decay_ms > 5.0f) ? clampf(sp.decay_ms / 2000.0f, 0.0f, 1.0f) : 1.0f;
        case KnobParam::PadLevel:     return clampf(sp.level / 1.15f, 0.0f, 1.0f);
        default: return 0.0f;
    }
}

void Studio::apply_param_norm(KnobParam param, float norm) {
    norm = clampf(norm, 0.0f, 1.0f);
    PadParams& sp = pads_[selected_pad_];
    uint32_t slen = samples_.is_loaded(selected_pad_) ? samples_.slot(selected_pad_).frames : 44100u;

    switch (param) {
        case KnobParam::Bpm:
            set_bpm(roundf(60.0f + norm * 115.0f));
            break;
        case KnobParam::Swing:
            set_swing_pct(roundf(50.0f + norm * 18.0f));
            break;
        case KnobParam::Quantize:
            quant_strength_ = (norm < 0.33f) ? QuantizeStrength::Off
                            : (norm < 0.67f ? QuantizeStrength::Half50 : QuantizeStrength::Full100);
            break;
        case KnobParam::MasterLpf:
            master_lpf_ = norm;
            push_master_fx();
            break;
        case KnobParam::MasterReso:
            master_reso_ = norm * 0.88f;
            push_master_fx();
            break;
        case KnobParam::MasterHpf:
            master_hpf_ = norm;
            push_master_fx();
            break;
        case KnobParam::SynthAttack:
            synth_attack_ms_ = 2.0f + norm * 448.0f;
            break;
        case KnobParam::SynthDecay:
            synth_decay_ms_ = 40.0f + norm * 1760.0f;
            break;
        case KnobParam::MasterDelay:
            master_dly_ = norm * 0.85f;
            push_master_fx();
            break;
        case KnobParam::MasterReverb:
            master_rev_ = norm * 0.85f;
            push_master_fx();
            break;
        case KnobParam::BedLevel:
            pads_[16].level = norm;
            break;
        case KnobParam::MicroShift:
            micro_shift_ms_ = static_cast<int8_t>(clampi(static_cast<int>(roundf(norm * 30.0f - 15.0f)), -15, 15));
            break;
        case KnobParam::PadStart:
            sp.start_frame = static_cast<uint32_t>(norm * 0.85f * slen);
            if (sp.end_frame > 0 && sp.start_frame + 256 >= sp.end_frame) {
                sp.start_frame = (sp.end_frame > 256) ? (sp.end_frame - 256) : 0;
            }
            break;
        case KnobParam::PadEnd:
            sp.end_frame = static_cast<uint32_t>(clampf(norm, 0.1f, 1.0f) * slen);
            if (sp.end_frame <= sp.start_frame + 256) sp.end_frame = sp.start_frame + 256;
            break;
        case KnobParam::PadTune:
            sp.tune_semi = roundf((norm * 24.0f - 12.0f) * 2.0f) * 0.5f;
            break;
        case KnobParam::PadAttack:
            sp.attack_ms = norm * 120.0f;
            break;
        case KnobParam::PadDecay:
            sp.decay_ms = (norm > 0.96f) ? 0.0f : (25.0f + norm * 1975.0f);
            break;
        case KnobParam::PadLevel:
            sp.level = clampf(norm * 1.15f, 0.05f, 1.15f);
            break;
        default:
            break;
    }
}

void Studio::format_param_value(KnobParam param, char* out, size_t cap) const {
    if (!out || cap == 0) return;
    const PadParams& sp = pads_[selected_pad_];
    switch (param) {
        case KnobParam::Bpm:
            snprintf(out, cap, "%d BPM", static_cast<int>(bpm_ + 0.5f));
            break;
        case KnobParam::Swing:
            snprintf(out, cap, "%d%%", static_cast<int>(swing_pct_ + 0.5f));
            break;
        case KnobParam::Quantize:
            str_copy(out, cap, quant_strength_ == QuantizeStrength::Off ? "OFF"
                             : (quant_strength_ == QuantizeStrength::Half50 ? "50%" : "100%"));
            break;
        case KnobParam::MasterLpf: {
            float hz = norm_to_lpf_hz_ui(master_lpf_);
            if (hz >= 1000.0f) snprintf(out, cap, "%.1fk", hz / 1000.0f);
            else snprintf(out, cap, "%dHz", static_cast<int>(hz + 0.5f));
            break;
        }
        case KnobParam::MasterReso:
            snprintf(out, cap, "%d%%", static_cast<int>((master_reso_ / 0.88f) * 100.0f + 0.5f));
            break;
        case KnobParam::MasterHpf:
            snprintf(out, cap, "%d%%", static_cast<int>(master_hpf_ * 100.0f + 0.5f));
            break;
        case KnobParam::SynthAttack:
            snprintf(out, cap, "%dms", static_cast<int>(synth_attack_ms_ + 0.5f));
            break;
        case KnobParam::SynthDecay:
            snprintf(out, cap, "%dms", static_cast<int>(synth_decay_ms_ + 0.5f));
            break;
        case KnobParam::MasterDelay:
            snprintf(out, cap, "%d%%", static_cast<int>((master_dly_ / 0.85f) * 100.0f + 0.5f));
            break;
        case KnobParam::MasterReverb:
            snprintf(out, cap, "%d%%", static_cast<int>((master_rev_ / 0.85f) * 100.0f + 0.5f));
            break;
        case KnobParam::BedLevel:
            snprintf(out, cap, "%d%%", static_cast<int>(pads_[16].level * 100.0f + 0.5f));
            break;
        case KnobParam::MicroShift:
            snprintf(out, cap, "%+dms", micro_shift_ms_);
            break;
        case KnobParam::PadStart: {
            int ms = static_cast<int>((sp.start_frame * 1000u) / kSampleRate);
            if (ms >= 1000) snprintf(out, cap, "%.1fs", ms / 1000.0f);
            else snprintf(out, cap, "%dms", ms);
            break;
        }
        case KnobParam::PadEnd: {
            uint32_t ef = sp.end_frame;
            if (ef == 0 && samples_.is_loaded(selected_pad_)) ef = samples_.slot(selected_pad_).frames;
            int ms = static_cast<int>((ef * 1000u) / kSampleRate);
            if (ms >= 1000) snprintf(out, cap, "%.1fs", ms / 1000.0f);
            else snprintf(out, cap, "%dms", ms);
            break;
        }
        case KnobParam::PadTune:
            snprintf(out, cap, "%+.1f", sp.tune_semi);
            break;
        case KnobParam::PadAttack:
            snprintf(out, cap, "%dms", static_cast<int>(sp.attack_ms + 0.5f));
            break;
        case KnobParam::PadDecay:
            if (sp.decay_ms <= 5.0f) str_copy(out, cap, "Full");
            else if (sp.decay_ms >= 1000.0f) snprintf(out, cap, "%.1fs", sp.decay_ms / 1000.0f);
            else snprintf(out, cap, "%dms", static_cast<int>(sp.decay_ms + 0.5f));
            break;
        case KnobParam::PadLevel:
            snprintf(out, cap, "%d%%", static_cast<int>((sp.level / 1.15f) * 100.0f + 0.5f));
            break;
        default:
            out[0] = '\0';
            break;
    }
}

void Studio::sync_knob_targets() {
    ChromeSpec ch;
    active_chrome(ch);
    for (int k = 0; k < 3; ++k) {
        knob_enter_raw_[k] = knob_pickups_[k].raw_pos;
        if (k < ch.knob_count) {
            float v = get_param_norm(ch.knobs[k].param);
            knob_pickups_[k].param_val = v;
            float raw_n = static_cast<float>(knob_pickups_[k].raw_pos) / 127.0f;
            knob_pickups_[k].hooked = (fabsf_mm(raw_n - v) <= 0.045f);
        } else {
            knob_pickups_[k].param_val = 0.0f;
            knob_pickups_[k].hooked = true;
        }
    }
}

void Studio::finish_boot_splash() {
    if (view_ != ViewMode::BootSplash) return;
    view_ = (profile_.intro_dismissed == 0) ? ViewMode::Welcome : ViewMode::Lesson;
}

void Studio::select_lesson(uint8_t idx) {
    if (idx >= course_.lesson_count) idx = 0;
    lesson_idx_ = idx;
    profile_.last_lesson = idx;
    profile_dirty_ = true;

    const LessonSpec& l = course_.lessons[idx];
    if (!l.carry_pattern && l.default_bpm > 40.0f) {
        bpm_ = l.default_bpm;
    } else if (bpm_ < 60.0f || bpm_ > 190.0f) {
        bpm_ = l.default_bpm > 40.0f ? l.default_bpm : 90.0f;
    }

    dsp_.stop_all_voices();
    dsp_.stop_demo();
    dsp_.clear_fx_buffers();
    reset_master_fx_neutral();
    view_ = ViewMode::Lesson;
    console_mode_ = ConsoleMode::Seq;
    topics_cursor_ = idx;
    why_scroll_ = 0;
    toast_timer_ = 0.0f;
    toast_text_[0] = '\0';

    active_widget_ = widget_for(l.widget);
    WidgetContext ctx{*this, l, wstate_};
    active_widget_->on_enter(ctx);
    sync_knob_targets();
}

void Studio::advance_lesson() {
    if (lesson_idx_ + 1 < course_.lesson_count) {
        select_lesson(static_cast<uint8_t>(lesson_idx_ + 1));
    } else {
        open_view(ViewMode::Topics);
    }
}

void Studio::mark_current_lesson_completed() {
    uint16_t bit = static_cast<uint16_t>(1u << (lesson_idx_ & 15));
    if ((profile_.completed_mask & bit) == 0) {
        profile_.completed_mask |= bit;
        profile_dirty_ = true;
    }
    dsp_.trigger_click(true, 0.28f);
}

void Studio::open_view(ViewMode v) {
    toast_timer_ = 0.0f;
    toast_text_[0] = '\0';
    if (v == ViewMode::PowerMenu && view_ != ViewMode::PowerMenu) {
        prev_view_ = view_;
        power_confirm_ = false;
        power_cursor_ = 1;
    } else if (v == ViewMode::Settings && view_ != ViewMode::Settings) {
        prev_view_ = view_;
        credits_view_ = false;
        settings_reset_confirm_ = false;
    } else if (v == ViewMode::WhyCard) {
        why_lesson_idx_ = (view_ == ViewMode::Topics)
            ? static_cast<uint8_t>(clampi(topics_cursor_, 0, course_.lesson_count - 1))
            : lesson_idx_;
        prev_view_ = (view_ == ViewMode::Topics) ? ViewMode::Lesson : view_;
        why_scroll_ = 0;
    } else if (v == ViewMode::Topics) {
        topics_cursor_ = lesson_idx_;
    }
    view_ = v;
}

void Studio::run_groove_check() {
    evaluate_groove(seqs_[active_seq_], swing_pct_, report_);
    view_ = ViewMode::GrooveCheck;
}

void Studio::execute_power_selection() {
    if (power_cursor_ == 0) {
        power_confirm_ = false;
        view_ = prev_view_;
        dsp_.trigger_click(false, 0.25f);
    } else if (power_cursor_ == 1) {
        power_confirm_ = false;
        exit_action_ = ExitAction::LaunchMpcApp;
    } else if (power_cursor_ == 2) {
        power_confirm_ = false;
        exit_action_ = ExitAction::ReturnToSelector;
    } else if (power_cursor_ == 3) {
        if (!power_confirm_) { power_confirm_ = true; dsp_.trigger_click(true, 0.30f); }
        else { power_confirm_ = false; exit_action_ = ExitAction::Reboot; }
    } else if (power_cursor_ == 4) {
        if (!power_confirm_) { power_confirm_ = true; dsp_.trigger_click(true, 0.30f); }
        else { power_confirm_ = false; exit_action_ = ExitAction::PowerOff; }
    }
}

void Studio::activate_settings_row(int dir) {
    if (settings_cursor_ != 6) settings_reset_confirm_ = false;
    switch (settings_cursor_) {
        case 0: // Theme (Dark Slate / Warm Paper)
            profile_.theme = (profile_.theme == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.26f);
            break;
        case 1: // Card Font Size (Normal 10px / Large 13px / XL 16px)
            profile_.font_size = static_cast<uint8_t>((profile_.font_size + (dir >= 0 ? 1 : 2)) % 3);
            profile_dirty_ = true;
            why_scroll_ = 0;
            dsp_.trigger_click(true, 0.26f);
            break;
        case 2: // Pad Posture (Standard / Mirrored)
            profile_.layout = (profile_.layout == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.26f);
            break;
        case 3: // Metronome Click (during Live Record & Playground)
            profile_.metronome_on = (profile_.metronome_on == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(profile_.metronome_on != 0, 0.26f);
            break;
        case 4: // Audio Credits (CC-BY-4.0 / GS-v2.0 Provenance)
            credits_view_ = true;
            credits_scroll_ = 0;
            dsp_.trigger_click(true, 0.26f);
            break;
        case 5: // Clear Active Beat
            clear_active_sequence();
            show_toast("Active beat cleared!", 1.4f);
            dsp_.trigger_click(false, 0.28f);
            break;
        case 6: // Reset Lesson Progress
            if (!settings_reset_confirm_) {
                settings_reset_confirm_ = true;
                show_toast("Press B3 again to reset progress", 1.8f);
                dsp_.trigger_click(false, 0.24f);
            } else {
                settings_reset_confirm_ = false;
                profile_.completed_mask = 0;
                profile_dirty_ = true;
                show_toast("Lesson progress reset", 1.5f);
                dsp_.trigger_click(true, 0.30f);
            }
            break;
        case 7: // Intro Screen On Boot (Show / Skipped)
            profile_.intro_dismissed = (profile_.intro_dismissed == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.26f);
            break;
        default:
            break;
    }
}

void Studio::on_pad(int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= kNumPads) return;

    // Always allow sustained synth pad releases through even if a modal opened mid-hold!
    if (!pressed) {
        release_synth_tag(100 + pad);
        if (view_ == ViewMode::Lesson && active_widget_) {
            WidgetContext ctx{*this, active_lesson(), wstate_};
            active_widget_->on_pad(ctx, pad, velocity, false);
        }
        return;
    }

    if (view_ == ViewMode::BootSplash) {
        finish_boot_splash();
        return;
    }

    if (view_ == ViewMode::Welcome) {
        view_ = ViewMode::Lesson;
        dsp_.trigger_click(true, 0.24f);
        return;
    }

    if (view_ == ViewMode::PowerMenu) {
        if (pad < 5) {
            power_cursor_ = pad;
            execute_power_selection();
        }
        return;
    }

    // Global SHIFT + P16 opens Settings from Topics, WhyCard, GrooveCheck, AND Lesson!
    if (shift_held_ && pad == 15 && view_ != ViewMode::Settings) {
        open_view(ViewMode::Settings);
        dsp_.trigger_click(true, 0.26f);
        return;
    }

    if (view_ == ViewMode::Topics) {
        if (pad < course_.lesson_count) {
            select_lesson(static_cast<uint8_t>(pad));
        }
        return;
    }

    if (view_ == ViewMode::Settings || view_ == ViewMode::WhyCard || view_ == ViewMode::GrooveCheck) {
        trigger_kit_pad(pad, velocity, false);
        return;
    }

    // Global official SHIFT + Pad shortcuts inside LiveRecBridge & Playground
    if (shift_held_) {
        if (active_lesson().widget == WidgetKind::Playground ||
            (active_lesson().widget == WidgetKind::PadLab &&
             active_lesson().pad_lab_sub == PadLabSub::LiveRecBridge)) {
            if (pad == 0) {
                full_level_on_ = !full_level_on_;
                show_toast(full_level_on_ ? "Full Level ON (127)" : "Full Level OFF (Dynamics)", 1.3f);
                return;
            }
            if (pad == 2) {
                double_active_sequence();
                return;
            }
            if (pad == 3) {
                count_in_on_ = !count_in_on_;
                show_toast(count_in_on_ ? "Count-In ON (4 beats)" : "Count-In OFF", 1.3f);
                return;
            }
            if (pad == 9) {
                int q = (static_cast<int>(quant_strength_) + 1) % 3;
                quant_strength_ = static_cast<QuantizeStrength>(q);
                sync_knob_targets();
                show_toast(q == 0 ? "Snap: OFF" : (q == 1 ? "Snap: 50%" : "Snap: 100%"), 1.2f);
                return;
            }
            if (pad == 13 && active_lesson().widget == WidgetKind::Playground) {
                set_console_mode(console_mode_ == ConsoleMode::TimeCorrect ? ConsoleMode::Seq : ConsoleMode::TimeCorrect);
                show_toast("Time Correct (SHIFT+P14)", 1.3f);
                return;
            }
        }
    }

    if (active_widget_) {
        WidgetContext ctx{*this, active_lesson(), wstate_};
        active_widget_->on_pad(ctx, pad, velocity, pressed);
    }
}

void Studio::on_aftertouch(int pad, uint8_t pressure) {
    (void)pad;
    (void)pressure;
}

void Studio::on_button(Button btn, bool pressed) {
    if (btn == Button::Shift) { shift_held_ = pressed; return; }
    if (btn == Button::Erase) {
        erase_held_ = pressed;
        if (!pressed) {
            if (!erase_used_ && view_ == ViewMode::Lesson && is_button_enabled(Button::Erase) && active_widget_) {
                WidgetContext ctx{*this, active_lesson(), wstate_};
                active_widget_->on_button(ctx, Button::Erase, true);
            }
            erase_used_ = false;
            return;
        }
        erase_used_ = false;
        return;
    }

    if (!pressed) return;

    if (btn == Button::Power) {
        if (view_ == ViewMode::PowerMenu) {
            power_confirm_ = false;
            view_ = prev_view_;
        } else {
            open_view(ViewMode::PowerMenu);
        }
        dsp_.trigger_click(true, 0.26f);
        return;
    }

    if (view_ == ViewMode::BootSplash) {
        finish_boot_splash();
        return;
    }

    if (view_ == ViewMode::Welcome) {
        if (btn == Button::B1) {
            open_view(ViewMode::Topics);
        } else if (btn == Button::B2) {
            profile_.intro_dismissed = (profile_.intro_dismissed == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.24f);
        } else if (btn == Button::B3 || btn == Button::WheelPush || btn == Button::Play) {
            view_ = ViewMode::Lesson;
            dsp_.trigger_click(true, 0.24f);
        }
        return;
    }

    if (view_ == ViewMode::PowerMenu) {
        if (btn == Button::B1) { power_confirm_ = false; view_ = prev_view_; }
        else if (btn == Button::B2) { power_cursor_ = 4; execute_power_selection(); }
        else if (btn == Button::B3 || btn == Button::WheelPush) { execute_power_selection(); }
        return;
    }

    if (view_ == ViewMode::Settings) {
        if (btn == Button::Stop) { set_playing(false); return; }
        if (credits_view_) {
            if (btn == Button::B1 || btn == Button::B3) credits_view_ = false;
            return;
        }
        if (btn == Button::B1) { toast_timer_ = 0.0f; view_ = prev_view_; }
        else if (btn == Button::B2) open_view(ViewMode::Topics);
        else if (btn == Button::B3 || btn == Button::WheelPush) activate_settings_row(1);
        else if (btn == Button::Minus) on_encoder(-1);
        else if (btn == Button::Plus) on_encoder(1);
        return;
    }

    if (view_ == ViewMode::Topics) {
        if (btn == Button::Stop) { set_playing(false); return; }
        if (btn == Button::Play) { set_playing(!playing_, false); return; }
        if (btn == Button::B1) { toast_timer_ = 0.0f; view_ = ViewMode::Lesson; }
        else if (btn == Button::B2) open_view(ViewMode::WhyCard);
        else if (btn == Button::B3 || btn == Button::WheelPush) {
            select_lesson(static_cast<uint8_t>(clampi(topics_cursor_, 0, course_.lesson_count - 1)));
        } else if (btn == Button::Minus) {
            on_encoder(-1);
        } else if (btn == Button::Plus) {
            on_encoder(1);
        }
        return;
    }

    if (view_ == ViewMode::WhyCard) {
        if (btn == Button::Stop) { set_playing(false); return; }
        if (btn == Button::Play) { set_playing(!playing_, false); return; }
        if (btn == Button::B1) open_view(ViewMode::Topics);
        else if (btn == Button::B2) {
            profile_.font_size = static_cast<uint8_t>((profile_.font_size + 1) % 3);
            profile_dirty_ = true;
            why_scroll_ = 0;
            static const char* kFNames[3] = {"Font: Normal (10px)", "Font: Large (13px)", "Font: XL (16px)"};
            show_toast(kFNames[profile_.font_size], 1.2f);
        } else if (btn == Button::B3 || btn == Button::WheelPush) {
            toast_timer_ = 0.0f;
            view_ = ViewMode::Lesson;
        }
        return;
    }

    if (view_ == ViewMode::GrooveCheck) {
        if (btn == Button::B1 || btn == Button::B3) view_ = ViewMode::Lesson;
        else if (btn == Button::B2 || btn == Button::Play) set_playing(!playing_, false);
        else if (btn == Button::Stop) set_playing(false);
        return;
    }

    // ViewMode::Lesson
    if (shift_held_ && (btn == Button::Minus || btn == Button::Plus)) {
        if (btn == Button::Minus) undo_last();
        else redo_last();
        return;
    }

    const LessonSpec& l = active_lesson();
    if (btn == Button::B1) {
        if (l.widget == WidgetKind::Playground && console_mode_ != ConsoleMode::Seq) {
            set_console_mode(ConsoleMode::Seq);
        } else {
            open_view(ViewMode::Topics);
        }
        return;
    }

    if (btn == Button::B3 && l.widget != WidgetKind::Playground) {
        advance_lesson();
        return;
    }

    if (btn == Button::WheelPush &&
        !(l.widget == WidgetKind::Playground && console_mode_ == ConsoleMode::Sample)) {
        open_view(ViewMode::WhyCard);
        return;
    }

    if (btn == Button::B2 && l.widget == WidgetKind::Playground && console_mode_ == ConsoleMode::Sample) {
        toggle_sample_page();
        return;
    }

    if (!is_button_enabled(btn)) {
        if (l.widget == WidgetKind::Playground) {
            show_toast("Arrives in Phase 2 (Chops / Scales / FX)", 1.3f);
        } else {
            show_toast("Unlocked in MPC Playground (B1: Topics)", 1.3f);
        }
        return;
    }

    if (active_widget_) {
        WidgetContext ctx{*this, l, wstate_};
        active_widget_->on_button(ctx, btn, pressed);
    }
}

void Studio::on_knob(Knob knob, uint8_t val_0_127) {
    float norm = static_cast<float>(clampi(val_0_127, 0, 127)) / 127.0f;

    if (knob == Knob::MainVolume) {
        main_vol_raw_ = val_0_127;
        dsp_.set_master_volume(norm * norm);
        return;
    }
    if (knob == Knob::Fader) {
        fader_raw_ = val_0_127;
        if (active_lesson().widget == WidgetKind::Playground) {
            pads_[selected_pad_].level = clampf(norm * 1.15f, 0.05f, 1.15f);
        }
        return;
    }

    int k_idx = static_cast<int>(knob) - static_cast<int>(Knob::K1);
    if (k_idx < 0 || k_idx >= 3) return;

    KnobPickup& kp = knob_pickups_[k_idx];
    uint8_t prev_raw = kp.raw_pos;
    kp.raw_pos = val_0_127;

    if (view_ != ViewMode::Lesson) return;

    ChromeSpec ch;
    active_chrome(ch);
    if (k_idx >= ch.knob_count) return;

    if (!kp.hooked) {
        float prev_norm = static_cast<float>(prev_raw) / 127.0f;
        bool crossed = (prev_norm <= kp.param_val && norm >= kp.param_val) ||
                       (prev_norm >= kp.param_val && norm <= kp.param_val);
        bool guided_twist = (active_lesson().widget != WidgetKind::Playground) &&
                            (abs(static_cast<int>(val_0_127) - static_cast<int>(knob_enter_raw_[k_idx])) >= 3);
        if (crossed || fabsf_mm(norm - kp.param_val) <= 0.045f || guided_twist) {
            kp.hooked = true;
        } else {
            return;
        }
    }

    KnobParam p = ch.knobs[k_idx].param;
    apply_param_norm(p, norm);
    kp.param_val = get_param_norm(p);

    if (active_widget_) {
        WidgetContext ctx{*this, active_lesson(), wstate_};
        active_widget_->on_param_changed(ctx, p, kp.param_val);
    }
}

void Studio::on_encoder(int delta) {
    if (delta == 0) return;
    int dir = (delta > 0) ? 1 : -1;

    if (view_ == ViewMode::PowerMenu) {
        power_confirm_ = false;
        power_cursor_ = (power_cursor_ + dir + 5) % 5;
        dsp_.trigger_click(false, 0.20f);
    } else if (view_ == ViewMode::Settings) {
        if (credits_view_) {
            int max_s = (course_.credit_count > 4) ? (course_.credit_count - 4) : 0;
            credits_scroll_ = clampi(credits_scroll_ + dir, 0, max_s);
        } else {
            settings_reset_confirm_ = false;
            settings_cursor_ = (settings_cursor_ + dir + 8) % 8;
        }
        dsp_.trigger_click(false, 0.20f);
    } else if (view_ == ViewMode::Topics) {
        topics_cursor_ = (topics_cursor_ + dir + course_.lesson_count) % course_.lesson_count;
        dsp_.trigger_click(false, 0.20f);
    } else if (view_ == ViewMode::WhyCard) {
        why_scroll_ = clampi(why_scroll_ + dir, 0, 4);
        dsp_.trigger_click(false, 0.16f);
    } else if (view_ == ViewMode::Lesson && active_widget_) {
        WidgetContext ctx{*this, active_lesson(), wstate_};
        active_widget_->on_encoder(ctx, delta);
    }
}

void Studio::trigger_step_audio(int step) {
    const SequenceData& seq = seqs_[active_seq_];
    const bool in_pg = (active_lesson().widget == WidgetKind::Playground);
    for (int tr = 0; tr < kNumTracks; ++tr) {
        if (in_pg && track_muted_[tr]) continue;
        const StepCell& cell = seq.tracks[tr][step];
        if (cell.pad_mask == 0) continue;
        float vf = clampf(static_cast<float>(cell.vel ? cell.vel : 104) / 127.0f, 0.05f, 1.0f);
        for (int s = 0; s < kNumPads; ++s) {
            if (cell.pad_mask & (1u << s)) {
                dsp_.trigger_pad(s, pads_[s], vf, 0.96f);
            }
        }
    }
}

void Studio::trigger_bed_window(DspEngine& target_dsp, float prev_beat, float cur_beat) const {
    const bool in_pg = (active_lesson().widget == WidgetKind::Playground);
    if ((in_pg && bed_muted_) || !active_lesson().enable_chord_bed) return;
    float bed_lvl = clampf(pads_[16].level, 0.0f, 1.0f);
    if (bed_lvl <= 0.02f) return;

    // Live beat-sequenced 1977 Fender Rhodes stereo chords (slots 12..15) + Fingered Bass (slot 17)
    // Instant BPM changes with zero pitch shift!
    struct BedHit { float beat; uint8_t chord_slot; int8_t bass_semi; float gain; };
    static const BedHit kSoulBed[6] = {
        {0.0f, 12,  0, 0.78f},
        {1.5f, 12,  0, 0.44f},
        {2.0f, 13, -7, 0.76f},
        {4.0f, 14, -2, 0.78f},
        {5.5f, 14, -2, 0.44f},
        {6.0f, 15, -5, 0.74f},
    };
    for (const BedHit& bh : kSoulBed) {
        bool hit = (bh.beat > prev_beat && bh.beat <= cur_beat) ||
                   (prev_beat < 0.0f && bh.beat == 0.0f && cur_beat >= 0.0f);
        if (!hit) continue;
        if (samples_.is_loaded(bh.chord_slot)) {
            target_dsp.trigger_raw(bh.chord_slot, 0.90f, bed_lvl * bh.gain * 0.80f,
                                   0.0f, 4, 2, 1.0f, 0, 0);
        }
        if (samples_.is_loaded(17)) {
            float brate = semitones_to_rate(static_cast<float>(bh.bass_semi));
            target_dsp.trigger_raw(17, 0.88f, bed_lvl * bh.gain * 0.54f,
                                   0.0f, 3, 1, brate, 0, 0);
        }
    }
}

void Studio::tick(float dt) {
    dt = clampf(dt, 0.0005f, 0.05f);
    time_sec_ += dt;

    if (view_ == ViewMode::BootSplash) {
        boot_timer_ += dt;
        if (boot_timer_ >= 1.65f) {
            finish_boot_splash();
        }
        return;
    }

    if (toast_timer_ > 0.0f) toast_timer_ = clampf(toast_timer_ - dt, 0.0f, 5.0f);
    if (last_hit_timer_ > 0.0f) last_hit_timer_ = clampf(last_hit_timer_ - dt, 0.0f, 3.0f);
    for (int p = 0; p < kNumPads; ++p) {
        if (pad_flash_[p] > 0.0f) pad_flash_[p] = clampf(pad_flash_[p] - dt * 5.5f, 0.0f, 1.0f);
    }

    if (active_widget_) {
        WidgetContext ctx{*this, active_lesson(), wstate_};
        active_widget_->on_tick(ctx, dt);
    }

    if (!playing_) return;

    const LessonSpec& l = active_lesson();
    // SoundShaper synth lessons drive their own dedicated chord/dub loop in SoundShaperWidget::on_tick
    if (l.enable_synth_loop) {
        song_beat_ += dt * (bpm_ / 60.0f);
        if (song_beat_ >= 8.0f) song_beat_ -= 8.0f;
        return;
    }

    const SequenceData& seq = seqs_[active_seq_];
    const int sc = (l.widget == WidgetKind::StepGrid) ? 16 : clampi(seq.step_count, 16, kSeqMaxSteps);
    const float loop_beats = static_cast<float>(sc) * 0.25f;
    const float bps = bpm_ / 60.0f;

    float prev_beat = song_beat_;
    song_beat_ += dt * bps;

    if (song_beat_ >= loop_beats) {
        float pm = prev_beat; while (pm >= 8.0f) pm -= 8.0f;
        trigger_bed_window(dsp_, pm, 7.9995f);
        song_beat_ -= loop_beats;
        prev_beat = -0.001f;
        last_step_ = -1;
        last_click_beat_ = -1;
    }

    // Metronome click ONLY during count-in or live recording/Playground when enabled
    int cur_int_beat = static_cast<int>(floorf(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        bool in_count_in = (song_beat_ < 0.0f);
        bool wants_click = (l.widget == WidgetKind::Playground) ||
                           (l.widget == WidgetKind::PadLab && l.pad_lab_sub == PadLabSub::LiveRecBridge);
        if (in_count_in || (wants_click && profile_.metronome_on)) {
            bool accent = ((cur_int_beat % 4) == 0);
            dsp_.trigger_click(accent, in_count_in ? (accent ? 0.45f : 0.30f) : (accent ? 0.16f : 0.09f));
        }
    }

    if (song_beat_ < 0.0f) return;

    // Warm live-sequenced Rhodes + Bass backing bed (when enabled by lesson)
    if (l.enable_chord_bed) {
        int prev_2bar = (prev_beat >= 0.0f) ? static_cast<int>(floorf(prev_beat / 8.0f)) : -1;
        int cur_2bar = static_cast<int>(floorf(song_beat_ / 8.0f));
        float cm = song_beat_ - static_cast<float>(cur_2bar) * 8.0f;
        if (cur_2bar != prev_2bar) {
            if (prev_2bar >= 0) trigger_bed_window(dsp_, prev_beat - prev_2bar * 8.0f, 7.9995f);
            trigger_bed_window(dsp_, -0.001f, cm);
        } else {
            float pm = (prev_beat >= 0.0f) ? (prev_beat - cur_2bar * 8.0f) : prev_beat;
            trigger_bed_window(dsp_, pm, cm);
        }
    }

    // Authentic MPC 16th-Note Swing + per-cell micro_ms human timing (makes Quantize Off/50%/100% truly audible!)
    const float swing_frac = clampf(swing_pct_, 50.0f, 68.0f) * 0.01f;
    const float shift_beats = (static_cast<float>(micro_shift_ms_) * 0.001f) * bps;
    const bool in_pg = (l.widget == WidgetKind::Playground);

    auto wrap_beat = [&](float b) {
        while (b < 0.0f) b += loop_beats;
        while (b >= loop_beats) b -= loop_beats;
        return b;
    };
    float prev_eval = (prev_beat < 0.0f) ? -0.001f : wrap_beat(prev_beat - shift_beats);
    float cur_eval = wrap_beat(song_beat_ - shift_beats);

    // Update current playhead step for live ERASE & UI cursor
    int cur_step = current_step_seq();
    if (cur_step != last_step_) {
        last_step_ = cur_step;
        if (erase_held_ && view_ == ViewMode::Lesson && is_button_enabled(Button::Erase)) {
            bool any = false;
            for (int t = 0; t < kNumTracks; ++t) {
                if (seqs_[active_seq_].tracks[t][cur_step].pad_mask != 0) { any = true; break; }
            }
            if (any) {
                erase_step_at(cur_step);
                erase_used_ = true;
            }
        }
        if (!edit_cursor_active_) edit_step_ = cur_step;
    }

    // Trigger every cell whose swung + micro_ms beat falls inside (prev_eval, cur_eval]
    for (int s = 0; s < sc; ++s) {
        float base_b = static_cast<float>(s / 2) * 0.5f + ((s & 1) ? swing_frac * 0.5f : 0.0f);
        for (int tr = 0; tr < kNumTracks; ++tr) {
            if (in_pg && track_muted_[tr]) continue;
            const StepCell& cell = seq.tracks[tr][s];
            if (cell.pad_mask == 0) continue;
            float nb = wrap_beat(base_b + (static_cast<float>(cell.micro_ms) * 0.001f) * bps);
            bool hit = false;
            if (prev_eval < 0.0f) {
                hit = (nb >= 0.0f && nb <= cur_eval);
            } else if (cur_eval >= prev_eval) {
                hit = (nb > prev_eval && nb <= cur_eval);
            } else {
                // Wrapped around loop_beats -> 0.0
                hit = (nb > prev_eval || nb <= cur_eval);
            }
            if (hit) {
                float vf = clampf(static_cast<float>(cell.vel ? cell.vel : 104) / 127.0f, 0.05f, 1.0f);
                for (int pad_s = 0; pad_s < kNumPads; ++pad_s) {
                    if (cell.pad_mask & (1u << pad_s)) {
                        dsp_.trigger_pad(pad_s, pads_[pad_s], vf, 0.96f);
                    }
                }
            }
        }
    }
}

void Studio::get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3);
    if (view_ == ViewMode::PowerMenu) return;

    if (view_ == ViewMode::BootSplash) {
        float prog = boot_progress();
        for (int p = 0; p < kNumPads; ++p) {
            int row = p / 4;
            float row_t = clampf(prog * 4.2f - static_cast<float>(row) * 0.7f, 0.0f, 1.0f);
            out_rgb[p][0] = static_cast<uint8_t>(112.0f * row_t);
            out_rgb[p][1] = static_cast<uint8_t>(22.0f * row_t);
            out_rgb[p][2] = static_cast<uint8_t>(18.0f * row_t);
        }
        return;
    }

    if (view_ == ViewMode::Welcome) {
        float b = 0.65f + 0.35f * sinf(time_sec_ * 3.0f);
        static const Rgb kWel[4] = {{118, 42, 26}, {118, 80, 18}, {28, 102, 66}, {32, 82, 122}};
        for (int i = 0; i < 4; ++i) {
            out_rgb[i][0] = static_cast<uint8_t>(kWel[i].r * b);
            out_rgb[i][1] = static_cast<uint8_t>(kWel[i].g * b);
            out_rgb[i][2] = static_cast<uint8_t>(kWel[i].b * b);
        }
        return;
    }

    float breath = 0.68f + 0.32f * sinf(time_sec_ * 3.6f);
    if (view_ == ViewMode::Topics) {
        for (int i = 0; i < course_.lesson_count && i < kNumPads; ++i) {
            bool done = (profile_.completed_mask & (1u << i)) != 0;
            bool sel = (i == topics_cursor_);
            if (sel) {
                out_rgb[i][0] = static_cast<uint8_t>(120 * breath);
                out_rgb[i][1] = static_cast<uint8_t>(60 * breath);
                out_rgb[i][2] = static_cast<uint8_t>(26 * breath);
            } else if (done) {
                out_rgb[i][0] = 18; out_rgb[i][1] = 92; out_rgb[i][2] = 46;
            } else {
                out_rgb[i][0] = 28; out_rgb[i][1] = 32; out_rgb[i][2] = 42;
            }
        }
        return;
    }

    if (active_widget_) {
        WidgetContext ctx{const_cast<Studio&>(*this), active_lesson(), const_cast<WidgetState&>(wstate_)};
        active_widget_->get_pad_leds(ctx, out_rgb);
    }
}

void Studio::get_button_leds(uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    memset(out_btn, 0, static_cast<int>(Button::Count));
    if (view_ != ViewMode::Lesson || !active_widget_) return;

    // Ask active widget, then strictly mask against ChromeSpec enabled_buttons so unused buttons stay DARK!
    WidgetContext ctx{const_cast<Studio&>(*this), active_lesson(), const_cast<WidgetState&>(wstate_)};
    active_widget_->get_button_leds(ctx, out_btn);

    ChromeSpec ch;
    active_chrome(ch);
    for (int i = 0; i < static_cast<int>(Button::Count); ++i) {
        if ((ch.enabled_buttons & (1u << i)) == 0) out_btn[i] = 0;
    }
}

bool Studio::load_profile_json(const char* json, size_t len) {
    UserProfile tmp;
    if (!parse_profile_json(json, len, tmp)) return false;
    bool was_booting = (view_ == ViewMode::BootSplash);
    profile_ = tmp;
    if (profile_.last_lesson < course_.lesson_count) {
        select_lesson(profile_.last_lesson);
    }
    if (was_booting) {
        view_ = ViewMode::BootSplash;
    }
    return true;
}

size_t Studio::export_profile_json(char* out, size_t cap) const {
    return serialize_profile_json(profile_, out, cap);
}

bool Studio::consume_profile_dirty() {
    bool d = profile_dirty_;
    profile_dirty_ = false;
    return d;
}

bool Studio::save_active_project(const char* path) const {
    return save_project_file(path, bpm_, swing_pct_, static_cast<uint8_t>(quant_strength_), seqs_, pads_);
}

bool Studio::load_active_project(const char* path) {
    uint8_t q = 1;
    if (!load_project_file(path, bpm_, swing_pct_, q, seqs_, pads_)) return false;
    quant_strength_ = static_cast<QuantizeStrength>(clampi(q, 0, 2));
    sync_knob_targets();
    return true;
}

bool Studio::export_mix_wav(const char* path) const {
    const SequenceData& seq = seqs_[active_seq_];
    const int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
    const float loop_beats = static_cast<float>(sc) * 0.25f;
    const float dur_sec = (loop_beats / bpm_) * 60.0f + 0.80f;
    const uint32_t total_frames = static_cast<uint32_t>(dur_sec * kSampleRate);

    DspEngine off;
    off.init(&samples_);
    off.set_master_volume(0.92f);
    off.set_master_fx(master_lpf_, master_reso_, master_hpf_, master_rev_, master_dly_, bpm_);

    std::vector<float> out_l(total_frames, 0.0f);
    std::vector<float> out_r(total_frames, 0.0f);

    const double beats_per_frame = static_cast<double>(bpm_) / (60.0 * static_cast<double>(kSampleRate));
    const double swing_frac = static_cast<double>(clampf(swing_pct_, 50.0f, 68.0f)) * 0.01;
    int last_s = -1;
    double prev_b = -0.001;

    constexpr uint32_t kBlk = 64;
    for (uint32_t f = 0; f < total_frames; f += kBlk) {
        uint32_t n = (f + kBlk <= total_frames) ? kBlk : (total_frames - f);
        double cur_beat = static_cast<double>(f) * beats_per_frame;
        if (cur_beat < static_cast<double>(loop_beats)) {
            int p2 = (prev_b >= 0.0) ? static_cast<int>(prev_b / 8.0) : -1;
            int c2 = static_cast<int>(cur_beat / 8.0);
            float cm = static_cast<float>(cur_beat - c2 * 8.0);
            if (c2 != p2) {
                if (p2 >= 0) trigger_bed_window(off, static_cast<float>(prev_b - p2 * 8.0), 7.9995f);
                trigger_bed_window(off, -0.001f, cm);
            } else {
                float pm = (prev_b >= 0.0) ? static_cast<float>(prev_b - c2 * 8.0) : static_cast<float>(prev_b);
                trigger_bed_window(off, pm, cm);
            }
            prev_b = cur_beat;
            double ep = cur_beat * 2.0;
            int eidx = static_cast<int>(ep);
            int sub = ((ep - static_cast<double>(eidx)) >= swing_frac) ? 1 : 0;
            int step = eidx * 2 + sub;
            if (step >= 0 && step < sc && step != last_s) {
                last_s = step;
                for (int tr = 0; tr < kNumTracks; ++tr) {
                    if (track_muted_[tr]) continue;
                    const StepCell& cell = seq.tracks[tr][step];
                    if (!cell.pad_mask) continue;
                    float vf = clampf(static_cast<float>(cell.vel ? cell.vel : 104) / 127.0f, 0.05f, 1.0f);
                    for (int s = 0; s < kNumPads; ++s) {
                        if (cell.pad_mask & (1u << s)) off.trigger_pad(s, pads_[s], vf, 0.96f);
                    }
                }
            }
        }
        off.render_f32(out_l.data() + f, out_r.data() + f, static_cast<int>(n));
    }
    return write_wav_file_stereo(path, out_l.data(), out_r.data(), total_frames);
}

} // namespace mm
