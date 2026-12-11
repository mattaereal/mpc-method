// SPDX-License-Identifier: MIT
#include "studio.h"
#include "math_util.h"

#include <stdio.h>

namespace mm {

namespace {

// Mirrored 2-hand finger-drumming pad remap (configured in SHIFT+P16 Preferences, never hijacking PAD BANK)
constexpr int kMirroredMap[16] = {
    0, 1, 1, 0, // Row 1: Kick, Snare, Snare, Kick
    2, 5, 2, 6, // Row 2: ClHat, Clap, ClHat, OpHat
    8, 7, 10, 9, // Row 3: LoTom, Rim, HiTom, Shaker
    12, 13, 14, 15, // Row 4: Rhodes Chords
};

constexpr uint32_t kTier1AlwaysButtons =
    btn_bit(Button::B1) | btn_bit(Button::B2) | btn_bit(Button::B3) |
    btn_bit(Button::Play) | btn_bit(Button::Stop) | btn_bit(Button::Shift) |
    btn_bit(Button::Minus) | btn_bit(Button::Plus) | btn_bit(Button::WheelPush) |
    btn_bit(Button::Erase) | btn_bit(Button::TapTempo) | btn_bit(Button::Mute) |
    btn_bit(Button::Power);

const char* locked_button_hint(Button b) {
    switch (b) {
        case Button::Chop:          return "Ch. 2: Chop Mode (Hold 1s to peek)";
        case Button::SampleSelect:  return "Ch. 2: SD Sample Browser (M2)";
        case Button::NoteRepeat:    return "Ch. 3: Note Repeat Rolls (M2)";
        case Button::SixteenLevels: return "Ch. 4: 16-Levels Scale Mode (M2)";
        case Button::KnobFx:        return "Ch. 5: Knob FX Ear Mixing (M3)";
        case Button::SampleRecord:  return "Ch. 6: Live Mic Sample Rec (M3)";
        case Button::PadFx:         return "Ch. 7: Pad FX Transitions (M4)";
        case Button::Seq:           return "Ch. 1: Sequence & Swing (Hold 1s)";
        case Button::Loop:          return "Ch. 1: Loop Control (Hold 1s)";
        case Button::PadBank:       return "Pad Bank A (More banks in M2)";
        default:                    return "Unlocks in a later chapter";
    }
}

} // namespace

void Studio::init() {
    load_builtin_course(course_);
    samples_.clear_all();
    dsp_.init(&samples_);

    profile_.theme = static_cast<uint8_t>(UiTheme::WarmPaper);
    profile_.layout = static_cast<uint8_t>(PadLayout::Standard);
    profile_.free_studio = 0;
    profile_.metronome_on = 1;
    profile_.mastered_mask = 0;
    profile_.last_chapter = 0;

    for (int i = 0; i < kTotalSlots; ++i) pads_[i] = course_.kit[i];
    for (int s = 0; s < kNumSequences; ++s) {
        memset(&seqs_[s], 0, sizeof(seqs_[s]));
        seqs_[s].step_count = kSeqSteps2Bar;
    }
    active_seq_ = 0;
    chapter_idx_ = 0;
    view_ = ViewMode::Console; // Play-first: boot straight into live studio!
    prev_view_ = ViewMode::Console;
    console_mode_ = ConsoleMode::Seq;

    playing_ = false;
    recording_ = false;
    count_in_on_ = true;
    full_level_on_ = false;
    pro_ref_active_ = false;
    bed_muted_ = false;
    for (int t = 0; t < kNumTracks; ++t) track_muted_[t] = false;

    bpm_ = course_.chapters[0].bpm;
    song_beat_ = 0.0f;
    last_step_ = -1;
    last_click_beat_ = -999;
    swing_pct_ = 50.0f;
    micro_shift_ms_ = 0;
    quant_strength_ = QuantizeStrength::Half50;

    selected_pad_ = 0;
    sample_page_ = 0;
    pad_bank_ = 0;
    shift_held_ = false;
    erase_held_ = false;
    erase_used_ = false;
    locked_hold_btn_ = Button::Count;
    locked_hold_timer_ = 0.0f;
    peek_unlocked_mask_ = 0;

    tap_count_ = 0;
    last_tap_time_ = -10.0f;
    undo_len_ = 0;
    redo_len_ = 0;

    for (int k = 0; k < 3; ++k) {
        knob_pickups_[k] = {64, 0.5f, false};
    }
    fader_raw_ = 110;
    main_vol_raw_ = 112;
    dsp_.set_master_volume(0.86f);
    dsp_.set_master_fx(1.0f, 0.14f, 0.0f, 0.14f, 0.0f, bpm_);

    last_hit_offset_ms_ = 0;
    last_hit_vel_ = 0;
    last_hit_timer_ = 0.0f;
    memset(pad_flash_, 0, sizeof(pad_flash_));
    time_sec_ = 0.0f;

    guide_page_ = 0;
    active_demo_ab_ = -1;
    memset(&report_, 0, sizeof(report_));
    quiz_mode_active_ = false;
    quiz_cursor_ = 0;
    quiz_tries_left_ = 3;
    quiz_passed_ = false;
    quiz_feedback_[0] = '\0';

    shelf_cursor_ = 0;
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

    sync_knob_targets_for_mode();
}

bool Studio::load_course_from_dir(const char* course_dir) {
    if (!course_dir || !course_dir[0]) return false;
    dsp_.begin_reload();
    int n = load_course_samples(course_, course_dir, samples_);
    char prov[384];
    snprintf(prov, sizeof(prov), "%s/PROVENANCE.csv", course_dir);
    load_provenance_csv(prov, course_);
    for (int i = 0; i < kTotalSlots; ++i) {
        if (samples_.is_loaded(i)) {
            pads_[i].end_frame = samples_.slot(i).frames;
        }
    }
    dsp_.end_reload();
    return n > 0;
}

int Studio::physical_to_kit_slot(int pad) const {
    if (pad < 0 || pad >= kNumPads) return 0;
    return (layout() == PadLayout::Mirrored) ? kMirroredMap[pad] : pad;
}

bool Studio::is_button_unlocked(Button btn) const {
    if (free_studio()) return true;
    uint32_t bit = btn_bit(btn);
    if (bit & kTier1AlwaysButtons) return true;
    if (bit & peek_unlocked_mask_) return true;
    return (active_chapter().unlocked_buttons & bit) != 0;
}

void Studio::show_toast(const char* msg, float dur) {
    str_copy(toast_text_, sizeof(toast_text_), msg ? msg : "");
    toast_timer_ = clampf(dur, 0.2f, 5.0f);
}

void Studio::select_chapter(uint8_t idx, bool preserve_beat) {
    if (idx >= course_.chapter_count) return;
    dsp_.stop_demo();
    active_demo_ab_ = -1;
    chapter_idx_ = idx;
    profile_.last_chapter = idx;
    profile_dirty_ = true;

    const ChapterDef& ch = course_.chapters[idx];
    bpm_ = ch.bpm;
    dsp_.set_master_fx(1.0f, 0.14f, 0.0f, 0.14f, 0.0f, bpm_);

    if (!preserve_beat) {
        clear_active_sequence();
    }
    pro_ref_active_ = false;
    guide_page_ = 0;
    quiz_mode_active_ = false;
    quiz_passed_ = false;
    quiz_tries_left_ = 3;
    quiz_cursor_ = 0;
    quiz_feedback_[0] = '\0';
    peek_unlocked_mask_ = 0;
    view_ = ViewMode::Console;
    console_mode_ = ConsoleMode::Seq;
    sync_knob_targets_for_mode();

    char msg[56];
    snprintf(msg, sizeof(msg), "CH.%u: %s", ch.number, ch.title);
    show_toast(msg, 2.2f);
}

void Studio::sync_knob_targets_for_mode() {
    auto reset_pickup = [&](int idx, float cur_val) {
        knob_pickups_[idx].param_val = clampf(cur_val, 0.0f, 1.0f);
        float raw_norm = static_cast<float>(knob_pickups_[idx].raw_pos) / 127.0f;
        knob_pickups_[idx].hooked = (fabsf_mm(raw_norm - knob_pickups_[idx].param_val) <= 0.05f);
    };

    if (console_mode_ == ConsoleMode::TimeCorrect) {
        // Exact Akai SHIFT+P14 Time Correct knob order: K1=Quantize, K2=Shift, K3=Swing!
        reset_pickup(0, static_cast<float>(quant_strength_) * 0.5f);
        reset_pickup(1, (static_cast<float>(micro_shift_ms_) + 15.0f) / 30.0f);
        reset_pickup(2, (swing_pct_ - 50.0f) / 18.0f);
    } else if (console_mode_ == ConsoleMode::Sample) {
        const PadParams& p = pads_[selected_pad_];
        uint32_t len = samples_.is_loaded(selected_pad_) ? samples_.slot(selected_pad_).frames : 1u;
        if (sample_page_ == 0) {
            // Page 1: Start / End / Tune
            reset_pickup(0, static_cast<float>(p.start_frame) / static_cast<float>(len));
            uint32_t ef = (p.end_frame > 0 && p.end_frame <= len) ? p.end_frame : len;
            reset_pickup(1, static_cast<float>(ef) / static_cast<float>(len));
            reset_pickup(2, (p.tune_semi + 12.0f) / 24.0f);
        } else {
            // Page 2: Attack / Decay / Level
            reset_pickup(0, p.attack_ms / 120.0f);
            reset_pickup(1, (p.decay_ms <= 0.0f) ? 1.0f : (p.decay_ms / 2500.0f));
            reset_pickup(2, p.level / 1.2f);
        }
    } else {
        // Seq / Mute view: K1=Quantize, K2=Bed Level, K3=Swing
        reset_pickup(0, static_cast<float>(quant_strength_) * 0.5f);
        int bslot = (active_chapter().bed_slot >= 0) ? active_chapter().bed_slot : 16;
        reset_pickup(1, clampf(pads_[bslot].level, 0.0f, 1.0f));
        reset_pickup(2, (swing_pct_ - 50.0f) / 18.0f);
    }
}

void Studio::apply_knob_param(int k_idx, float norm) {
    norm = clampf(norm, 0.0f, 1.0f);
    knob_pickups_[k_idx].param_val = norm;

    if (console_mode_ == ConsoleMode::TimeCorrect || console_mode_ == ConsoleMode::Seq) {
        if (k_idx == 0) {
            if (norm < 0.33f) quant_strength_ = QuantizeStrength::Off;
            else if (norm < 0.67f) quant_strength_ = QuantizeStrength::Half50;
            else quant_strength_ = QuantizeStrength::Full100;
        } else if (k_idx == 1) {
            if (console_mode_ == ConsoleMode::TimeCorrect) {
                micro_shift_ms_ = static_cast<int8_t>(clampi(static_cast<int>(roundf(norm * 30.0f - 15.0f)), -15, 15));
            } else {
                int bslot = (active_chapter().bed_slot >= 0) ? active_chapter().bed_slot : 16;
                pads_[bslot].level = norm;
            }
        } else if (k_idx == 2) {
            swing_pct_ = 50.0f + floorf(norm * 18.0f + 0.5f); // Clean integer 50%..68%
        }
    } else if (console_mode_ == ConsoleMode::Sample) {
        PadParams& p = pads_[selected_pad_];
        uint32_t len = samples_.is_loaded(selected_pad_) ? samples_.slot(selected_pad_).frames : 1u;
        if (sample_page_ == 0) {
            if (k_idx == 0) {
                uint32_t sf = static_cast<uint32_t>(norm * static_cast<float>(len) * 0.90f);
                p.start_frame = samples_.find_zero_crossing(selected_pad_, sf, 66);
                if (p.end_frame > 0 && p.start_frame + 64 >= p.end_frame) {
                    p.end_frame = len;
                }
            } else if (k_idx == 1) {
                uint32_t ef = static_cast<uint32_t>(clampf(norm, 0.05f, 1.0f) * static_cast<float>(len));
                if (ef <= p.start_frame + 64) ef = (p.start_frame + 64 < len) ? (p.start_frame + 64) : len;
                p.end_frame = ef;
            } else if (k_idx == 2) {
                p.tune_semi = floorf((norm * 24.0f - 12.0f) * 2.0f + 0.5f) * 0.5f;
            }
        } else {
            if (k_idx == 0) {
                p.attack_ms = norm * 120.0f;
            } else if (k_idx == 1) {
                p.decay_ms = (norm >= 0.97f) ? 0.0f : (25.0f + norm * 2475.0f);
            } else if (k_idx == 2) {
                p.level = norm * 1.2f;
            }
        }
    }
}

const char* Studio::knob_label(int k_idx) const {
    if (console_mode_ == ConsoleMode::TimeCorrect) {
        static const char* kTc[3] = {"K1 QUANT", "K2 SHIFT", "K3 SWING"};
        return kTc[clampi(k_idx, 0, 2)];
    }
    if (console_mode_ == ConsoleMode::Sample) {
        static const char* kP0[3] = {"K1 START", "K2 END", "K3 TUNE"};
        static const char* kP1[3] = {"K1 ATK", "K2 DECAY", "K3 LEVEL"};
        return (sample_page_ == 0) ? kP0[clampi(k_idx, 0, 2)] : kP1[clampi(k_idx, 0, 2)];
    }
    static const char* kSeq[3] = {"K1 QUANT", "K2 BED", "K3 SWING"};
    return kSeq[clampi(k_idx, 0, 2)];
}

void Studio::format_knob_value(int k_idx, char* out, size_t cap) const {
    if (!out || cap == 0) return;
    if (console_mode_ == ConsoleMode::TimeCorrect || console_mode_ == ConsoleMode::Seq) {
        if (k_idx == 0) {
            str_copy(out, cap, quant_strength_ == QuantizeStrength::Off ? "OFF"
                             : (quant_strength_ == QuantizeStrength::Half50 ? "50%" : "100%"));
        } else if (k_idx == 1) {
            if (console_mode_ == ConsoleMode::TimeCorrect) {
                snprintf(out, cap, "%+dms", static_cast<int>(micro_shift_ms_));
            } else {
                int bslot = (active_chapter().bed_slot >= 0) ? active_chapter().bed_slot : 16;
                snprintf(out, cap, "%d%%", static_cast<int>(pads_[bslot].level * 100.0f + 0.5f));
            }
        } else {
            snprintf(out, cap, "%d%%", static_cast<int>(swing_pct_ + 0.5f));
        }
        return;
    }
    const PadParams& p = pads_[selected_pad_];
    if (sample_page_ == 0) {
        if (k_idx == 0) snprintf(out, cap, "%dms", static_cast<int>(p.start_frame * 1000u / kSampleRate));
        else if (k_idx == 1) {
            uint32_t len = samples_.is_loaded(selected_pad_) ? samples_.slot(selected_pad_).frames : 0u;
            uint32_t ef = (p.end_frame > 0 && p.end_frame <= len) ? p.end_frame : len;
            snprintf(out, cap, "%dms", static_cast<int>(ef * 1000u / kSampleRate));
        } else {
            snprintf(out, cap, "%+.1fst", p.tune_semi);
        }
    } else {
        if (k_idx == 0) snprintf(out, cap, "%dms", static_cast<int>(p.attack_ms + 0.5f));
        else if (k_idx == 1) {
            if (p.decay_ms <= 0.0f) str_copy(out, cap, "FULL");
            else snprintf(out, cap, "%dms", static_cast<int>(p.decay_ms + 0.5f));
        } else {
            snprintf(out, cap, "%d%%", static_cast<int>(p.level * 100.0f + 0.5f));
        }
    }
}

void Studio::undo_last() {
    if (undo_len_ <= 0) {
        show_toast("Nothing to Undo", 1.0f);
        dsp_.trigger_click(false, 0.20f);
        return;
    }
    UndoRecord r = undo_buf_[--undo_len_];
    StepCell& cell = seqs_[r.seq_idx].tracks[r.track_idx][r.step];
    uint16_t bit = static_cast<uint16_t>(1u << r.pad_slot);
    if (r.was_add) {
        cell.pad_mask &= static_cast<uint16_t>(~bit);
        if (cell.pad_mask == 0) { cell.vel = 0; cell.micro_ms = 0; }
    } else {
        cell.pad_mask |= bit;
        cell.vel = r.prev_vel ? r.prev_vel : 108;
        cell.micro_ms = r.prev_micro_ms;
    }
    if (redo_len_ >= kMaxUndo) {
        memmove(redo_buf_, redo_buf_ + 1, sizeof(UndoRecord) * (kMaxUndo - 1));
        redo_len_ = kMaxUndo - 1;
    }
    redo_buf_[redo_len_++] = r;
    show_toast("Undo (SHIFT -)", 0.9f);
    dsp_.trigger_click(false, 0.25f);
}

void Studio::redo_last() {
    if (redo_len_ <= 0) {
        show_toast("Nothing to Redo", 1.0f);
        dsp_.trigger_click(false, 0.20f);
        return;
    }
    UndoRecord r = redo_buf_[--redo_len_];
    StepCell& cell = seqs_[r.seq_idx].tracks[r.track_idx][r.step];
    uint16_t bit = static_cast<uint16_t>(1u << r.pad_slot);
    if (r.was_add) {
        cell.pad_mask |= bit;
        cell.vel = r.prev_vel ? r.prev_vel : 108;
        cell.micro_ms = r.prev_micro_ms;
    } else {
        cell.pad_mask &= static_cast<uint16_t>(~bit);
        if (cell.pad_mask == 0) { cell.vel = 0; cell.micro_ms = 0; }
    }
    if (undo_len_ >= kMaxUndo) {
        memmove(undo_buf_, undo_buf_ + 1, sizeof(UndoRecord) * (kMaxUndo - 1));
        undo_len_ = kMaxUndo - 1;
    }
    undo_buf_[undo_len_++] = r;
    show_toast("Redo (SHIFT +)", 0.9f);
    dsp_.trigger_click(true, 0.25f);
}

void Studio::double_active_sequence() {
    SequenceData& seq = seqs_[active_seq_];
    if (seq.step_count >= kSeqMaxSteps) {
        show_toast("Already 4 Bars (64 steps)", 1.2f);
        dsp_.trigger_click(false, 0.22f);
        return;
    }
    for (int t = 0; t < kNumTracks; ++t) {
        for (int s = 0; s < kSeqSteps2Bar; ++s) {
            seq.tracks[t][s + kSeqSteps2Bar] = seq.tracks[t][s];
        }
    }
    seq.step_count = kSeqMaxSteps;
    show_toast("Doubled to 4 Bars (SHIFT+P3)", 1.5f);
    dsp_.trigger_click(true, 0.35f);
}

void Studio::clear_active_sequence() {
    memset(&seqs_[active_seq_], 0, sizeof(seqs_[active_seq_]));
    seqs_[active_seq_].step_count = kSeqSteps2Bar;
    undo_len_ = 0;
    redo_len_ = 0;
}

void Studio::handle_tap_tempo() {
    if (time_sec_ - last_tap_time_ > 2.2f) tap_count_ = 0;
    last_tap_time_ = time_sec_;
    if (tap_count_ < 4) {
        tap_times_[tap_count_++] = time_sec_;
    } else {
        for (int i = 0; i < 3; ++i) tap_times_[i] = tap_times_[i + 1];
        tap_times_[3] = time_sec_;
    }
    dsp_.trigger_click(true, 0.28f);
    if (tap_count_ >= 2) {
        float span = tap_times_[tap_count_ - 1] - tap_times_[0];
        if (span > 0.15f) {
            float avg = span / static_cast<float>(tap_count_ - 1);
            bpm_ = floorf(clampf(60.0f / avg, 60.0f, 190.0f) + 0.5f);
            dsp_.set_master_fx(1.0f, 0.14f, 0.0f, 0.14f, 0.0f, bpm_);
            char buf[32];
            snprintf(buf, sizeof(buf), "Tempo: %d BPM", static_cast<int>(bpm_));
            show_toast(buf, 1.2f);
        }
    } else {
        show_toast("Tap Tempo...", 1.0f);
    }
}

void Studio::run_chapter_check() {
    const ChapterDef& ch = active_chapter();
    evaluate_sequence(ch, seqs_[active_seq_], swing_pct_, quiz_passed_, report_);
    if (report_.mastered) {
        profile_.mastered_mask |= static_cast<uint16_t>(1u << ch.number);
        profile_dirty_ = true;
    }
    // If Chapter 1 has an unfinished Ear A/B Quiz, surface it cleanly inside Check View!
    quiz_mode_active_ = (ch.check_kind == CheckKind::SwingEarCommit &&
                         !quiz_passed_ && ch.quiz_slot_a >= 0 && ch.quiz_slot_b >= 0);
    if (quiz_mode_active_) {
        playing_ = false;
        recording_ = false;
        dsp_.stop_all_voices();
        active_demo_ab_ = 0;
        dsp_.play_demo(ch.quiz_slot_a, true, 0.88f);
    }
    prev_view_ = ViewMode::Console;
    view_ = ViewMode::Check;
}

void Studio::submit_ear_quiz() {
    const ChapterDef& ch = active_chapter();
    if (!quiz_mode_active_) return;
    if (quiz_cursor_ == ch.quiz_answer) {
        quiz_passed_ = true;
        quiz_mode_active_ = false;
        dsp_.stop_demo();
        active_demo_ab_ = -1;
        str_copy(quiz_feedback_, sizeof(quiz_feedback_), "CORRECT! YOU HEAR THE 16TH BOUNCE!");
        dsp_.trigger_click(true, 0.42f);
        evaluate_sequence(ch, seqs_[active_seq_], swing_pct_, quiz_passed_, report_);
        if (report_.mastered) {
            profile_.mastered_mask |= static_cast<uint16_t>(1u << ch.number);
            profile_dirty_ = true;
        }
    } else {
        if (quiz_tries_left_ > 0) quiz_tries_left_--;
        dsp_.trigger_click(false, 0.35f);
        if (quiz_tries_left_ == 0) {
            quiz_tries_left_ = 3;
            str_copy(quiz_feedback_, sizeof(quiz_feedback_), "Listen to the late 'e'/'a' hat push. Try again!");
        } else {
            str_copy(quiz_feedback_, sizeof(quiz_feedback_), "Compare B2: A vs B - feel which one nods!");
        }
    }
}

void Studio::on_pad(int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= kNumPads) return;
    if (!pressed) return;
    if (velocity == 0) velocity = 100;
    if (full_level_on_) velocity = 127;

    // Official Akai SHIFT + Pad shortcuts!
    if (shift_held_) {
        if (pad == 0) { // SHIFT + P1: Full Level
            full_level_on_ = !full_level_on_;
            show_toast(full_level_on_ ? "Full Level ON (vel 127)" : "Full Level OFF (dynamic)", 1.3f);
            dsp_.trigger_click(full_level_on_, 0.30f);
            return;
        }
        if (pad == 2) { // SHIFT + P3: Double Sequence
            double_active_sequence();
            return;
        }
        if (pad == 3) { // SHIFT + P4: Count-In toggle
            count_in_on_ = !count_in_on_;
            show_toast(count_in_on_ ? "Count-In: 1 Bar (4 beats)" : "Count-In: OFF", 1.3f);
            dsp_.trigger_click(count_in_on_, 0.30f);
            return;
        }
        if (pad == 9) { // SHIFT + P10: Rec Quantize toggle (Off -> 50% -> 100%)
            int next = (static_cast<int>(quant_strength_) + 1) % 3;
            quant_strength_ = static_cast<QuantizeStrength>(next);
            sync_knob_targets_for_mode();
            show_toast(quant_strength_ == QuantizeStrength::Off ? "Rec Quantize: OFF (raw feel)"
                     : (quant_strength_ == QuantizeStrength::Half50 ? "Rec Quantize: 50% (tight+human)"
                                                                    : "Rec Quantize: 100% (grid lock)"), 1.5f);
            dsp_.trigger_click(true, 0.30f);
            return;
        }
        if (pad == 13) { // SHIFT + P14: Time Correct (Official K1 Div / K2 Shift / K3 Swing!)
            if (chapter_idx_ < 1 && !free_studio()) {
                show_toast("Time Correct unlocks in Ch. 1!", 1.5f);
                dsp_.trigger_click(false, 0.22f);
                return;
            }
            view_ = ViewMode::Console;
            console_mode_ = (console_mode_ == ConsoleMode::TimeCorrect) ? ConsoleMode::Seq : ConsoleMode::TimeCorrect;
            sync_knob_targets_for_mode();
            show_toast(console_mode_ == ConsoleMode::TimeCorrect ? "TIME CORRECT (K1 Q, K2 SHF, K3 SWING)"
                                                                 : "SEQUENCE VIEW", 1.4f);
            dsp_.trigger_click(true, 0.30f);
            return;
        }
        if (pad == 15) { // SHIFT + P16: System / Settings
            if (view_ == ViewMode::Settings) {
                credits_view_ = false;
                settings_reset_confirm_ = false;
                view_ = prev_view_;
            } else {
                if (view_ != ViewMode::PowerMenu) prev_view_ = view_;
                credits_view_ = false;
                settings_reset_confirm_ = false;
                view_ = ViewMode::Settings;
            }
            dsp_.trigger_click(true, 0.28f);
            return;
        }
    }

    if (view_ == ViewMode::PowerMenu) {
        power_confirm_ = false;
        view_ = prev_view_;
        return;
    }
    if (view_ == ViewMode::ChapterShelf) {
        if (pad < course_.chapter_count) {
            select_chapter(static_cast<uint8_t>(pad), true);
        }
        return;
    }
    if (view_ == ViewMode::Settings) {
        if (!credits_view_ && pad < 7) {
            settings_cursor_ = pad;
            activate_settings_row(1);
        }
        return;
    }

    // Track Mute mode: Pads 1-4 mute/unmute Tracks 0-3, Pad 5 mutes Chord Bed
    if (view_ == ViewMode::Console && console_mode_ == ConsoleMode::Mute) {
        if (pad >= 0 && pad < kNumTracks) {
            track_muted_[pad] = !track_muted_[pad];
            char buf[36];
            static const char* kTn[4] = {"DRUMS", "CHOPS", "BASS", "PERC"};
            snprintf(buf, sizeof(buf), "Track %d (%s): %s", pad + 1, kTn[pad],
                     track_muted_[pad] ? "MUTED" : "ACTIVE");
            show_toast(buf, 1.1f);
            dsp_.trigger_click(!track_muted_[pad], 0.30f);
            return;
        }
        if (pad == 4) {
            bed_muted_ = !bed_muted_;
            show_toast(bed_muted_ ? "Chord Bed: MUTED" : "Chord Bed: ACTIVE", 1.1f);
            dsp_.trigger_click(!bed_muted_, 0.30f);
            return;
        }
    }

    // Standard live pad audition & recording!
    int slot = physical_to_kit_slot(pad);
    selected_pad_ = slot;
    if (console_mode_ == ConsoleMode::Sample) sync_knob_targets_for_mode();

    // Hold ERASE + tap pad -> wipe all hits of that pad from active sequence
    if (erase_held_ && view_ == ViewMode::Console) {
        erase_used_ = true;
        SequenceData& seq = seqs_[active_seq_];
        uint16_t bit = static_cast<uint16_t>(1u << slot);
        int tr = pads_[slot].track_idx % kNumTracks;
        int erased = 0;
        for (int s = 0; s < seq.step_count; ++s) {
            if (seq.tracks[tr][s].pad_mask & bit) {
                seq.tracks[tr][s].pad_mask &= static_cast<uint16_t>(~bit);
                if (seq.tracks[tr][s].pad_mask == 0) {
                    seq.tracks[tr][s].vel = 0;
                    seq.tracks[tr][s].micro_ms = 0;
                }
                erased++;
            }
        }
        char buf[40];
        snprintf(buf, sizeof(buf), erased > 0 ? "Erased %s (%d hits)" : "No %s hits to erase",
                 pads_[slot].name, erased);
        show_toast(buf, 1.1f);
        dsp_.trigger_click(false, 0.28f);
        return;
    }

    // Audition live sound immediately! (Even from Guide/Check screens, pads stay alive!)
    float vel_f = clampf(static_cast<float>(velocity) / 127.0f, 0.04f, 1.0f);
    dsp_.trigger_pad(slot, pads_[slot], vel_f, 1.0f);
    pad_flash_[pad] = 1.0f;

    // Record live into active sequence when armed & past count-in
    if (view_ == ViewMode::Console && playing_ && recording_ && song_beat_ >= -0.08f) {
        SequenceData& seq = seqs_[active_seq_];
        int sc = clampi(seq.step_count, kSeqSteps2Bar, kSeqMaxSteps);
        float loop_beats = static_cast<float>(sc) * 0.25f;
        float lb = song_beat_;
        while (lb < 0.0f) lb += loop_beats;
        while (lb >= loop_beats) lb -= loop_beats;

        // Compute nearest 16th step AND exact signed micro-timing error (ms)
        float exact_step = lb * 4.0f;
        int step = static_cast<int>(floorf(exact_step + 0.5f)) % sc;
        float step_err = exact_step - floorf(exact_step + 0.5f); // -0.5 .. +0.5 steps
        float ms_per_step = (60000.0f / bpm_) * 0.25f;
        float raw_off_ms = clampf(step_err * ms_per_step, -45.0f, 45.0f);

        // Apply Quantize Strength (Off = raw human timing, 50% = half pull, 100% = locked to grid!)
        float stored_off = raw_off_ms;
        if (quant_strength_ == QuantizeStrength::Half50) stored_off = raw_off_ms * 0.5f;
        else if (quant_strength_ == QuantizeStrength::Full100) stored_off = 0.0f;

        last_hit_offset_ms_ = static_cast<int8_t>(clampi(static_cast<int>(roundf(raw_off_ms)), -45, 45));
        last_hit_vel_ = velocity;
        last_hit_timer_ = 1.6f;

        int tr = pads_[slot].track_idx % kNumTracks;
        StepCell& cell = seq.tracks[tr][step];
        uint16_t bit = static_cast<uint16_t>(1u << slot);
        bool is_new = (cell.pad_mask & bit) == 0;
        cell.pad_mask |= bit;
        cell.vel = velocity;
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

void Studio::on_aftertouch(int pad, uint8_t pressure) {
    (void)pad;
    (void)pressure;
    // Reserved for Milestone 2 Note Repeat Poly-Aftertouch swells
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
        case 0: // Theme (Warm Paper / Studio Slate)
            profile_.theme = (profile_.theme == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.28f);
            break;
        case 1: // Pad Layout (Standard / Mirrored)
            profile_.layout = (profile_.layout == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.28f);
            break;
        case 2: // Metronome Click
            profile_.metronome_on = (profile_.metronome_on == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(profile_.metronome_on != 0, 0.28f);
            break;
        case 3: // Free Studio Mode (Unlock All Controls)
            profile_.free_studio = (profile_.free_studio == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(profile_.free_studio != 0, 0.30f);
            break;
        case 4: // Audio Credits / Provenance (CC-BY-4.0 Attribution)
            credits_view_ = true;
            credits_scroll_ = 0;
            dsp_.trigger_click(true, 0.28f);
            break;
        case 5: // Clear Current Sequence
            clear_active_sequence();
            show_toast("Sequence cleared!", 1.4f);
            dsp_.trigger_click(false, 0.32f);
            break;
        case 6: // Reset Chapter Mastery (2-step confirm)
            if (!settings_reset_confirm_) {
                settings_reset_confirm_ = true;
                dsp_.trigger_click(false, 0.30f);
            } else {
                profile_.mastered_mask = 0;
                profile_dirty_ = true;
                settings_reset_confirm_ = false;
                show_toast("Progress reset", 1.4f);
                dsp_.trigger_click(true, 0.35f);
            }
            break;
        default:
            (void)dir;
            break;
    }
}

void Studio::on_button(Button btn, bool pressed) {
    if (btn == Button::Shift) {
        shift_held_ = pressed;
        return;
    }

    if (!pressed) {
        if (btn == locked_hold_btn_) {
            locked_hold_btn_ = Button::Count;
            locked_hold_timer_ = 0.0f;
        }
        if (btn == Button::Erase) {
            bool tap_undo = erase_held_ && !erase_used_ && view_ == ViewMode::Console;
            erase_held_ = false;
            erase_used_ = false;
            if (tap_undo) undo_last();
        }
        return;
    }

    // Power button (or SHIFT + STOP) opens Power / System Modal
    if (btn == Button::Power || (shift_held_ && btn == Button::Stop)) {
        if (view_ == ViewMode::PowerMenu) {
            if (power_confirm_) power_confirm_ = false;
            else view_ = prev_view_;
        } else {
            if (view_ != ViewMode::Settings) prev_view_ = view_;
            power_cursor_ = 1;
            power_confirm_ = false;
            dsp_.stop_demo();
            active_demo_ab_ = -1;
            view_ = ViewMode::PowerMenu;
        }
        dsp_.trigger_click(true, 0.30f);
        return;
    }

    // Official Akai Undo / Redo: SHIFT + (-) and SHIFT + (+)
    if (shift_held_ && btn == Button::Minus) { undo_last(); return; }
    if (shift_held_ && btn == Button::Plus)  { redo_last(); return; }

    // Power Modal handling
    if (view_ == ViewMode::PowerMenu) {
        if (btn == Button::B1) {
            if (power_confirm_) power_confirm_ = false;
            else view_ = prev_view_;
            dsp_.trigger_click(false, 0.25f);
        } else if (btn == Button::B2) {
            power_cursor_ = 4; // Direct Power Off confirmation
            execute_power_selection();
        } else if (btn == Button::B3 || btn == Button::WheelPush || btn == Button::Play) {
            execute_power_selection();
        } else if (btn == Button::Minus) {
            on_encoder(-1);
        } else if (btn == Button::Plus) {
            on_encoder(1);
        }
        return;
    }

    // Settings / Credits Modal handling
    if (view_ == ViewMode::Settings) {
        if (credits_view_) {
            if (btn == Button::B1 || btn == Button::Stop) {
                credits_view_ = false;
                dsp_.trigger_click(false, 0.24f);
            } else if (btn == Button::Minus) on_encoder(-1);
            else if (btn == Button::Plus) on_encoder(1);
            return;
        }
        if (btn == Button::B1 || btn == Button::Stop) {
            settings_reset_confirm_ = false;
            view_ = prev_view_;
            dsp_.trigger_click(false, 0.24f);
        } else if (btn == Button::B2) {
            shelf_cursor_ = chapter_idx_;
            view_ = ViewMode::ChapterShelf;
            dsp_.trigger_click(true, 0.24f);
        } else if (btn == Button::B3 || btn == Button::WheelPush) {
            activate_settings_row(1);
        } else if (btn == Button::Minus) {
            on_encoder(-1);
        } else if (btn == Button::Plus) {
            on_encoder(1);
        }
        return;
    }

    // Chapter Shelf handling
    if (view_ == ViewMode::ChapterShelf) {
        if (btn == Button::B1 || btn == Button::Stop) {
            view_ = ViewMode::Console;
            dsp_.trigger_click(false, 0.24f);
        } else if (btn == Button::B2) {
            profile_.free_studio = (profile_.free_studio == 0) ? 1 : 0;
            profile_dirty_ = true;
            show_toast(free_studio() ? "Free Studio: ALL CONTROLS OPEN" : "Guided Mode: Progressive Unlocks", 1.6f);
            dsp_.trigger_click(free_studio(), 0.28f);
        } else if (btn == Button::B3 || btn == Button::WheelPush || btn == Button::Play) {
            select_chapter(static_cast<uint8_t>(shelf_cursor_), true);
        } else if (btn == Button::Minus) {
            on_encoder(-1);
        } else if (btn == Button::Plus) {
            on_encoder(1);
        }
        return;
    }

    // Book View (On-Demand Kindle Reference Cards + Isolated A/B Audio Demos)
    if (view_ == ViewMode::Guide) {
        const ChapterDef& ch = active_chapter();
        const GuidePage& pg = ch.pages[clampi(guide_page_, 0, ch.page_count > 0 ? ch.page_count - 1 : 0)];
        if (btn == Button::B1) {
            dsp_.stop_demo();
            active_demo_ab_ = -1;
            shelf_cursor_ = chapter_idx_;
            view_ = ViewMode::ChapterShelf;
            dsp_.trigger_click(false, 0.24f);
        } else if (btn == Button::B2 || btn == Button::Play) {
            if (pg.demo_a_slot >= 0 && pg.demo_b_slot >= 0) {
                active_demo_ab_ = (active_demo_ab_ == 0) ? 1 : 0;
                int dslot = (active_demo_ab_ == 0) ? pg.demo_a_slot : pg.demo_b_slot;
                playing_ = false;
                recording_ = false;
                dsp_.stop_all_voices();
                dsp_.play_demo(dslot, true, 0.88f);
            }
        } else if (btn == Button::Stop) {
            dsp_.stop_demo();
            active_demo_ab_ = -1;
        } else if (btn == Button::B3 || btn == Button::WheelPush) {
            dsp_.stop_demo();
            active_demo_ab_ = -1;
            view_ = ViewMode::Console;
            dsp_.trigger_click(true, 0.28f);
        } else if (btn == Button::Minus) {
            on_encoder(-1);
        } else if (btn == Button::Plus) {
            on_encoder(1);
        }
        return;
    }

    // Craft Check & Ear Quiz View
    if (view_ == ViewMode::Check) {
        const ChapterDef& ch = active_chapter();
        if (btn == Button::B1 || btn == Button::Stop) {
            dsp_.stop_demo();
            active_demo_ab_ = -1;
            view_ = ViewMode::Console;
            dsp_.trigger_click(false, 0.24f);
        } else if (btn == Button::B2 || btn == Button::Play) {
            if (quiz_mode_active_ && ch.quiz_slot_a >= 0 && ch.quiz_slot_b >= 0) {
                active_demo_ab_ = (active_demo_ab_ == 0) ? 1 : 0;
                dsp_.play_demo(active_demo_ab_ == 0 ? ch.quiz_slot_a : ch.quiz_slot_b, true, 0.88f);
                quiz_cursor_ = static_cast<uint8_t>(active_demo_ab_);
            } else {
                // Audition your own beat right from Check View!
                playing_ = !playing_;
                if (!playing_) dsp_.stop_all_voices();
            }
        } else if (btn == Button::B3 || btn == Button::WheelPush) {
            if (quiz_mode_active_) {
                submit_ear_quiz();
            } else if (report_.mastered && chapter_idx_ + 1 < course_.chapter_count) {
                select_chapter(static_cast<uint8_t>(chapter_idx_ + 1), true);
            } else {
                view_ = ViewMode::Console;
                dsp_.trigger_click(true, 0.25f);
            }
        } else if (btn == Button::Minus || btn == Button::Plus) {
            if (quiz_mode_active_) {
                quiz_cursor_ = (quiz_cursor_ == 0) ? 1 : 0;
                active_demo_ab_ = quiz_cursor_;
                dsp_.play_demo(active_demo_ab_ == 0 ? ch.quiz_slot_a : ch.quiz_slot_b, true, 0.88f);
            }
        }
        return;
    }

    // -------------------------------------------------------------------------
    // Console View (Live Real MPC Workstation)
    // -------------------------------------------------------------------------
    if (!is_button_unlocked(btn)) {
        locked_hold_btn_ = btn;
        locked_hold_timer_ = 0.0f;
        show_toast(locked_button_hint(btn), 1.8f);
        dsp_.trigger_click(false, 0.18f);
        return;
    }

    if (btn == Button::B1) {
        if (console_mode_ != ConsoleMode::Seq) {
            console_mode_ = ConsoleMode::Seq;
            sync_knob_targets_for_mode();
            dsp_.trigger_click(false, 0.24f);
        } else {
            // Open Warm Paper Kindle Guide on demand!
            guide_page_ = 0;
            active_demo_ab_ = -1;
            view_ = ViewMode::Guide;
            dsp_.trigger_click(true, 0.24f);
        }
        return;
    }

    if (btn == Button::B2) {
        // Instant A/B Pro Reference Toggle over the exact same chord bed!
        pro_ref_active_ = !pro_ref_active_;
        if (pro_ref_active_ && !playing_) {
            playing_ = true;
            recording_ = false;
            song_beat_ = -0.001f;
            last_step_ = -1;
            last_click_beat_ = -1;
        }
        show_toast(pro_ref_active_ ? "HEARING PRO GROOVE (B2: YOUR BEAT)" : "BACK TO YOUR BEAT", 1.4f);
        dsp_.trigger_click(pro_ref_active_, 0.30f);
        return;
    }

    if (btn == Button::B3) {
        run_chapter_check();
        dsp_.trigger_click(true, 0.30f);
        return;
    }

    if (btn == Button::Play) {
        playing_ = !playing_;
        if (playing_) {
            if (song_beat_ < 0.0f) song_beat_ = -0.001f;
        } else {
            recording_ = false;
            dsp_.stop_all_voices();
        }
        dsp_.trigger_click(playing_, 0.28f);
        return;
    }

    if (btn == Button::Stop) {
        playing_ = false;
        recording_ = false;
        pro_ref_active_ = false;
        song_beat_ = 0.0f;
        last_step_ = -1;
        last_click_beat_ = -999;
        dsp_.stop_all_voices();
        dsp_.stop_demo();
        dsp_.trigger_click(false, 0.28f);
        return;
    }

    if (btn == Button::SeqRecord) {
        pro_ref_active_ = false;
        if (!playing_) {
            playing_ = true;
            recording_ = true;
            song_beat_ = count_in_on_ ? -4.0f : -0.001f;
            last_step_ = -1;
            last_click_beat_ = count_in_on_ ? -5 : -1;
            show_toast(count_in_on_ ? "COUNT-IN (1-2-3-4) -> RECORD!" : "RECORDING LIVE!", 1.5f);
        } else {
            recording_ = !recording_;
            show_toast(recording_ ? "OVERDUB ARMED" : "PLAYBACK (REC OFF)", 1.0f);
        }
        dsp_.trigger_click(recording_, 0.35f);
        return;
    }

    if (btn == Button::Erase) {
        erase_held_ = true;
        erase_used_ = false;
        return;
    }

    if (btn == Button::TapTempo) {
        handle_tap_tempo();
        return;
    }

    if (btn == Button::Mute) {
        console_mode_ = (console_mode_ == ConsoleMode::Mute) ? ConsoleMode::Seq : ConsoleMode::Mute;
        sync_knob_targets_for_mode();
        show_toast(console_mode_ == ConsoleMode::Mute ? "TRACK MUTE: P1-P4 TRACKS, P5 BED" : "SEQUENCE VIEW", 1.3f);
        dsp_.trigger_click(true, 0.28f);
        return;
    }

    if (btn == Button::Sample) {
        if (console_mode_ == ConsoleMode::Sample) {
            sample_page_ = (sample_page_ == 0) ? 1 : 0;
        } else {
            console_mode_ = ConsoleMode::Sample;
            sample_page_ = 0;
        }
        sync_knob_targets_for_mode();
        show_toast(sample_page_ == 0 ? "SAMPLE P1: START / END / TUNE" : "SAMPLE P2: ATK / DECAY / LVL", 1.2f);
        dsp_.trigger_click(true, 0.28f);
        return;
    }

    if (btn == Button::Seq) {
        console_mode_ = ConsoleMode::Seq;
        sync_knob_targets_for_mode();
        dsp_.trigger_click(true, 0.24f);
        return;
    }

    if (btn == Button::WheelPush) {
        if (console_mode_ == ConsoleMode::Sample) {
            sample_page_ = (sample_page_ == 0) ? 1 : 0;
            sync_knob_targets_for_mode();
            dsp_.trigger_click(true, 0.24f);
        } else {
            shelf_cursor_ = chapter_idx_;
            view_ = ViewMode::ChapterShelf;
            dsp_.trigger_click(true, 0.24f);
        }
        return;
    }

    if (btn == Button::Minus) {
        bpm_ = clampf(bpm_ - 1.0f, 60.0f, 190.0f);
        dsp_.set_master_fx(1.0f, 0.14f, 0.0f, 0.14f, 0.0f, bpm_);
    } else if (btn == Button::Plus) {
        bpm_ = clampf(bpm_ + 1.0f, 60.0f, 190.0f);
        dsp_.set_master_fx(1.0f, 0.14f, 0.0f, 0.14f, 0.0f, bpm_);
    } else if (btn == Button::PadBank) {
        show_toast("Pad Bank A (16 pads active)", 1.1f);
        dsp_.trigger_click(false, 0.22f);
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
        pads_[selected_pad_].level = clampf(norm * 1.15f, 0.05f, 1.15f);
        return;
    }

    int k_idx = static_cast<int>(knob) - static_cast<int>(Knob::K1);
    if (k_idx < 0 || k_idx >= 3) return;

    // Soft-takeover (Knob Pickup) so physical analog pots never jump abruptly on page switches!
    KnobPickup& kp = knob_pickups_[k_idx];
    uint8_t prev_raw = kp.raw_pos;
    kp.raw_pos = val_0_127;

    if (!free_studio() && console_mode_ == ConsoleMode::Seq &&
        (active_chapter().unlocked_knobs & (1u << k_idx)) == 0) {
        return;
    }

    if (!kp.hooked) {
        float prev_norm = static_cast<float>(prev_raw) / 127.0f;
        bool crossed = (prev_norm <= kp.param_val && norm >= kp.param_val) ||
                       (prev_norm >= kp.param_val && norm <= kp.param_val);
        if (crossed || fabsf_mm(norm - kp.param_val) <= 0.045f) {
            kp.hooked = true;
        } else {
            return; // Wait for physical pot to catch target position (UI shows directional arrow!)
        }
    }
    apply_knob_param(k_idx, norm);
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
            settings_cursor_ = (settings_cursor_ + dir + 7) % 7;
        }
        dsp_.trigger_click(false, 0.20f);
    } else if (view_ == ViewMode::ChapterShelf) {
        shelf_cursor_ = (shelf_cursor_ + dir + course_.chapter_count) % course_.chapter_count;
        dsp_.trigger_click(false, 0.20f);
    } else if (view_ == ViewMode::Guide) {
        int pc = active_chapter().page_count;
        if (pc > 1) {
            guide_page_ = static_cast<uint8_t>((static_cast<int>(guide_page_) + dir + pc) % pc);
            dsp_.trigger_click(false, 0.20f);
        }
    } else if (view_ == ViewMode::Check) {
        if (quiz_mode_active_) {
            quiz_cursor_ = (quiz_cursor_ == 0) ? 1 : 0;
            active_demo_ab_ = quiz_cursor_;
            const ChapterDef& ch = active_chapter();
            dsp_.play_demo(active_demo_ab_ == 0 ? ch.quiz_slot_a : ch.quiz_slot_b, true, 0.88f);
            dsp_.trigger_click(false, 0.20f);
        }
    } else if (view_ == ViewMode::Console) {
        if (console_mode_ == ConsoleMode::TimeCorrect) {
            swing_pct_ = clampf(swing_pct_ + static_cast<float>(dir), 50.0f, 68.0f);
            sync_knob_targets_for_mode();
        } else if (console_mode_ == ConsoleMode::Sample) {
            selected_pad_ = (selected_pad_ + dir + kNumPads) % kNumPads;
            sync_knob_targets_for_mode();
        } else {
            bpm_ = clampf(bpm_ + static_cast<float>(dir), 60.0f, 190.0f);
            dsp_.set_master_fx(1.0f, 0.14f, 0.0f, 0.14f, 0.0f, bpm_);
        }
    }
}

void Studio::trigger_step_audio(int step, float beat_now) {
    (void)beat_now;
    const SequenceData& seq = seqs_[active_seq_];
    for (int tr = 0; tr < kNumTracks; ++tr) {
        if (track_muted_[tr]) continue;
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

void Studio::trigger_pro_window(float prev_beat, float cur_beat) {
    const ChapterDef& ch = active_chapter();
    float sw_delay_beats = ((clampf(swing_pct_, 50.0f, 68.0f) - 50.0f) * 0.01f) * 0.5f;
    for (uint16_t i = 0; i < ch.pro_note_count; ++i) {
        float nb = ch.pro_notes[i].beat;
        int step_idx = static_cast<int>(floorf(nb * 4.0f + 0.5f));
        if ((step_idx % 2) == 1) nb += sw_delay_beats; // Pro reference honors live Swing too!
        bool hit = (nb > prev_beat && nb <= cur_beat) ||
                   (prev_beat < 0.0f && nb == 0.0f && cur_beat >= 0.0f);
        if (hit) {
            int s = ch.pro_notes[i].slot;
            float vf = static_cast<float>(ch.pro_notes[i].vel) / 127.0f;
            dsp_.trigger_pad(s, pads_[s], vf, 0.96f);
            if (s < kNumPads) pad_flash_[s] = 0.85f;
        }
    }
}

void Studio::tick(float dt) {
    dt = clampf(dt, 0.0005f, 0.05f);
    time_sec_ += dt;

    if (toast_timer_ > 0.0f) toast_timer_ = clampf(toast_timer_ - dt, 0.0f, 5.0f);
    if (last_hit_timer_ > 0.0f) last_hit_timer_ = clampf(last_hit_timer_ - dt, 0.0f, 3.0f);
    for (int p = 0; p < kNumPads; ++p) {
        if (pad_flash_[p] > 0.0f) pad_flash_[p] = clampf(pad_flash_[p] - dt * 5.5f, 0.0f, 1.0f);
    }

    // Hold-to-Peek on any locked mode button (1.0 second)
    if (locked_hold_btn_ != Button::Count) {
        locked_hold_timer_ += dt;
        if (locked_hold_timer_ >= 1.0f) {
            peek_unlocked_mask_ |= btn_bit(locked_hold_btn_);
            Button b = locked_hold_btn_;
            locked_hold_btn_ = Button::Count;
            locked_hold_timer_ = 0.0f;
            show_toast("Peek unlocked for this session!", 1.5f);
            dsp_.trigger_click(true, 0.35f);
            on_button(b, true);
        }
    }

    if (!playing_) return;

    const SequenceData& seq = seqs_[active_seq_];
    const int sc = clampi(seq.step_count, kSeqSteps2Bar, kSeqMaxSteps);
    const float loop_beats = static_cast<float>(sc) * 0.25f;
    const float bps = bpm_ / 60.0f;

    float prev_beat = song_beat_;
    song_beat_ += dt * bps;

    if (song_beat_ >= loop_beats) {
        if (pro_ref_active_) {
            float pm = prev_beat; while (pm >= 8.0f) pm -= 8.0f;
            trigger_pro_window(pm, 7.9995f);
        }
        song_beat_ -= loop_beats;
        prev_beat = -0.001f;
        last_step_ = -1;
        last_click_beat_ = -1;
    }

    // Metronome click (always during count-in, or when metronome_on is active)
    int cur_int_beat = static_cast<int>(floorf(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        bool in_count_in = (song_beat_ < 0.0f);
        if (in_count_in || (profile_.metronome_on && !pro_ref_active_)) {
            bool accent = ((cur_int_beat % 4) == 0);
            dsp_.trigger_click(accent, in_count_in ? (accent ? 0.45f : 0.30f) : (accent ? 0.16f : 0.09f));
        }
    }

    if (song_beat_ < 0.0f) return;

    // Trigger warm soulful chord/bass bed every 8 beats (2 bars)
    int bslot = active_chapter().bed_slot;
    if (!bed_muted_ && bslot >= 0 && samples_.is_loaded(bslot)) {
        int prev_2bar = (prev_beat >= 0.0f) ? static_cast<int>(floorf(prev_beat / 8.0f)) : -1;
        int cur_2bar = static_cast<int>(floorf(song_beat_ / 8.0f));
        if (cur_2bar != prev_2bar) {
            float rate = bpm_ / active_chapter().bpm; // Keeps bed locked if user taps tempo!
            dsp_.trigger_raw(bslot, 0.92f, pads_[bslot].level, 0.0f, 4, 2, rate, 0, 0);
        }
    }

    if (pro_ref_active_) {
        int cur_2bar = static_cast<int>(floorf(song_beat_ / 8.0f));
        int prev_2bar = (prev_beat >= 0.0f) ? static_cast<int>(floorf(prev_beat / 8.0f)) : -1;
        float cm = song_beat_ - static_cast<float>(cur_2bar) * 8.0f;
        if (cur_2bar != prev_2bar) {
            if (prev_2bar >= 0) trigger_pro_window(prev_beat - prev_2bar * 8.0f, 7.9995f);
            trigger_pro_window(-0.001f, cm);
        } else {
            float pm = (prev_beat >= 0.0f) ? (prev_beat - cur_2bar * 8.0f) : prev_beat;
            trigger_pro_window(pm, cm);
        }
        return;
    }

    // Authentic Roger Linn / MPC 16th-Note Swing: delays ONLY odd 16th steps ('e' and 'a')!
    float swing_frac = clampf(swing_pct_, 50.0f, 68.0f) * 0.01f; // 0.50 .. 0.68
    float shift_beats = (static_cast<float>(micro_shift_ms_) * 0.001f) * bps;
    float eval_beat = song_beat_ - shift_beats;
    if (eval_beat < 0.0f) eval_beat += loop_beats;
    while (eval_beat >= loop_beats) eval_beat -= loop_beats;

    float eighth_pos = eval_beat * 2.0f;
    int eighth_idx = static_cast<int>(floorf(eighth_pos));
    float in_eighth = eighth_pos - static_cast<float>(eighth_idx);
    int sub = (in_eighth >= swing_frac) ? 1 : 0;
    int cur_step = (eighth_idx * 2 + sub) % sc;

    if (cur_step != last_step_) {
        last_step_ = cur_step;

        // Live playhead erase while holding ERASE
        if (erase_held_ && view_ == ViewMode::Console) {
            SequenceData& mseq = seqs_[active_seq_];
            for (int t = 0; t < kNumTracks; ++t) {
                if (mseq.tracks[t][cur_step].pad_mask != 0) {
                    mseq.tracks[t][cur_step] = {0, 0, 0};
                    erase_used_ = true;
                }
            }
        }
        trigger_step_audio(cur_step, song_beat_);
    }
}

void Studio::get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3);
    if (view_ == ViewMode::PowerMenu) return;

    // Smooth RGB breathing ONLY on the 16 RGB pads (never on discrete button LEDs!)
    float breath = 0.68f + 0.32f * sinf(time_sec_ * 3.6f);

    if (view_ == ViewMode::ChapterShelf) {
        for (int i = 0; i < course_.chapter_count && i < kNumPads; ++i) {
            bool mastered = (profile_.mastered_mask & (1u << i)) != 0;
            bool sel = (i == shelf_cursor_);
            if (sel) {
                out_rgb[i][0] = static_cast<uint8_t>(120 * breath);
                out_rgb[i][1] = static_cast<uint8_t>(60 * breath);
                out_rgb[i][2] = static_cast<uint8_t>(25 * breath);
            } else if (mastered) {
                out_rgb[i][0] = 16; out_rgb[i][1] = 88; out_rgb[i][2] = 42;
            } else if (course_.chapters[i].implemented) {
                out_rgb[i][0] = 42; out_rgb[i][1] = 38; out_rgb[i][2] = 30;
            } else {
                out_rgb[i][0] = 10; out_rgb[i][1] = 10; out_rgb[i][2] = 14;
            }
        }
        return;
    }

    if (view_ == ViewMode::Console && console_mode_ == ConsoleMode::Mute) {
        for (int t = 0; t < kNumTracks; ++t) {
            if (track_muted_[t]) { out_rgb[t][0] = 85; out_rgb[t][1] = 12; out_rgb[t][2] = 12; }
            else { out_rgb[t][0] = 18; out_rgb[t][1] = 95; out_rgb[t][2] = 48; }
        }
        if (bed_muted_) { out_rgb[4][0] = 85; out_rgb[4][1] = 12; out_rgb[4][2] = 12; }
        else { out_rgb[4][0] = 28; out_rgb[4][1] = 75; out_rgb[4][2] = 100; }
        return;
    }

    // Calm studio role colors (Kick terracotta, Snare amber, Hat sage, Chord sky)
    static const Rgb kRoleCol[4] = {
        {118, 42, 26},  // Drums / Kick
        {115, 76, 20},  // Snare / Clap
        {34, 96, 66},   // Hats / Perc
        {36, 78, 118},  // Chords / Melodic
    };
    uint16_t mask = free_studio() ? 0xFFFFu : active_chapter().unlocked_pads;

    for (int p = 0; p < kNumPads; ++p) {
        int slot = physical_to_kit_slot(p);
        int role = (slot == 0 || slot == 4) ? 0
                 : (slot == 1 || slot == 5) ? 1
                 : (slot == 2 || slot == 6 || slot == 7 || slot == 9 || slot == 11) ? 2 : 3;
        bool active = (mask & (1u << p)) != 0;
        float fl = pad_flash_[p];
        if (fl > 0.05f) {
            out_rgb[p][0] = static_cast<uint8_t>(clampi(static_cast<int>(kRoleCol[role].r + fl * 95), 0, 127));
            out_rgb[p][1] = static_cast<uint8_t>(clampi(static_cast<int>(kRoleCol[role].g + fl * 95), 0, 127));
            out_rgb[p][2] = static_cast<uint8_t>(clampi(static_cast<int>(kRoleCol[role].b + fl * 95), 0, 127));
        } else if (active) {
            float sc = (console_mode_ == ConsoleMode::Sample && slot == selected_pad_) ? breath : 0.72f;
            out_rgb[p][0] = static_cast<uint8_t>(kRoleCol[role].r * sc);
            out_rgb[p][1] = static_cast<uint8_t>(kRoleCol[role].g * sc);
            out_rgb[p][2] = static_cast<uint8_t>(kRoleCol[role].b * sc);
        } else {
            // Tier 2 soft 10% warm dim so non-lesson pads stay calm yet findable
            out_rgb[p][0] = 10; out_rgb[p][1] = 10; out_rgb[p][2] = 12;
        }
    }
}

void Studio::get_button_leds(uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    memset(out_btn, 0, static_cast<int>(Button::Count));
    if (view_ == ViewMode::PowerMenu) return;

    // Discrete 2 Hz pulse ONLY for physical LED-equipped focus buttons (AC50 uses discrete enums!)
    bool blink_hi = (static_cast<int>(time_sec_ * 4.0f) % 2) == 0;

    out_btn[static_cast<int>(Button::Play)] = playing_ ? 255 : 65;
    out_btn[static_cast<int>(Button::Stop)] = playing_ ? 140 : 40;
    out_btn[static_cast<int>(Button::SeqRecord)] = recording_ ? 255 : (
        (active_chapter().focus_button == Button::SeqRecord && !recording_) ? (blink_hi ? 200 : 50) : 45
    );
    out_btn[static_cast<int>(Button::Erase)] = erase_held_ ? 255 : 45;
    out_btn[static_cast<int>(Button::Mute)] = (console_mode_ == ConsoleMode::Mute) ? 255 : 50;
    out_btn[static_cast<int>(Button::Sample)] = (console_mode_ == ConsoleMode::Sample) ? 255 : (
        is_button_unlocked(Button::Sample) ? 55 : 0
    );
    out_btn[static_cast<int>(Button::Seq)] = (console_mode_ == ConsoleMode::Seq) ? 170 : (
        is_button_unlocked(Button::Seq) ? (active_chapter().focus_button == Button::Seq && blink_hi ? 220 : 55) : 0
    );
    out_btn[static_cast<int>(Button::TapTempo)] = 50;
    if (is_button_unlocked(Button::Loop)) out_btn[static_cast<int>(Button::Loop)] = 55;
}

bool Studio::load_profile_json(const char* json, size_t len) {
    UserProfile tmp;
    if (!parse_profile_json(json, len, tmp)) return false;
    profile_ = tmp;
    if (profile_.last_chapter < course_.chapter_count) {
        chapter_idx_ = profile_.last_chapter;
        bpm_ = course_.chapters[chapter_idx_].bpm;
    }
    sync_knob_targets_for_mode();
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
    sync_knob_targets_for_mode();
    return true;
}

bool Studio::export_mix_wav(const char* path) const {
    // Runs the EXACT same DspEngine class offline (zero code divergence from live audio!)
    const SequenceData& seq = seqs_[active_seq_];
    const int sc = clampi(seq.step_count, kSeqSteps2Bar, kSeqMaxSteps);
    const float loop_beats = static_cast<float>(sc) * 0.25f;
    const float dur_sec = (loop_beats / bpm_) * 60.0f + 0.80f; // +tail
    const uint32_t total_frames = static_cast<uint32_t>(dur_sec * kSampleRate);

    DspEngine off;
    off.init(&samples_);
    off.set_master_volume(0.92f);
    off.set_master_fx(1.0f, 0.14f, 0.0f, 0.14f, 0.0f, bpm_);

    std::vector<float> out_l(total_frames, 0.0f);
    std::vector<float> out_r(total_frames, 0.0f);

    const double beats_per_frame = static_cast<double>(bpm_) / (60.0 * static_cast<double>(kSampleRate));
    const double swing_frac = static_cast<double>(clampf(swing_pct_, 50.0f, 68.0f)) * 0.01;
    int last_s = -1;
    int last_bed = -1;
    int bslot = active_chapter().bed_slot;

    constexpr uint32_t kBlk = 64;
    for (uint32_t f = 0; f < total_frames; f += kBlk) {
        uint32_t n = (f + kBlk <= total_frames) ? kBlk : (total_frames - f);
        double cur_beat = static_cast<double>(f) * beats_per_frame;
        if (cur_beat < static_cast<double>(loop_beats)) {
            if (!bed_muted_ && bslot >= 0 && samples_.is_loaded(bslot)) {
                int cyc = static_cast<int>(cur_beat / 8.0);
                if (cyc != last_bed) {
                    last_bed = cyc;
                    float rate = bpm_ / active_chapter().bpm;
                    off.trigger_raw(bslot, 0.92f, pads_[bslot].level, 0.0f, 4, 2, rate, 0, 0);
                }
            }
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
