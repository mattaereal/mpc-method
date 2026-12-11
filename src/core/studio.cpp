// SPDX-License-Identifier: MIT
#include "studio.h"
#include "math_util.h"

#include <memory>
#include <stdio.h>

namespace mm {

namespace {

constexpr int kMirroredMap[16] = {
    0, 1, 1, 0,
    2, 5, 2, 6,
    8, 7, 10, 9,
    12, 13, 14, 15,
};

inline float norm_to_lpf_hz_ui(float norm) {
    return 80.0f * powf(245.0f, clampf(norm, 0.0f, 1.0f));
}

constexpr int kSettingsRowCount = 10;
constexpr int kPowerOptCount = 6;

} // namespace

IWidget* Studio::widget_for(WidgetKind k) {
    switch (k) {
        case WidgetKind::PadLab:       return &w_pad_lab_;
        case WidgetKind::StepGrid:     return &w_step_grid_;
        case WidgetKind::SoundShaper:  return &w_sound_shaper_;
        case WidgetKind::CompareQuiz:  return &w_compare_quiz_;
        case WidgetKind::ArrangeSlots: return &w_arrange_slots_;
        case WidgetKind::Playground:   return &w_playground_;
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
    str_copy(profile_.active_course, sizeof(profile_.active_course), course_.id);

    memset(&report_, 0, sizeof(report_));
    course_pack_count_ = 0;
    active_course_pack_idx_ = 0;
    active_course_dir_[0] = '\0';

    for (int s = 0; s < kTotalSlots; ++s) pads_[s] = course_.kit[s];
    for (int p = 0; p < kNumPads; ++p) pg_pads_[p] = course_.kit[p];
    for (int i = 0; i < kNumSequences; ++i) {
        memset(&seqs_[i], 0, sizeof(SequenceData));
        seqs_[i].step_count = kSeqSteps2Bar;
        memset(&pg_seqs_[i], 0, sizeof(SequenceData));
        pg_seqs_[i].step_count = kSeqSteps2Bar;
    }
    has_pg_project_ = false;
    in_playground_ctx_ = false;
    for (int t = 0; t < kNumTracks; ++t) pg_track_muted_[t] = false;
    memset(course_prog_, 0, sizeof(course_prog_));

    active_seq_ = 0;
    lesson_idx_ = 0;
    view_ = ViewMode::Lesson;
    settings_return_view_ = ViewMode::Lesson;
    power_return_view_ = ViewMode::Lesson;
    usb_return_view_ = ViewMode::Lesson;
    console_mode_ = ConsoleMode::Seq;

    playing_ = false;
    recording_ = false;
    seq_just_started_ = false;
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
    erase_started_in_lesson_ = false;
    note_repeat_on_ = false;
    note_repeat_div_ = 1;
    held_pads_mask_ = 0;
    memset(held_pad_vel_, 0, sizeof(held_pad_vel_));
    nr_phase_ = 0.0f;
    song_chain_[0] = 0; song_chain_[1] = 0; song_chain_[2] = 1; song_chain_[3] = 1;
    song_chain_[4] = 0; song_chain_[5] = 2; song_chain_[6] = 1; song_chain_[7] = 3;
    song_len_ = 4;
    song_cursor_ = 0;
    song_play_idx_ = 0;
    song_mode_active_ = false;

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
    why_lesson_idx_ = 0;
    why_scroll_ = 0;
    settings_cursor_ = 0;
    settings_reset_confirm_ = false;
    credits_view_ = false;
    credits_scroll_ = 0;
    power_cursor_ = 1;
    power_confirm_target_ = -1;
    exit_action_ = ExitAction::None;

    usb_sd_status_ = UsbSdStatus::Idle;
    usb_sd_msg_[0] = '\0';
    usb_sd_enter_req_ = false;
    usb_sd_exit_req_ = false;
    export_wav_req_ = false;

    profile_dirty_ = false;
    toast_timer_ = 0.0f;
    toast_text_[0] = '\0';

    dsp_.set_master_volume(0.86f);
    push_master_fx();
    select_lesson(0);
    view_ = ViewMode::BootSplash;
    boot_timer_ = 0.0f;
}

void Studio::set_sd_root(const char* sd_root) {
    sd_browser_.set_root(sd_root);
}

bool Studio::load_sd_wav_to_pad(int pad_slot, const char* wav_path) {
    if (pad_slot < 0 || pad_slot >= kNumPads || !wav_path || !wav_path[0]) return false;
    if (strlen(wav_path) >= sizeof(pads_[pad_slot].sample_path)) {
        show_toast("WAV path too long", 1.4f);
        return false;
    }
    dsp_.begin_reload();
    bool ok = samples_.load_wav_file(pad_slot, wav_path);
    dsp_.end_reload();
    if (!ok) {
        show_toast("Could not load WAV (check format/size)", 1.6f);
        return false;
    }
    const char* base = strrchr(wav_path, '/');
    base = base ? (base + 1) : wav_path;
    char stem[64];
    str_copy(stem, sizeof(stem), base);
    size_t n = strlen(stem);
    if (n > 4 && strcasecmp(stem + n - 4, ".wav") == 0) stem[n - 4] = '\0';
    char short_name[16];
    str_copy(short_name, sizeof(short_name), stem);
    str_copy(pads_[pad_slot].name, sizeof(pads_[pad_slot].name), short_name);
    str_copy(pads_[pad_slot].sample_path, sizeof(pads_[pad_slot].sample_path), wav_path);
    pads_[pad_slot].start_frame = 0;
    pads_[pad_slot].end_frame = 0;
    pads_[pad_slot].tune_semi = 0.0f;
    pads_[pad_slot].attack_ms = 0.0f;
    pads_[pad_slot].decay_ms = 0.0f;
    if (in_playground_ctx_) pg_pads_[pad_slot] = pads_[pad_slot];
    int flash_p = (layout() == PadLayout::Standard) ? pad_slot : -1;
    trigger_slot_direct(pad_slot, 112, flash_p);
    sync_knob_targets();
    char msg[44];
    snprintf(msg, sizeof(msg), "Loaded %s -> Pad %d!", short_name, pad_slot + 1);
    show_toast(msg, 1.6f);
    return true;
}

bool Studio::copy_sample_slot(int dst_slot, int src_slot) {
    if (dst_slot < 0 || dst_slot >= kTotalSlots || src_slot < 0 || src_slot >= kTotalSlots) return false;
    if (dst_slot == src_slot) return samples_.is_loaded(src_slot);
    if (!samples_.is_loaded(src_slot)) return false;
    const SampleBuffer& sb = samples_.slot(src_slot);
    dsp_.begin_reload();
    bool ok = samples_.load_pcm(dst_slot, sb.pcm.data(), sb.frames, sb.channels);
    dsp_.end_reload();
    if (ok) pads_[dst_slot] = pads_[src_slot];
    return ok;
}

bool Studio::resample_pad_with_fx(int pad_slot) {
    if (pad_slot < 0 || pad_slot >= kTotalSlots || !samples_.is_loaded(pad_slot)) return false;
    const SampleBuffer& src = samples_.slot(pad_slot);
    const PadParams& pm = pads_[pad_slot];

    uint32_t sf = (pm.start_frame < src.frames) ? pm.start_frame : 0u;
    uint32_t ef = (pm.end_frame > sf && pm.end_frame <= src.frames) ? pm.end_frame : src.frames;
    float rate = semitones_to_rate(pm.tune_semi);
    uint32_t body_frames = static_cast<uint32_t>(static_cast<float>(ef - sf) / (rate > 0.125f ? rate : 0.125f));
    float safe_bpm = clampf(bpm_, 60.0f, 190.0f);
    float dly_sec = (master_dly_ > 0.05f) ? (3.5f * 0.75f * (60.0f / safe_bpm)) : 0.0f;
    float rev_sec = (master_rev_ > 0.18f) ? 1.10f : 0.0f;
    float tail_sec = clampf(fmaxf(0.14f, fmaxf(dly_sec, rev_sec)), 0.14f, 3.5f);
    uint32_t tail_frames = static_cast<uint32_t>(kSampleRate * tail_sec);
    uint32_t total = body_frames + tail_frames;
    if (total < 256u) total = 256u;
    if (total > SampleStore::kMaxClipFrames) total = SampleStore::kMaxClipFrames;

    std::unique_ptr<DspEngine> off(new DspEngine());
    off->init(&samples_);
    off->set_master_volume(1.0f);
    off->set_master_fx(master_lpf_, master_reso_, master_hpf_, master_rev_, master_dly_, safe_bpm);
    off->skip_startup_fade();
    off->trigger_pad(pad_slot, pm, 1.0f, 1.0f);

    std::vector<float> fl(total, 0.0f);
    std::vector<float> fr(total, 0.0f);
    constexpr uint32_t kBlk = 128;
    for (uint32_t f = 0; f < total; f += kBlk) {
        uint32_t n = (f + kBlk <= total) ? kBlk : (total - f);
        off->render_f32(fl.data() + f, fr.data() + f, static_cast<int>(n));
    }

    // Safe peak normalization to -0.8 dBFS (0.91) + trailing silence trim
    float pk = 0.0f;
    uint32_t last_nz = 256u;
    for (uint32_t i = 0; i < total; ++i) {
        float a = fabsf_mm(fl[i]) > fabsf_mm(fr[i]) ? fabsf_mm(fl[i]) : fabsf_mm(fr[i]);
        if (a > pk) pk = a;
        if (a > 0.002f) last_nz = i + 1u;
    }
    if (pk < 1e-4f) return false;
    uint32_t out_frames = (last_nz + 256u < total) ? (last_nz + 256u) : total;
    float norm_g = (pk > 0.02f) ? clampf(0.91f / pk, 0.25f, 3.0f) : 1.0f;
    std::vector<int16_t> pcm(static_cast<size_t>(out_frames) * 2u);
    for (uint32_t i = 0; i < out_frames; ++i) {
        float l = clampf(fl[i] * norm_g, -1.0f, 1.0f);
        float r = clampf(fr[i] * norm_g, -1.0f, 1.0f);
        if (i + 88u >= out_frames) {
            float t = static_cast<float>(out_frames - 1u - i) / 88.0f;
            l *= t; r *= t;
        }
        pcm[i * 2u + 0u] = static_cast<int16_t>(l * 32767.0f);
        pcm[i * 2u + 1u] = static_cast<int16_t>(r * 32767.0f);
    }

    dsp_.begin_reload();
    bool ok = samples_.load_pcm(pad_slot, pcm.data(), out_frames, 2);
    dsp_.end_reload();
    if (!ok) return false;

    pads_[pad_slot].start_frame = 0;
    pads_[pad_slot].end_frame = 0;
    pads_[pad_slot].tune_semi = 0.0f;
    pads_[pad_slot].attack_ms = 0.0f;
    pads_[pad_slot].decay_ms = 0.0f;
    pads_[pad_slot].lpf_norm = 1.0f;
    pads_[pad_slot].hpf_norm = 0.0f;
    reset_master_fx_neutral();
    sync_knob_targets();
    return true;
}

void Studio::set_note_repeat(bool on) {
    note_repeat_on_ = on;
    nr_phase_ = 0.0f;
}

void Studio::cycle_note_repeat_div(int dir) {
    note_repeat_div_ = (note_repeat_div_ + (dir >= 0 ? 1 : 2)) % 3;
    static const char* kDivs[3] = {"Note Repeat: 1/8", "Note Repeat: 1/16", "Note Repeat: 1/32"};
    show_toast(kDivs[note_repeat_div_], 1.1f);
}

void Studio::set_song_slot_seq(int idx, uint8_t seq_0_3) {
    if (idx < 0 || idx >= kMaxSongSlots) return;
    song_chain_[idx] = seq_0_3 & 3u;
}

void Studio::cycle_song_len() {
    int next = 4;
    if (song_len_ == 2) next = 4;
    else if (song_len_ == 4) next = 8;
    else next = 2;
    song_len_ = next;
    if (song_cursor_ >= song_len_) song_cursor_ = song_len_ - 1;
    if (song_play_idx_ >= song_len_) song_play_idx_ = 0;
}

bool Studio::load_course_from_dir(const char* course_dir) {
    if (!course_dir || !course_dir[0]) return false;
    dsp_.begin_reload();
    str_copy(active_course_dir_, sizeof(active_course_dir_), course_dir);

    char cjson[384];
    snprintf(cjson, sizeof(cjson), "%s/course.json", course_dir);
    std::unique_ptr<CourseData> loaded_course(new CourseData());
    if (load_course_json_file(cjson, *loaded_course)) {
        course_ = *loaded_course;
    } else {
        load_builtin_course(course_);
    }

    samples_.clear_all();
    int loaded = load_course_samples(course_, course_dir, samples_);
    char prov[384];
    snprintf(prov, sizeof(prov), "%s/PROVENANCE.csv", course_dir);
    load_provenance_csv(prov, course_);

    // Preserve user Playground pad edits & custom SD WAVs on live USB-SD reload!
    int start_s = in_playground_ctx_ ? kNumPads : 0;
    for (int s = start_s; s < kTotalSlots; ++s) pads_[s] = course_.kit[s];
    if (!has_pg_project_ && !in_playground_ctx_) {
        for (int p = 0; p < kNumPads; ++p) pg_pads_[p] = course_.kit[p];
    }
    str_copy(profile_.active_course, sizeof(profile_.active_course), course_.id);
    dsp_.end_reload();
    if (in_playground_ctx_) reload_custom_playground_samples();

    if (lesson_idx_ >= course_.lesson_count) lesson_idx_ = 0;
    return loaded > 0;
}

void Studio::save_course_progress(const char* cid, uint32_t mask) {
    if (!cid || !cid[0]) return;
    for (int i = 0; i < kMaxCourses; ++i) {
        if (strcmp(course_prog_[i].id, cid) == 0) {
            course_prog_[i].mask = mask;
            return;
        }
    }
    for (int i = 0; i < kMaxCourses; ++i) {
        if (!course_prog_[i].id[0]) {
            str_copy(course_prog_[i].id, sizeof(course_prog_[i].id), cid);
            course_prog_[i].mask = mask;
            return;
        }
    }
}

uint32_t Studio::load_course_progress(const char* cid) const {
    if (!cid || !cid[0]) return 0u;
    for (int i = 0; i < kMaxCourses; ++i) {
        if (strcmp(course_prog_[i].id, cid) == 0) return course_prog_[i].mask;
    }
    return 0u;
}

int Studio::scan_courses_dir(const char* courses_dir) {
    course_pack_count_ = scan_course_packs(courses_dir, course_packs_, kMaxCourses);
    active_course_pack_idx_ = 0;
    for (int i = 0; i < course_pack_count_; ++i) {
        if (str_eq(course_packs_[i].id, course_.id)) {
            active_course_pack_idx_ = i;
            break;
        }
    }
    return course_pack_count_;
}

bool Studio::switch_course_pack(int pack_idx) {
    if (course_pack_count_ <= 0) return false;
    pack_idx = ((pack_idx % course_pack_count_) + course_pack_count_) % course_pack_count_;
    save_course_progress(course_.id, profile_.completed_mask);
    active_course_pack_idx_ = pack_idx;
    if (!load_course_from_dir(course_packs_[pack_idx].dir)) return false;
    profile_.completed_mask = load_course_progress(course_.id);
    select_lesson(0);
    profile_dirty_ = true;
    char msg[48];
    snprintf(msg, sizeof(msg), "Course: %s", course_.title);
    show_toast(msg, 1.5f);
    return true;
}

void Studio::show_toast(const char* msg, float dur) {
    if (!msg) return;
    str_copy(toast_text_, sizeof(toast_text_), msg);
    toast_timer_ = dur;
}

void Studio::snapshot_playground_state() {
    for (int i = 0; i < kNumSequences; ++i) pg_seqs_[i] = seqs_[i];
    for (int p = 0; p < kNumPads; ++p) pg_pads_[p] = pads_[p];
    for (int t = 0; t < kNumTracks; ++t) pg_track_muted_[t] = track_muted_[t];
    pg_bpm_ = bpm_;
    pg_swing_ = swing_pct_;
    pg_quant_ = quant_strength_;
    has_pg_project_ = true;
}

void Studio::restore_playground_state() {
    if (!has_pg_project_) return;
    for (int i = 0; i < kNumSequences; ++i) seqs_[i] = pg_seqs_[i];
    for (int p = 0; p < kNumPads; ++p) pads_[p] = pg_pads_[p];
    for (int t = 0; t < kNumTracks; ++t) track_muted_[t] = pg_track_muted_[t];
    bpm_ = clampf(pg_bpm_, 60.0f, 190.0f);
    swing_pct_ = clampf(pg_swing_, 50.0f, 68.0f);
    quant_strength_ = pg_quant_;
    reload_custom_playground_samples();
}

void Studio::reload_custom_playground_samples() {
    for (int p = 0; p < kNumPads; ++p) {
        if (pads_[p].sample_path[0] == '/') {
            dsp_.begin_reload();
            samples_.load_wav_file(p, pads_[p].sample_path);
            dsp_.end_reload();
        }
    }
}

void Studio::restore_course_kit_samples() {
    if (!active_course_dir_[0]) return;
    for (int p = 0; p < kNumPads; ++p) {
        if (pg_pads_[p].sample_path[0] == '/' && course_.kit[p].sample_path[0]) {
            char full[384];
            snprintf(full, sizeof(full), "%s/%s", active_course_dir_, course_.kit[p].sample_path);
            dsp_.begin_reload();
            samples_.load_wav_file(p, full);
            dsp_.end_reload();
        }
    }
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
        seq_just_started_ = !with_count_in;
        last_step_ = -1;
        last_click_beat_ = -999;
        edit_cursor_active_ = false;
    } else {
        recording_ = false;
        seq_just_started_ = false;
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
    toast_timer_ = 0.0f;
    toast_text_[0] = '\0';
    sync_knob_targets();
}

void Studio::set_active_seq(int idx) {
    active_seq_ = ((idx % kNumSequences) + kNumSequences) % kNumSequences;
    edit_step_ = 0;
    edit_cursor_active_ = false;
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
    selected_pad_ = clampi(p, 0, kTotalSlots - 1);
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

bool Studio::trigger_slot_record(int slot, uint8_t velocity, int flash_pad, bool record_if_armed) {
    slot = clampi(slot, 0, kNumPads - 1);
    uint8_t vel = full_level_on_ ? 127 : clampi(velocity, 16, 127);
    dsp_.trigger_pad(slot, pads_[slot], static_cast<float>(vel) / 127.0f, 1.0f);
    if (flash_pad >= 0 && flash_pad < kNumPads) pad_flash_[flash_pad] = 1.0f;

    if (record_if_armed && recording_ && playing_ && song_beat_ >= 0.0f) {
        SequenceData& seq = seqs_[active_seq_];
        int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
        const float swing_frac = clampf(swing_pct_, 50.0f, 68.0f) * 0.01f;
        const float loop_beats = static_cast<float>(sc) * 0.25f;

        // Find nearest swung step grid target so Quantize Off/50% preserves true swung pocket (fixes P2 #20!)
        int best_step = 0;
        float best_beat_err = 999.0f;
        for (int s = 0; s < sc; ++s) {
            float target_b = static_cast<float>(s / 2) * 0.5f + ((s & 1) ? swing_frac * 0.5f : 0.0f);
            float err = song_beat_ - target_b;
            if (err > loop_beats * 0.5f) err -= loop_beats;
            if (err < -loop_beats * 0.5f) err += loop_beats;
            if (fabsf_mm(err) < fabsf_mm(best_beat_err)) {
                best_beat_err = err;
                best_step = s;
            }
        }
        float raw_off_ms = best_beat_err * (60000.0f / bpm_);
        float stored_off = raw_off_ms;
        if (quant_strength_ == QuantizeStrength::Full100) stored_off = 0.0f;
        else if (quant_strength_ == QuantizeStrength::Half50) stored_off = raw_off_ms * 0.5f;

        last_hit_offset_ms_ = static_cast<int8_t>(clampi(static_cast<int>(roundf(raw_off_ms)), -45, 45));
        last_hit_vel_ = vel;
        last_hit_timer_ = 1.6f;

        int tr = pads_[slot].track_idx % kNumTracks;
        StepCell& cell = seq.tracks[tr][best_step];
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
                static_cast<uint8_t>(best_step), static_cast<uint8_t>(slot),
                cell.vel, cell.micro_ms, true
            };
            redo_len_ = 0;
        }
        return true;
    }
    return false;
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
    int sc = clampi(seq.step_count, 16, kSeqMaxSteps); // Fixes P0 #7 OOB guard!
    uint16_t bit = static_cast<uint16_t>(1u << slot);
    int cleared = 0;
    for (int tr = 0; tr < kNumTracks; ++tr) {
        for (int st = 0; st < sc; ++st) {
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
    if (l.widget == WidgetKind::SoundShaper && l.shaper_viz == ShaperViz::MixFix) {
        out.knob_count = 1;
        if (wstate_.mix_round == 0) out.knobs[0] = {KnobParam::MasterHpf, "HPF Mud"};
        else if (wstate_.mix_round == 1) out.knobs[0] = {KnobParam::MasterLpf, "LPF Tone"};
        else out.knobs[0] = {KnobParam::PadLevel, "Snare Lvl"};
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]),
                 wstate_.mix_hearing_pro ? "B2: Your Mix" : "B2: Pro Fix");
        return;
    }
    if (l.widget != WidgetKind::Playground) return;

    // Compact 3-knob labels guarantee zero clipping at 97px column width (fixes P2 #19!)
    out.knob_count = 0;
    if (console_mode_ == ConsoleMode::Seq) {
        out.knob_count = 3;
        out.knobs[0] = {KnobParam::Quantize,  "Snap"};
        out.knobs[1] = {KnobParam::MasterLpf, "Filt"};
        out.knobs[2] = {KnobParam::Swing,     "Swg"};
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Topics");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Preset");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    } else if (console_mode_ == ConsoleMode::TimeCorrect) {
        out.knob_count = 3;
        out.knobs[0] = {KnobParam::Quantize,   "Snap"};
        out.knobs[1] = {KnobParam::MicroShift, "Shft"};
        out.knobs[2] = {KnobParam::Swing,      "Swg"};
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Preset");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    } else if (console_mode_ == ConsoleMode::Sample) {
        out.knob_count = 3;
        if (sample_page_ == 0) {
            out.knobs[0] = {KnobParam::PadStart, "Strt"};
            out.knobs[1] = {KnobParam::PadEnd,   "End"};
            out.knobs[2] = {KnobParam::PadTune,  "Tune"};
        } else {
            out.knobs[0] = {KnobParam::PadAttack, "Atk"};
            out.knobs[1] = {KnobParam::PadDecay,  "Dec"};
            out.knobs[2] = {KnobParam::PadLevel,  "Lvl"};
        }
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Page");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    } else if (console_mode_ == ConsoleMode::KnobFx) {
        out.knob_count = 3;
        out.knobs[0] = {KnobParam::MasterLpf,   "Cut"};
        out.knobs[1] = {KnobParam::MasterReso,  "Reso"};
        out.knobs[2] = {KnobParam::MasterDelay, "Echo"};
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Reset FX");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    } else if (console_mode_ == ConsoleMode::SixteenLevels || console_mode_ == ConsoleMode::Chop) {
        out.knob_count = 3;
        out.knobs[0] = {KnobParam::MasterLpf,    "Cut"};
        out.knobs[1] = {KnobParam::MasterDelay,  "Echo"};
        out.knobs[2] = {KnobParam::MasterReverb, "Rev"};
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Preset");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Groove");
    } else if (console_mode_ == ConsoleMode::SampleSelect) {
        out.knob_count = 0;
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Up Dir");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), "B3: Load");
    } else if (console_mode_ == ConsoleMode::Song) {
        out.knob_count = 0;
        str_copy(out.softkeys[0], sizeof(out.softkeys[0]), "B1: Seq");
        str_copy(out.softkeys[1], sizeof(out.softkeys[1]), "B2: Length");
        str_copy(out.softkeys[2], sizeof(out.softkeys[2]), song_mode_active_ ? "B3: Stop Song" : "B3: Play Song");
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
    if (slen < 64u) slen = 64u;
    uint32_t min_span = (slen > 512u) ? 256u : (slen / 2u);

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
        case KnobParam::PadStart: {
            uint32_t max_sf = (slen > min_span) ? (slen - min_span) : 0u;
            uint32_t cur_ef = (sp.end_frame > 0 && sp.end_frame <= slen) ? sp.end_frame : slen;
            if (cur_ef > min_span && (cur_ef - min_span) < max_sf) max_sf = cur_ef - min_span;
            sp.start_frame = static_cast<uint32_t>(norm * 0.85f * slen);
            if (sp.start_frame > max_sf) sp.start_frame = max_sf;
            break;
        }
        case KnobParam::PadEnd: {
            uint32_t ef = static_cast<uint32_t>(clampf(norm, 0.1f, 1.0f) * slen);
            if (ef > slen) ef = slen;
            if (ef < sp.start_frame + min_span) ef = (sp.start_frame + min_span <= slen) ? (sp.start_frame + min_span) : slen;
            sp.end_frame = ef;
            break;
        }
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
    sync_knob_targets(); // Fixes P1 #12 stale knob_enter_raw_ after SysEx 0x42 boot poll!
}

void Studio::select_lesson(uint8_t idx) {
    if (idx >= course_.lesson_count) idx = 0;

    // Preserve Playground beat cleanly whenever leaving Playground (fixes P0 #5!)
    if (in_playground_ctx_) {
        snapshot_playground_state();
    }

    lesson_idx_ = idx;
    profile_.last_lesson = idx;
    profile_dirty_ = true;

    const LessonSpec& l = course_.lessons[idx];
    bool entering_pg = (l.widget == WidgetKind::Playground);

    // Always clear transient recording / micro-shift / note-repeat / song-mode / track mutes on switch
    bool was_pg = in_playground_ctx_;
    recording_ = false;
    micro_shift_ms_ = 0;
    note_repeat_on_ = false;
    held_pads_mask_ = 0;
    song_mode_active_ = false;
    for (int t = 0; t < kNumTracks; ++t) track_muted_[t] = false;

    if (entering_pg) {
        in_playground_ctx_ = true;
        selected_pad_ = 3; // Rhodes ready for SAMPLE / 16 LEVELS
        if (has_pg_project_) {
            restore_playground_state();
        } else {
            active_seq_ = 0;
            for (int i = 0; i < kNumSequences; ++i) {
                memset(&seqs_[i], 0, sizeof(SequenceData));
                seqs_[i].step_count = kSeqSteps2Bar;
            }
            for (int p = 0; p < kNumPads; ++p) pads_[p] = course_.kit[p];
            bpm_ = 90.0f;
            swing_pct_ = 50.0f;
            quant_strength_ = QuantizeStrength::Half50;
        }
    } else {
        in_playground_ctx_ = false;
        if (was_pg) restore_course_kit_samples();
        active_seq_ = 0;
        selected_pad_ = 0;
        for (int s = 0; s < kTotalSlots; ++s) pads_[s] = course_.kit[s];
        if (!l.carry_pattern && l.default_bpm > 40.0f) {
            bpm_ = l.default_bpm;
        } else if (bpm_ < 60.0f || bpm_ > 190.0f) {
            bpm_ = l.default_bpm > 40.0f ? l.default_bpm : 90.0f;
        }
    }

    dsp_.stop_all_voices();
    dsp_.stop_demo();
    dsp_.clear_fx_buffers();
    reset_master_fx_neutral();
    view_ = ViewMode::Lesson;
    console_mode_ = ConsoleMode::Seq;
    topics_cursor_ = idx;
    why_scroll_ = 0;
    erase_started_in_lesson_ = false;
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
    if (lesson_idx_ >= 32) return;
    uint32_t bit = (1u << lesson_idx_);
    if ((profile_.completed_mask & bit) == 0) {
        profile_.completed_mask |= bit;
        profile_dirty_ = true;
    }
    dsp_.trigger_click(true, 0.28f);
}

int Studio::why_max_scroll() const {
    int lidx = clampi(why_lesson_idx_, 0, course_.lesson_count - 1);
    const AaFont& cf = card_font_for(font_size());
    uint32_t dummy[1] = {};
    Canvas meas(dummy);
    int vis_lines = (192 - 34) / (static_cast<int>(cf.line_h) + 2);
    if (vis_lines < 1) vis_lines = 1;
    // Measure wrapped lines safely without writing framebuffer (skip=999 never draws!)
    int total = meas.draw_wrapped(cf, 16, 34, 288, 34, course_.lessons[lidx].why, 0, 999);
    int max_skip = (total > vis_lines) ? (total - vis_lines) : 0;
    return (max_skip + 1) / 2; // 2 lines per scroll click
}

void Studio::open_view(ViewMode v) {
    toast_timer_ = 0.0f;
    toast_text_[0] = '\0';
    erase_started_in_lesson_ = false;

    if (v == ViewMode::PowerMenu && view_ != ViewMode::PowerMenu) {
        power_return_view_ = view_; // Separate return slot fixes P0 #3 Settings <-> PowerMenu trap!
        power_confirm_target_ = -1;
        power_cursor_ = 1;
    } else if (v == ViewMode::Settings && view_ != ViewMode::Settings) {
        settings_return_view_ = view_;
        credits_view_ = false;
        settings_reset_confirm_ = false;
    } else if (v == ViewMode::WhyCard) {
        why_lesson_idx_ = (view_ == ViewMode::Topics)
            ? static_cast<uint8_t>(clampi(topics_cursor_, 0, course_.lesson_count - 1))
            : lesson_idx_;
        why_scroll_ = 0;
    } else if (v == ViewMode::Topics) {
        topics_cursor_ = lesson_idx_;
    }
    view_ = v;
    if (v == ViewMode::Lesson) sync_knob_targets();
}

void Studio::begin_usb_sd_mode(ViewMode return_to) {
    set_playing(false);
    dsp_.stop_all_voices();
    dsp_.stop_demo();
    usb_return_view_ = return_to;
    usb_sd_status_ = UsbSdStatus::Mounting;
    str_copy(usb_sd_msg_, sizeof(usb_sd_msg_), "Saving & unmounting SD card safely...");
    usb_sd_enter_req_ = true;
    usb_sd_exit_req_ = false;
    view_ = ViewMode::UsbSdAccess;
}

bool Studio::consume_usb_sd_enter() {
    bool r = usb_sd_enter_req_;
    usb_sd_enter_req_ = false;
    return r;
}

bool Studio::consume_usb_sd_exit() {
    bool r = usb_sd_exit_req_;
    usb_sd_exit_req_ = false;
    return r;
}

void Studio::set_usb_sd_state(UsbSdStatus st, const char* msg) {
    usb_sd_status_ = st;
    if (msg) str_copy(usb_sd_msg_, sizeof(usb_sd_msg_), msg);
}

void Studio::finish_usb_sd_exit(bool ok, const char* msg) {
    usb_sd_status_ = UsbSdStatus::Idle;
    view_ = (usb_return_view_ == ViewMode::UsbSdAccess) ? ViewMode::Lesson : usb_return_view_;
    if (view_ == ViewMode::Lesson) sync_knob_targets();
    show_toast(msg ? msg : (ok ? "SD Card Reconnected!" : "Returned to MPC Method"), 1.8f);
}

bool Studio::consume_export_wav_request() {
    bool r = export_wav_req_;
    export_wav_req_ = false;
    return r;
}

void Studio::run_groove_check() {
    evaluate_groove(seqs_[active_seq_], swing_pct_, report_);
    view_ = ViewMode::GrooveCheck;
}

void Studio::execute_power_selection() {
    // 0=Stay, 1=USB SD Access, 2=Stock MPC 1.4, 3=MP Selector, 4=Reboot (2x), 5=Power Off (2x)
    if (power_cursor_ == 0) {
        power_confirm_target_ = -1;
        view_ = power_return_view_;
        if (view_ == ViewMode::Lesson) sync_knob_targets();
        dsp_.trigger_click(false, 0.25f);
    } else if (power_cursor_ == 1) {
        power_confirm_target_ = -1;
        begin_usb_sd_mode(power_return_view_);
    } else if (power_cursor_ == 2) {
        power_confirm_target_ = -1;
        exit_action_ = ExitAction::LaunchMpcApp;
    } else if (power_cursor_ == 3) {
        power_confirm_target_ = -1;
        exit_action_ = ExitAction::ReturnToSelector;
    } else if (power_cursor_ == 4) {
        if (power_confirm_target_ != 4) { power_confirm_target_ = 4; dsp_.trigger_click(true, 0.30f); }
        else { power_confirm_target_ = -1; exit_action_ = ExitAction::Reboot; }
    } else if (power_cursor_ == 5) {
        if (power_confirm_target_ != 5) { power_confirm_target_ = 5; dsp_.trigger_click(true, 0.30f); }
        else { power_confirm_target_ = -1; exit_action_ = ExitAction::PowerOff; }
    }
}

void Studio::activate_settings_row(int dir) {
    if (settings_cursor_ != 6) settings_reset_confirm_ = false;
    switch (settings_cursor_) {
        case 0: // Theme
            profile_.theme = (profile_.theme == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.26f);
            break;
        case 1: // Font Size
            profile_.font_size = static_cast<uint8_t>((profile_.font_size + (dir >= 0 ? 1 : 2)) % 3);
            profile_dirty_ = true;
            why_scroll_ = 0;
            dsp_.trigger_click(true, 0.26f);
            break;
        case 2: // Pad Posture
            profile_.layout = (profile_.layout == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.26f);
            break;
        case 3: // Metronome Click
            profile_.metronome_on = (profile_.metronome_on == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(profile_.metronome_on != 0, 0.26f);
            break;
        case 4: // USB SD Card Access
            begin_usb_sd_mode(settings_return_view_);
            break;
        case 5: // Export Mix, Stems & XPM
            export_wav_req_ = true;
            show_toast("Exporting WAV, Stems & XPM...", 1.6f);
            dsp_.trigger_click(true, 0.28f);
            break;
        case 6: // Reset Progress (2x confirm)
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
        case 7: // Intro On Boot
            profile_.intro_dismissed = (profile_.intro_dismissed == 0) ? 1 : 0;
            profile_dirty_ = true;
            dsp_.trigger_click(true, 0.26f);
            break;
        case 8: // Course Pack Switcher
            if (course_pack_count_ > 1) {
                switch_course_pack(active_course_pack_idx_ + (dir >= 0 ? 1 : -1));
            } else {
                show_toast("Drop packs in /MPC-Method/courses/", 1.6f);
            }
            break;
        case 9: // Audio Credits
            credits_view_ = true;
            credits_scroll_ = 0;
            dsp_.trigger_click(true, 0.26f);
            break;
        default:
            break;
    }
}

void Studio::on_pad(int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= kNumPads) return;

    if (!pressed) {
        held_pads_mask_ &= static_cast<uint16_t>(~(1u << pad));
        release_synth_tag(100 + pad);
        if (view_ == ViewMode::Lesson && active_widget_) {
            WidgetContext ctx{*this, active_lesson(), wstate_};
            active_widget_->on_pad(ctx, pad, velocity, false);
        }
        return;
    }

    if (view_ == ViewMode::UsbSdAccess) return;

    if (view_ == ViewMode::BootSplash) {
        finish_boot_splash();
        return;
    }

    if (view_ == ViewMode::Welcome) {
        view_ = ViewMode::Lesson;
        sync_knob_targets();
        dsp_.trigger_click(true, 0.24f);
        return;
    }

    if (view_ == ViewMode::PowerMenu) {
        if (pad < kPowerOptCount) {
            if (power_cursor_ != pad) power_confirm_target_ = -1; // Fixes P0 #4 pad confirm bypass!
            power_cursor_ = pad;
            execute_power_selection();
        }
        return;
    }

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

    if (shift_held_) {
        if (active_lesson().widget == WidgetKind::Playground ||
            (active_lesson().widget == WidgetKind::PadLab &&
             active_lesson().pad_lab_sub == PadLabSub::LiveRecBridge)) {
            if (pad == 0) {
                full_level_on_ = !full_level_on_;
                show_toast(full_level_on_ ? "Full Level ON (127)" : "Full Level OFF (Dynamics)", 1.3f);
                return;
            }
            if (pad == 2 && active_lesson().widget == WidgetKind::Playground) {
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
            if (pad == 10 && active_lesson().widget == WidgetKind::Playground) {
                if (resample_pad_with_fx(selected_pad_)) {
                    int fp = (layout() == PadLayout::Standard) ? selected_pad_ : -1;
                    trigger_slot_direct(selected_pad_, 112, fp);
                    show_toast("1.4 Resample: Flattened Pad FX!", 1.5f);
                }
                return;
            }
            if (pad == 11 && active_lesson().widget == WidgetKind::Playground) {
                ConsoleMode nxt = (console_mode_ == ConsoleMode::Song) ? ConsoleMode::Seq : ConsoleMode::Song;
                set_console_mode(nxt);
                show_toast(nxt == ConsoleMode::Song ? "Song Mode (SHIFT+P12)" : "Back to Seq", 1.3f);
                return;
            }
            if (pad == 13 && active_lesson().widget == WidgetKind::Playground) {
                ConsoleMode nxt = (console_mode_ == ConsoleMode::TimeCorrect) ? ConsoleMode::Seq : ConsoleMode::TimeCorrect;
                set_console_mode(nxt);
                show_toast(nxt == ConsoleMode::TimeCorrect ? "Time Correct (SHIFT+P14)" : "Back to Seq", 1.3f);
                return;
            }
        }
    }

    // Track held pads ONLY for real playable Lesson pads (never SHIFT+Pad shortcuts or modals!)
    if (!shift_held_) {
        held_pads_mask_ |= static_cast<uint16_t>(1u << pad);
        held_pad_vel_[pad] = clampi(velocity, 16, 127);
    }

    if (active_widget_) {
        WidgetContext ctx{*this, active_lesson(), wstate_};
        active_widget_->on_pad(ctx, pad, velocity, pressed);
    }
}

void Studio::on_aftertouch(int pad, uint8_t pressure) {
    // Live Poly-Aftertouch velocity modulation during NOTE REPEAT rolls!
    if (pad >= 0 && pad < kNumPads) {
        held_pad_vel_[pad] = clampi(pressure, 20, 127);
    } else if (pad == -1) {
        for (int i = 0; i < kNumPads; ++i) {
            if (held_pads_mask_ & (1u << i)) held_pad_vel_[i] = clampi(pressure, 20, 127);
        }
    }
}

void Studio::on_button(Button btn, bool pressed) {
    if (btn == Button::Shift) { shift_held_ = pressed; return; }
    if (btn == Button::Erase) {
        erase_held_ = pressed;
        if (pressed) {
            erase_started_in_lesson_ = (view_ == ViewMode::Lesson && is_button_enabled(Button::Erase));
            erase_used_ = false;
            // Immediate SHIFT + ERASE on press fixes P2 #17 release-order trap!
            if (erase_started_in_lesson_ && shift_held_ && active_lesson().widget == WidgetKind::Playground) {
                clear_active_sequence();
                erase_used_ = true;
                show_toast("Cleared active sequence!", 1.2f);
            }
            return;
        }
        if (erase_started_in_lesson_ && !erase_used_ && view_ == ViewMode::Lesson &&
            is_button_enabled(Button::Erase) && active_widget_) {
            WidgetContext ctx{*this, active_lesson(), wstate_};
            active_widget_->on_button(ctx, Button::Erase, true);
        }
        erase_started_in_lesson_ = false;
        erase_used_ = false;
        return;
    }

    if (!pressed) return;

    if (view_ == ViewMode::UsbSdAccess) {
        if ((btn == Button::B3 || btn == Button::Stop || btn == Button::B1) &&
            (usb_sd_status_ == UsbSdStatus::Active || usb_sd_status_ == UsbSdStatus::Error)) {
            if (usb_sd_status_ == UsbSdStatus::Error) {
                finish_usb_sd_exit(false, "USB SD Access closed");
            } else {
                usb_sd_status_ = UsbSdStatus::Reconnecting;
                str_copy(usb_sd_msg_, sizeof(usb_sd_msg_), "Reconnecting SD card & reloading...");
                usb_sd_exit_req_ = true;
            }
        }
        return;
    }

    if (btn == Button::Power) {
        if (view_ == ViewMode::PowerMenu) {
            power_confirm_target_ = -1;
            view_ = power_return_view_;
            if (view_ == ViewMode::Lesson) sync_knob_targets();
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
            sync_knob_targets();
            dsp_.trigger_click(true, 0.24f);
        }
        return;
    }

    if (view_ == ViewMode::PowerMenu) {
        if (btn == Button::B1) {
            power_confirm_target_ = -1;
            view_ = power_return_view_;
            if (view_ == ViewMode::Lesson) sync_knob_targets();
        } else if (btn == Button::B2) {
            if (power_cursor_ != 5) power_confirm_target_ = -1; // Fixes P0 #4 B2 PowerOff confirm bypass!
            power_cursor_ = 5;
            execute_power_selection();
        } else if (btn == Button::B3 || btn == Button::WheelPush) {
            execute_power_selection();
        } else if (btn == Button::Minus) {
            on_encoder(-1);
        } else if (btn == Button::Plus) {
            on_encoder(1);
        }
        return;
    }

    if (view_ == ViewMode::Settings) {
        if (btn == Button::Stop) { set_playing(false); dsp_.stop_all_voices(); dsp_.stop_demo(); return; }
        if (credits_view_) {
            if (btn == Button::B1 || btn == Button::B3) credits_view_ = false;
            else if (btn == Button::Minus) on_encoder(-1);
            else if (btn == Button::Plus) on_encoder(1);
            return;
        }
        if (btn == Button::B1) {
            toast_timer_ = 0.0f;
            view_ = settings_return_view_;
            if (view_ == ViewMode::Lesson) sync_knob_targets();
        } else if (btn == Button::B2) {
            open_view(ViewMode::Topics);
        } else if (btn == Button::B3 || btn == Button::WheelPush) {
            activate_settings_row(1);
        } else if (btn == Button::Minus) {
            on_encoder(-1);
        } else if (btn == Button::Plus) {
            on_encoder(1);
        }
        return;
    }

    if (view_ == ViewMode::Topics) {
        if (btn == Button::Stop) { set_playing(false); dsp_.stop_all_voices(); dsp_.stop_demo(); return; }
        if (btn == Button::Play) {
            set_playing(!playing_, false);
            if (!playing_) { dsp_.stop_all_voices(); dsp_.stop_demo(); }
            return;
        }
        if (btn == Button::B1) { toast_timer_ = 0.0f; view_ = ViewMode::Lesson; sync_knob_targets(); }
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
        if (btn == Button::Stop) { set_playing(false); dsp_.stop_all_voices(); dsp_.stop_demo(); return; }
        if (btn == Button::Play) {
            set_playing(!playing_, false);
            if (!playing_) { dsp_.stop_all_voices(); dsp_.stop_demo(); }
            return;
        }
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
            sync_knob_targets();
        } else if (btn == Button::Minus) {
            on_encoder(-1); // Fixes P2 #18 WhyCard -/+ scroll!
        } else if (btn == Button::Plus) {
            on_encoder(1);
        }
        return;
    }

    if (view_ == ViewMode::GrooveCheck) {
        if (btn == Button::B1 || btn == Button::B3) { view_ = ViewMode::Lesson; sync_knob_targets(); }
        else if (btn == Button::B2 || btn == Button::Play) {
            set_playing(!playing_, false);
            if (!playing_) dsp_.stop_all_voices();
        } else if (btn == Button::Stop) {
            set_playing(false);
            dsp_.stop_all_voices();
        }
        return;
    }

    // ViewMode::Lesson
    const LessonSpec& l = active_lesson();
    if (shift_held_ && (btn == Button::Minus || btn == Button::Plus) &&
        (l.widget == WidgetKind::Playground ||
         (l.widget == WidgetKind::PadLab && l.pad_lab_sub == PadLabSub::LiveRecBridge))) {
        if (btn == Button::Minus) undo_last();
        else redo_last();
        return;
    }

    if (btn == Button::B1) {
        if (l.widget == WidgetKind::Playground && console_mode_ != ConsoleMode::Seq) {
            set_console_mode(ConsoleMode::Seq);
        } else {
            open_view(ViewMode::Topics);
        }
        return;
    }

    // CompareQuiz owns B3 ("Lock In") until all rounds pass!
    if (btn == Button::B3 && l.widget != WidgetKind::Playground && l.widget != WidgetKind::CompareQuiz) {
        advance_lesson();
        return;
    }

    if (btn == Button::WheelPush &&
        !(l.widget == WidgetKind::Playground &&
          (console_mode_ == ConsoleMode::Sample ||
           console_mode_ == ConsoleMode::SampleSelect ||
           console_mode_ == ConsoleMode::Song))) {
        open_view(ViewMode::WhyCard);
        return;
    }

    if (!is_button_enabled(btn)) {
        if (l.widget == WidgetKind::Playground) {
            show_toast("Use SEQ / SAMPLE / MUTE / FX / 16LVL / CHOP", 1.3f);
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
        if (view_ == ViewMode::Lesson && active_lesson().widget == WidgetKind::Playground) {
            pads_[selected_pad_].level = clampf(norm * 1.15f, 0.05f, 1.15f);
            if (console_mode_ == ConsoleMode::Sample && sample_page_ == 1) {
                knob_pickups_[2].param_val = get_param_norm(KnobParam::PadLevel);
            }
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
        power_confirm_target_ = -1;
        power_cursor_ = (power_cursor_ + dir + kPowerOptCount) % kPowerOptCount;
        dsp_.trigger_click(false, 0.20f);
    } else if (view_ == ViewMode::Settings) {
        if (credits_view_) {
            int max_s = (course_.credit_count > 4) ? (course_.credit_count - 4) : 0;
            credits_scroll_ = clampi(credits_scroll_ + dir, 0, max_s);
        } else {
            settings_reset_confirm_ = false;
            settings_cursor_ = (settings_cursor_ + dir + kSettingsRowCount) % kSettingsRowCount;
        }
        dsp_.trigger_click(false, 0.20f);
    } else if (view_ == ViewMode::Topics) {
        topics_cursor_ = (topics_cursor_ + dir + course_.lesson_count) % course_.lesson_count;
        dsp_.trigger_click(false, 0.20f);
    } else if (view_ == ViewMode::WhyCard) {
        int max_sc = why_max_scroll();
        why_scroll_ = clampi(why_scroll_ + dir, 0, max_sc); // Fixes P2 #18 dead scroll clicks!
        dsp_.trigger_click(false, 0.16f);
    } else if (view_ == ViewMode::Lesson && active_widget_) {
        WidgetContext ctx{*this, active_lesson(), wstate_};
        active_widget_->on_encoder(ctx, delta);
    }
}

void Studio::trigger_step_slot(DspEngine& target_dsp, int step, int slot, float vf, bool bass_follow) const {
    if (bass_follow && slot == 4 && samples_.is_loaded(17)) {
        // Harmonically lock Bass to the Dm9 -> G13 -> Cmaj9 -> A7alt progression!
        static const float kRootSemi[4] = {0.0f, -7.0f, -2.0f, -5.0f};
        int seg = (step / 8) & 3;
        target_dsp.trigger_raw(17, vf, 0.90f, 0.0f, 3, 1, semitones_to_rate(kRootSemi[seg]), 0, 0);
        return;
    }
    target_dsp.trigger_pad(slot, pads_[slot], vf, 0.96f);
}

void Studio::trigger_step_audio(int step) {
    const SequenceData& seq = seqs_[active_seq_];
    const LessonSpec& l = active_lesson();
    const bool use_mutes = (l.widget == WidgetKind::Playground || l.widget == WidgetKind::ArrangeSlots);
    for (int tr = 0; tr < kNumTracks; ++tr) {
        if (use_mutes && track_muted_[tr]) continue;
        const StepCell& cell = seq.tracks[tr][step];
        if (cell.pad_mask == 0) continue;
        float vf = clampf(static_cast<float>(cell.vel ? cell.vel : 104) / 127.0f, 0.05f, 1.0f);
        for (int s = 0; s < kNumPads; ++s) {
            if (cell.pad_mask & (1u << s)) {
                trigger_step_slot(dsp_, step, s, vf, l.bass_follow_chords);
            }
        }
    }
}

void Studio::trigger_bed_window(DspEngine& target_dsp, float prev_beat, float cur_beat) const {
    const bool in_pg = (active_lesson().widget == WidgetKind::Playground);
    if ((in_pg && bed_muted_) || !active_lesson().enable_chord_bed) return;
    float bed_lvl = clampf(pads_[16].level, 0.0f, 1.0f);
    if (bed_lvl <= 0.02f) return;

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
    dt = clampf(dt, 0.0005f, 0.10f); // Smooth tolerance against SPI/SD bursts (P1 #15)
    time_sec_ += dt;

    if (view_ == ViewMode::BootSplash) {
        boot_timer_ += dt;
        if (boot_timer_ >= 1.65f) finish_boot_splash();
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

    // Real-time BPM-synced NOTE REPEAT with Poly-Aftertouch velocity swells!
    if (note_repeat_on_ && held_pads_mask_ != 0 && view_ == ViewMode::Lesson) {
        static const float kDivMult[3] = {2.0f, 4.0f, 8.0f}; // 1/8, 1/16, 1/32
        float rate_hz = (bpm_ / 60.0f) * kDivMult[clampi(note_repeat_div_, 0, 2)];
        nr_phase_ += dt * rate_hz;
        if (nr_phase_ >= 1.0f) {
            nr_phase_ -= floorf(nr_phase_);
            const LessonSpec& cur_l = active_lesson();
            for (int p = 0; p < kNumPads; ++p) {
                if ((held_pads_mask_ & (1u << p)) == 0) continue;
                uint8_t v = held_pad_vel_[p] ? held_pad_vel_[p] : 96;
                if (cur_l.widget == WidgetKind::Playground) {
                    if (console_mode_ == ConsoleMode::Seq ||
                        console_mode_ == ConsoleMode::KnobFx ||
                        console_mode_ == ConsoleMode::Sample) {
                        trigger_kit_pad(p, v, true);
                    }
                } else if (cur_l.widget == WidgetKind::PadLab &&
                           cur_l.pad_lab_sub == PadLabSub::DynamicsRolls && p < 4) {
                    trigger_slot_direct(cur_l.lab_pads[p], v, p);
                    wstate_.dyn_used_repeat = true;
                    wstate_.last_vel_hit = v;
                }
            }
        }
    } else {
        nr_phase_ = 0.0f;
    }

    if (!playing_) return;

    const LessonSpec& l = active_lesson();
    if (l.enable_synth_loop || l.widget == WidgetKind::CompareQuiz) {
        song_beat_ += dt * (bpm_ / 60.0f);
        if (song_beat_ >= 8.0f) song_beat_ -= 8.0f;
        return;
    }

    const int prev_seq_idx = active_seq_;
    const int prev_sc = (l.widget == WidgetKind::StepGrid) ? 16 : clampi(seqs_[prev_seq_idx].step_count, 16, kSeqMaxSteps);
    const float prev_loop_beats = static_cast<float>(prev_sc) * 0.25f;
    const float bps = bpm_ / 60.0f;

    float prev_beat_raw = song_beat_;
    float next_beat_raw = prev_beat_raw + dt * bps;

    // Detect crossing out of count-in (< 0 -> >= 0) cleanly!
    bool crossed_from_count_in = (prev_beat_raw < 0.0f && next_beat_raw >= 0.0f);
    bool wrapped = (next_beat_raw >= prev_loop_beats);
    song_beat_ = wrapped ? (next_beat_raw - prev_loop_beats) : next_beat_raw;

    // Song Mode auto-chain: advance cleanly to the next Sequence in song_chain_ on loop wrap!
    bool song_switched = false;
    if (wrapped && song_mode_active_ && l.widget == WidgetKind::Playground && song_len_ > 0) {
        song_play_idx_ = (song_play_idx_ + 1) % song_len_;
        active_seq_ = song_chain_[song_play_idx_] & 3u;
        song_switched = true;
    }

    const SequenceData& seq = seqs_[active_seq_];
    const int sc = (l.widget == WidgetKind::StepGrid) ? 16 : clampi(seq.step_count, 16, kSeqMaxSteps);
    const float loop_beats = static_cast<float>(sc) * 0.25f;
    if (song_beat_ >= loop_beats) song_beat_ = fmodf(song_beat_, loop_beats);

    // Metronome click during count-in or live recording / Playground
    int cur_int_beat = static_cast<int>(floorf(song_beat_));
    if (wrapped) last_click_beat_ = -1;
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

    if (l.enable_chord_bed) {
        if (wrapped) {
            float pm = prev_beat_raw; while (pm >= 8.0f) pm -= 8.0f;
            trigger_bed_window(dsp_, pm, 7.9995f);
            trigger_bed_window(dsp_, -0.001f, song_beat_);
        } else {
            int prev_2bar = (prev_beat_raw >= 0.0f) ? static_cast<int>(floorf(prev_beat_raw / 8.0f)) : -1;
            int cur_2bar = static_cast<int>(floorf(song_beat_ / 8.0f));
            float cm = song_beat_ - static_cast<float>(cur_2bar) * 8.0f;
            if (cur_2bar != prev_2bar) {
                if (prev_2bar >= 0) trigger_bed_window(dsp_, prev_beat_raw - prev_2bar * 8.0f, 7.9995f);
                trigger_bed_window(dsp_, -0.001f, cm);
            } else {
                float pm = (prev_beat_raw >= 0.0f) ? (prev_beat_raw - cur_2bar * 8.0f) : prev_beat_raw;
                trigger_bed_window(dsp_, pm, cm);
            }
        }
    }

    // Continuous shifted-beat interval evaluation (handles Song Mode sequence transitions cleanly!)
    const float swing_frac = clampf(swing_pct_, 50.0f, 68.0f) * 0.01f;
    const float shift_beats = (static_cast<float>(micro_shift_ms_) * 0.001f) * bps;
    const bool use_mutes = (l.widget == WidgetKind::Playground || l.widget == WidgetKind::ArrangeSlots);

    auto wrap_beat_len = [](float b, float lb) {
        while (b < 0.0f) b += lb;
        while (b >= lb) b -= lb;
        return b;
    };

    if (song_switched) {
        // Fire any final tail notes strictly before wrap on outgoing sequence, then start incoming at [0..song_beat_]
        float old_lo = prev_beat_raw - shift_beats;
        if (old_lo >= 0.0f && old_lo < prev_loop_beats) {
            const SequenceData& pseq = seqs_[prev_seq_idx];
            for (int s = 0; s < prev_sc; ++s) {
                float base_b = static_cast<float>(s / 2) * 0.5f + ((s & 1) ? swing_frac * 0.5f : 0.0f);
                for (int tr = 0; tr < kNumTracks; ++tr) {
                    if (use_mutes && track_muted_[tr]) continue;
                    const StepCell& cell = pseq.tracks[tr][s];
                    if (cell.pad_mask == 0) continue;
                    float nb = base_b + (static_cast<float>(cell.micro_ms) * 0.001f) * bps;
                    if (nb > old_lo && nb < prev_loop_beats) {
                        float vf = clampf(static_cast<float>(cell.vel ? cell.vel : 104) / 127.0f, 0.05f, 1.0f);
                        for (int pad_s = 0; pad_s < kNumPads; ++pad_s) {
                            if (cell.pad_mask & (1u << pad_s)) trigger_step_slot(dsp_, s, pad_s, vf, l.bass_follow_chords);
                        }
                    }
                }
            }
        }
    }

    float win_start_unwrapped = (crossed_from_count_in || seq_just_started_ || song_switched) ? 0.0f : prev_beat_raw;
    float win_end_unwrapped = song_switched ? song_beat_ : next_beat_raw;
    bool inclusive_start = (crossed_from_count_in || seq_just_started_ || song_switched);
    seq_just_started_ = false;

    float ev_lo = wrap_beat_len(win_start_unwrapped - shift_beats, loop_beats);
    float ev_hi = wrap_beat_len(win_end_unwrapped - shift_beats, loop_beats);
    float ev_span = win_end_unwrapped - win_start_unwrapped;
    bool span_wraps = (ev_hi < ev_lo) && (ev_span > 0.0f);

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

    for (int s = 0; s < sc; ++s) {
        float base_b = static_cast<float>(s / 2) * 0.5f + ((s & 1) ? swing_frac * 0.5f : 0.0f);
        for (int tr = 0; tr < kNumTracks; ++tr) {
            if (use_mutes && track_muted_[tr]) continue;
            const StepCell& cell = seq.tracks[tr][s];
            if (cell.pad_mask == 0) continue;
            float nb = wrap_beat_len(base_b + (static_cast<float>(cell.micro_ms) * 0.001f) * bps, loop_beats);
            bool hit = false;
            if (span_wraps) {
                hit = inclusive_start ? (nb >= ev_lo || nb <= ev_hi) : (nb > ev_lo || nb <= ev_hi);
            } else {
                hit = inclusive_start ? (nb >= ev_lo && nb <= ev_hi) : (nb > ev_lo && nb <= ev_hi);
            }
            if (hit) {
                float vf = clampf(static_cast<float>(cell.vel ? cell.vel : 104) / 127.0f, 0.05f, 1.0f);
                for (int pad_s = 0; pad_s < kNumPads; ++pad_s) {
                    if (cell.pad_mask & (1u << pad_s)) {
                        trigger_step_slot(dsp_, s, pad_s, vf, l.bass_follow_chords);
                    }
                }
            }
        }
    }
}

void Studio::get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3);
    if (view_ == ViewMode::PowerMenu) return;

    if (view_ == ViewMode::UsbSdAccess) {
        float b = 0.55f + 0.45f * sinf(time_sec_ * 3.0f);
        for (int p = 0; p < kNumPads; ++p) {
            if (usb_sd_status_ == UsbSdStatus::Error) {
                out_rgb[p][0] = static_cast<uint8_t>(110 * b); out_rgb[p][1] = 16; out_rgb[p][2] = 16;
            } else if (usb_sd_status_ == UsbSdStatus::Active) {
                out_rgb[p][0] = 12; out_rgb[p][1] = static_cast<uint8_t>(86 * b); out_rgb[p][2] = static_cast<uint8_t>(118 * b);
            } else {
                out_rgb[p][0] = static_cast<uint8_t>(100 * b); out_rgb[p][1] = static_cast<uint8_t>(68 * b); out_rgb[p][2] = 12;
            }
        }
        return;
    }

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
    if (was_booting) view_ = ViewMode::BootSplash;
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
    if (in_playground_ctx_) {
        return save_project_file(path, bpm_, swing_pct_, static_cast<uint8_t>(quant_strength_), seqs_, pads_);
    }
    if (has_pg_project_) {
        return save_project_file(path, pg_bpm_, pg_swing_, static_cast<uint8_t>(pg_quant_), pg_seqs_, pg_pads_);
    }
    return true; // Never clobber an existing Playground autosave when exiting from Unit 1-5 lessons!
}

bool Studio::load_active_project(const char* path) {
    uint8_t q = 1;
    if (!load_project_file(path, pg_bpm_, pg_swing_, q, pg_seqs_, pg_pads_)) return false;
    pg_quant_ = static_cast<QuantizeStrength>(clampi(q, 0, 2));
    has_pg_project_ = true;
    undo_len_ = 0;
    redo_len_ = 0;
    if (in_playground_ctx_) {
        restore_playground_state();
        sync_knob_targets();
    }
    return true;
}

bool Studio::export_mix_wav(const char* path, int only_track) const {
    const SequenceData& seq = in_playground_ctx_ ? seqs_[active_seq_]
                            : (has_pg_project_ ? pg_seqs_[0] : seqs_[active_seq_]);
    const float use_bpm = in_playground_ctx_ ? bpm_ : (has_pg_project_ ? pg_bpm_ : bpm_);
    const float use_sw = in_playground_ctx_ ? swing_pct_ : (has_pg_project_ ? pg_swing_ : swing_pct_);
    const int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
    const float loop_beats = static_cast<float>(sc) * 0.25f;
    const float dur_sec = (loop_beats / use_bpm) * 60.0f + 0.80f;
    const uint32_t total_frames = static_cast<uint32_t>(dur_sec * kSampleRate);

    // Heap-allocate DspEngine (~565 KB) so embedded ARM stacks never overflow (fixes P1 #13!)
    std::unique_ptr<DspEngine> off(new DspEngine());
    off->init(&samples_);
    off->set_master_volume(0.92f);
    if (in_playground_ctx_) {
        off->set_master_fx(master_lpf_, master_reso_, master_hpf_, master_rev_, master_dly_, use_bpm);
    } else {
        off->set_master_fx(1.0f, 0.14f, 0.0f, 0.12f, 0.0f, use_bpm);
    }
    off->skip_startup_fade();

    std::vector<float> out_l(total_frames, 0.0f);
    std::vector<float> out_r(total_frames, 0.0f);

    const float bps = use_bpm / 60.0f;
    const float swing_frac = clampf(use_sw, 50.0f, 68.0f) * 0.01f;
    auto wrap_b = [&](float b) {
        while (b < 0.0f) b += loop_beats;
        while (b >= loop_beats) b -= loop_beats;
        return b;
    };

    constexpr uint32_t kBlk = 64;
    float prev_b = 0.0f;
    bool first_blk = true;
    for (uint32_t f = 0; f < total_frames; f += kBlk) {
        uint32_t n = (f + kBlk <= total_frames) ? kBlk : (total_frames - f);
        float cur_b = (static_cast<float>(f + n) / static_cast<float>(kSampleRate)) * bps;
        if (prev_b < loop_beats) {
            float hi_b = (cur_b > loop_beats) ? loop_beats : cur_b;
            for (int s = 0; s < sc; ++s) {
                float base_b = static_cast<float>(s / 2) * 0.5f + ((s & 1) ? swing_frac * 0.5f : 0.0f);
                for (int tr = 0; tr < kNumTracks; ++tr) {
                    if (only_track >= 0 && tr != only_track) continue;
                    if (only_track < 0 && in_playground_ctx_ && track_muted_[tr]) continue;
                    const StepCell& cell = seq.tracks[tr][s];
                    if (!cell.pad_mask) continue;
                    float nb = wrap_b(base_b + (static_cast<float>(cell.micro_ms) * 0.001f) * bps);
                    bool hit = first_blk ? (nb >= 0.0f && nb <= hi_b) : (nb > prev_b && nb <= hi_b);
                    if (hit) {
                        float vf = clampf(static_cast<float>(cell.vel ? cell.vel : 104) / 127.0f, 0.05f, 1.0f);
                        for (int ps = 0; ps < kNumPads; ++ps) {
                            if (cell.pad_mask & (1u << ps)) {
                                const PadParams& pp = (in_playground_ctx_ || !has_pg_project_) ? pads_[ps] : pg_pads_[ps];
                                off->trigger_pad(ps, pp, vf, 0.96f);
                            }
                        }
                    }
                }
            }
            first_blk = false;
            prev_b = cur_b;
        }
        off->render_f32(out_l.data() + f, out_r.data() + f, static_cast<int>(n));
    }
    return write_wav_file_stereo(path, out_l.data(), out_r.data(), total_frames);
}

bool Studio::export_stems_and_xpm(const char* out_dir) const {
    if (!out_dir || !out_dir[0]) return false;
    char p[512];
    snprintf(p, sizeof(p), "%s/mpc_method_mix.wav", out_dir);
    bool ok = export_mix_wav(p, -1);

    static const char* kStemNames[4] = {"stem_drums.wav", "stem_chords.wav", "stem_bass.wav", "stem_perc.wav"};
    for (int tr = 0; tr < kNumTracks; ++tr) {
        snprintf(p, sizeof(p), "%s/%s", out_dir, kStemNames[tr]);
        ok = export_mix_wav(p, tr) && ok;
    }

    // Export self-contained kit WAVs alongside MPC-Method-Kit.xpm (preserves custom SD WAVs & 1.4 Flattened FX!)
    const PadParams* src_pads = (in_playground_ctx_ || !has_pg_project_) ? pads_ : pg_pads_;
    PadParams xpm_pads[kNumPads];
    for (int i = 0; i < kNumPads; ++i) {
        xpm_pads[i] = src_pads[i];
        char safe[20] = {};
        size_t w = 0;
        for (size_t j = 0; src_pads[i].name[j] && w + 1 < sizeof(safe); ++j) {
            char ch = src_pads[i].name[j];
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) {
                safe[w++] = ch;
            } else if (ch == ' ' || ch == '-' || ch == '_') {
                safe[w++] = '_';
            }
        }
        if (!safe[0]) str_copy(safe, sizeof(safe), "pad");
        char fname[40];
        snprintf(fname, sizeof(fname), "pad%02d_%s.wav", i + 1, safe);
        str_copy(xpm_pads[i].sample_path, sizeof(xpm_pads[i].sample_path), fname);
        if (samples_.is_loaded(i)) {
            const SampleBuffer& sb = samples_.slot(i);
            std::vector<float> fl(sb.frames), fr(sb.frames);
            for (uint32_t f = 0; f < sb.frames; ++f) {
                if (sb.channels == 2) {
                    fl[f] = static_cast<float>(sb.pcm[f * 2u + 0u]) * (1.0f / 32768.0f);
                    fr[f] = static_cast<float>(sb.pcm[f * 2u + 1u]) * (1.0f / 32768.0f);
                } else {
                    float v = static_cast<float>(sb.pcm[f]) * (1.0f / 32768.0f);
                    fl[f] = v; fr[f] = v;
                }
            }
            snprintf(p, sizeof(p), "%s/%s", out_dir, fname);
            ok = write_wav_file_stereo(p, fl.data(), fr.data(), sb.frames) && ok;
        }
    }

    snprintf(p, sizeof(p), "%s/MPC-Method-Kit.xpm", out_dir);
    ok = write_xpm_program_file(p, "MPC-Method-Kit", xpm_pads) && ok;
    return ok;
}

} // namespace mm
