// SPDX-License-Identifier: MIT
#include "dsp.h"
#include "math_util.h"

#include <thread>

namespace mm {

namespace {

inline float norm_to_lpf_hz(float norm) {
    // Musical log sweep: 80 Hz .. 19.6 kHz
    return 80.0f * powf(245.0f, clampf(norm, 0.0f, 1.0f));
}

inline float norm_to_hpf_hz(float norm) {
    // Musical log sweep: 20 Hz .. 2.4 kHz
    return 20.0f * powf(120.0f, clampf(norm, 0.0f, 1.0f));
}

inline void compute_svf_coeffs(float hz, float reso_0_1,
                               float& a1, float& a2, float& a3, float& k) {
    float fc = clampf(hz, 25.0f, 19800.0f);
    float g = tanf(kPi * fc / static_cast<float>(kSampleRate));
    k = clampf(1.85f - reso_0_1 * 1.55f, 0.22f, 2.0f);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

inline float sample_hermite_ch(const int16_t* pcm, uint8_t ch, uint8_t c,
                               uint32_t sf, uint32_t ef, uint32_t i1, float t) {
    if (t == 0.0f) {
        return static_cast<float>(pcm[static_cast<size_t>(i1) * ch + c]) * (1.0f / 32768.0f);
    }
    uint32_t i0 = (i1 > sf) ? (i1 - 1u) : i1;
    uint32_t i2 = (i1 + 1u < ef) ? (i1 + 1u) : i1;
    uint32_t i3 = (i2 + 1u < ef) ? (i2 + 1u) : i2;
    float y0 = static_cast<float>(pcm[static_cast<size_t>(i0) * ch + c]);
    float y1 = static_cast<float>(pcm[static_cast<size_t>(i1) * ch + c]);
    float y2 = static_cast<float>(pcm[static_cast<size_t>(i2) * ch + c]);
    float y3 = static_cast<float>(pcm[static_cast<size_t>(i3) * ch + c]);
    float c0 = y1;
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return (((c3 * t + c2) * t + c1) * t + c0) * (1.0f / 32768.0f);
}

inline float poly_blep(float t, float dt) {
    if (dt <= 0.0f) return 0.0f;
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

inline float eval_synth_wave(uint8_t wave, float p, float dt) {
    if (wave == 1) {
        float p2 = p + 0.5f;
        if (p2 >= 1.0f) p2 -= 1.0f;
        float sq = (p < 0.5f ? 1.0f : -1.0f) + poly_blep(p, dt) - poly_blep(p2, dt);
        return sq * 0.45f;
    }
    if (wave == 2) {
        return sinf(kTwoPi * p) * 0.72f;
    }
    // Warm band-limited Sawtooth
    return (2.0f * p - 1.0f - poly_blep(p, dt)) * 0.52f;
}

} // namespace

void DspEngine::init(const SampleStore* store) {
    store_ = store;
    reload_paused_.store(false, std::memory_order_release);
    in_render_.store(false, std::memory_order_release);
    cmd_head_.store(0, std::memory_order_relaxed);
    cmd_tail_.store(0, std::memory_order_relaxed);

    for (int i = 0; i < kMaxVoices; ++i) voices_[i] = Voice{};
    demo_ = DemoVoice{};
    click_ = ClickVoice{};

    master_vol_ = 0.85f;
    sm_vol_ = 0.0f;
    io_fade_ = 0.0f;
    fade_out_req_.store(false, std::memory_order_release);
    faded_out_.store(false, std::memory_order_release);
    steal_cursor_ = 0;
    tgt_lpf_ = 1.0f; sm_lpf_ = 1.0f;
    tgt_reso_ = 0.14f; sm_reso_ = 0.14f;
    tgt_hpf_ = 0.0f; sm_hpf_ = 0.0f;
    tgt_rev_ = 0.14f; sm_rev_ = 0.14f;
    tgt_dly_ = 0.0f; sm_dly_ = 0.0f;
    tgt_bpm_ = 90.0f;

    cached_lpf_ = -1.0f;
    cached_reso_ = -1.0f;
    m_ic1_l_ = m_ic2_l_ = m_ic1_r_ = m_ic2_r_ = 0.0f;
    m_hpf_xl_ = m_hpf_yl_ = m_hpf_xr_ = m_hpf_yr_ = 0.0f;

    memset(rev0_, 0, sizeof(rev0_));
    memset(rev1_, 0, sizeof(rev1_));
    memset(rev2_, 0, sizeof(rev2_));
    memset(rev3_, 0, sizeof(rev3_));
    rev_i0_ = rev_i1_ = rev_i2_ = rev_i3_ = 0;
    rev_lp0_ = rev_lp1_ = rev_lp2_ = rev_lp3_ = 0.0f;

    memset(dly_l_, 0, sizeof(dly_l_));
    memset(dly_r_, 0, sizeof(dly_r_));
    dly_wr_ = 0;
    sm_dly_samps_ = static_cast<float>(kSampleRate) * 0.5f;
    dly_lp_l_ = dly_lp_r_ = 0.0f;

    update_master_svf(1.0f, 0.14f);
    peak_meter_.store(0.0f, std::memory_order_relaxed);
    active_env_.store(0.0f, std::memory_order_relaxed);
    tele_lpf_.store(1.0f, std::memory_order_relaxed);
    tele_reso_.store(0.14f, std::memory_order_relaxed);
    tele_hpf_.store(0.0f, std::memory_order_relaxed);
    tele_rev_.store(0.14f, std::memory_order_relaxed);
    tele_dly_.store(0.0f, std::memory_order_relaxed);
}

void DspEngine::begin_reload() {
    reload_paused_.store(true, std::memory_order_seq_cst);
    while (in_render_.load(std::memory_order_seq_cst)) {
        std::this_thread::yield();
    }
    for (int i = 0; i < kMaxVoices; ++i) voices_[i].active = false;
    demo_.active = false;
}

void DspEngine::end_reload() {
    reload_paused_.store(false, std::memory_order_seq_cst);
}

void DspEngine::push_cmd(const AudioCmd& c) {
    uint32_t head = cmd_head_.load(std::memory_order_relaxed);
    uint32_t next = (head + 1u) & (kCmdCap - 1u);
    if (next == cmd_tail_.load(std::memory_order_acquire)) {
        // Reserve room for critical voice-stop commands by overwriting the last queued non-stop slot
        if (c.type == AudioCmdType::ReleaseVoice || c.type == AudioCmdType::StopAllVoices) {
            uint32_t prev = (head - 1u) & (kCmdCap - 1u);
            cmds_[prev] = c;
        }
        return;
    }
    cmds_[head] = c;
    cmd_head_.store(next, std::memory_order_release);
}

void DspEngine::drain_cmds() {
    uint32_t tail = cmd_tail_.load(std::memory_order_relaxed);
    uint32_t head = cmd_head_.load(std::memory_order_acquire);
    while (tail != head) {
        exec_cmd(cmds_[tail]);
        tail = (tail + 1u) & (kCmdCap - 1u);
    }
    cmd_tail_.store(tail, std::memory_order_release);
}

void DspEngine::trigger_pad(int slot, const PadParams& p, float vel_0_1, float extra_gain) {
    AudioCmd c = {};
    c.type = AudioCmdType::TriggerPad;
    c.slot = slot;
    c.bus = (p.mute_group == 3) ? 1u : ((p.mute_group == 2 || p.mute_group == 4 || p.track_idx == 1) ? 2u : 0u);
    c.mute_group = p.mute_group;
    c.start_frame = p.start_frame;
    c.end_frame = p.end_frame;
    c.vel = clampf(vel_0_1, 0.04f, 1.0f);
    c.level = clampf(p.level * extra_gain, 0.0f, 1.25f);
    c.pan = clampf(p.pan, -1.0f, 1.0f);
    c.rate = semitones_to_rate(p.tune_semi);
    c.attack_ms = p.attack_ms;
    c.decay_ms = p.decay_ms;
    c.lpf_norm = p.lpf_norm;
    c.hpf_norm = p.hpf_norm;
    push_cmd(c);
}

void DspEngine::trigger_raw(int slot, float vel_0_1, float level, float pan, int8_t mute_group,
                            uint8_t bus, float rate, uint32_t sf, uint32_t ef) {
    AudioCmd c = {};
    c.type = AudioCmdType::TriggerPad;
    c.slot = slot;
    c.note_tag = -1;
    c.bus = bus;
    c.mute_group = mute_group;
    c.start_frame = sf;
    c.end_frame = ef;
    c.vel = clampf(vel_0_1, 0.04f, 1.0f);
    c.level = clampf(level, 0.0f, 1.25f);
    c.pan = clampf(pan, -1.0f, 1.0f);
    c.rate = clampf(rate, 0.125f, 8.0f);
    c.attack_ms = 0.0f;
    c.decay_ms = 0.0f;
    c.lpf_norm = 1.0f;
    c.reso_norm = 0.12f;
    c.hpf_norm = 0.0f;
    push_cmd(c);
}

void DspEngine::trigger_synth(float freq_hz, SynthWave wave, float vel_0_1, float level,
                              float pan, int8_t mute_group, int note_tag,
                              float attack_ms, float decay_ms, float sustain_lvl, float release_ms,
                              float lpf_norm, float reso_norm, bool hold_sustain) {
    AudioCmd c = {};
    c.type = AudioCmdType::TriggerSynth;
    c.slot = -2;
    c.note_tag = note_tag;
    c.bus = 2u; // Stereo harmonic bus (feeds reverb/delay + master SVF)
    c.synth_wave = static_cast<uint8_t>(wave);
    c.mute_group = mute_group;
    c.vel = clampf(vel_0_1, 0.04f, 1.0f);
    c.level = clampf(level, 0.0f, 1.25f);
    c.pan = clampf(pan, -1.0f, 1.0f);
    c.rate = clampf(freq_hz, 28.0f, 4200.0f);
    c.attack_ms = clampf(attack_ms, 1.0f, 600.0f);
    c.decay_ms = clampf(decay_ms, 20.0f, 2500.0f);
    c.sustain_lvl = clampf(sustain_lvl, 0.0f, 1.0f);
    c.release_ms = clampf(release_ms, 15.0f, 1200.0f);
    c.lpf_norm = clampf(lpf_norm, 0.0f, 1.0f);
    c.reso_norm = clampf(reso_norm, 0.0f, 0.92f);
    c.hpf_norm = 0.0f;
    c.hold_sustain = hold_sustain;
    push_cmd(c);
}

void DspEngine::release_tag(int note_tag) {
    AudioCmd c = {};
    c.type = AudioCmdType::ReleaseVoice;
    c.note_tag = note_tag;
    push_cmd(c);
}

void DspEngine::clear_fx_buffers() {
    AudioCmd c = {};
    c.type = AudioCmdType::ClearFxBuffers;
    push_cmd(c);
}

void DspEngine::stop_all_voices() {
    AudioCmd c = {};
    c.type = AudioCmdType::StopAllVoices;
    push_cmd(c);
}

void DspEngine::trigger_click(bool accent, float gain) {
    AudioCmd c = {};
    c.type = AudioCmdType::TriggerClick;
    c.accent = accent;
    c.level = clampf(gain, 0.0f, 0.8f);
    push_cmd(c);
}

void DspEngine::play_demo(int slot, bool loop, float gain) {
    AudioCmd c = {};
    c.type = AudioCmdType::PlayDemo;
    c.slot = slot;
    c.loop = loop;
    c.level = clampf(gain, 0.0f, 1.0f);
    push_cmd(c);
}

void DspEngine::stop_demo() {
    AudioCmd c = {};
    c.type = AudioCmdType::StopDemo;
    push_cmd(c);
}

void DspEngine::set_master_volume(float vol_0_1) {
    AudioCmd c = {};
    c.type = AudioCmdType::SetMasterVol;
    c.level = clampf(vol_0_1, 0.0f, 1.0f);
    push_cmd(c);
}

void DspEngine::set_master_fx(float lpf_norm, float reso_norm, float hpf_norm,
                              float rev_send, float dly_send, float bpm) {
    AudioCmd c = {};
    c.type = AudioCmdType::SetMasterFx;
    c.lpf_norm = clampf(lpf_norm, 0.0f, 1.0f);
    c.attack_ms = clampf(reso_norm, 0.0f, 1.0f); // Reuse float field for reso
    c.hpf_norm = clampf(hpf_norm, 0.0f, 1.0f);
    c.level = clampf(rev_send, 0.0f, 1.0f);
    c.vel = clampf(dly_send, 0.0f, 1.0f);
    c.rate = clampf(bpm, 40.0f, 220.0f);
    push_cmd(c);
}

void DspEngine::exec_cmd(const AudioCmd& c) {
    switch (c.type) {
        case AudioCmdType::TriggerPad:
            exec_trigger(c);
            break;
        case AudioCmdType::TriggerSynth:
            exec_trigger_synth(c);
            break;
        case AudioCmdType::ReleaseVoice:
            for (int i = 0; i < kMaxVoices; ++i) {
                if (voices_[i].active && voices_[i].note_tag == c.note_tag) {
                    if (voices_[i].atk_frames > 0 && voices_[i].frames_played < voices_[i].atk_frames) {
                        voices_[i].env_val *= static_cast<float>(voices_[i].frames_played) * voices_[i].inv_atk;
                        voices_[i].atk_frames = 0;
                    }
                    voices_[i].released = true;
                }
            }
            break;
        case AudioCmdType::ClearFxBuffers:
            memset(rev0_, 0, sizeof(rev0_));
            memset(rev1_, 0, sizeof(rev1_));
            memset(rev2_, 0, sizeof(rev2_));
            memset(rev3_, 0, sizeof(rev3_));
            rev_lp0_ = rev_lp1_ = rev_lp2_ = rev_lp3_ = 0.0f;
            memset(dly_l_, 0, sizeof(dly_l_));
            memset(dly_r_, 0, sizeof(dly_r_));
            dly_lp_l_ = dly_lp_r_ = 0.0f;
            m_ic1_l_ = m_ic2_l_ = m_ic1_r_ = m_ic2_r_ = 0.0f;
            break;
        case AudioCmdType::StopAllVoices:
            for (int i = 0; i < kMaxVoices; ++i) {
                if (voices_[i].active && voices_[i].choke_rem == 0) {
                    voices_[i].choke_rem = 132; // Smooth 3 ms fade-out
                }
            }
            break;
        case AudioCmdType::TriggerClick:
            click_.active = true;
            click_.phase = 0.0f;
            click_.inc = (c.accent ? 1320.0f : 880.0f) * kTwoPi / static_cast<float>(kSampleRate);
            click_.env = 1.0f;
            click_.gain = c.level;
            break;
        case AudioCmdType::PlayDemo:
            if (store_ && store_->is_loaded(c.slot)) {
                demo_.active = true;
                demo_.slot = c.slot;
                demo_.loop = c.loop;
                demo_.pos_int = 0;
                demo_.gain = c.level;
                demo_.fade_out_rem = 0;
            }
            break;
        case AudioCmdType::StopDemo:
            if (demo_.active && demo_.fade_out_rem == 0) {
                demo_.fade_out_rem = 132;
            }
            break;
        case AudioCmdType::SetMasterVol:
            master_vol_ = c.level;
            break;
        case AudioCmdType::SetMasterFx:
            tgt_lpf_ = c.lpf_norm;
            tgt_reso_ = c.attack_ms;
            tgt_hpf_ = c.hpf_norm;
            tgt_rev_ = c.level;
            tgt_dly_ = c.vel;
            tgt_bpm_ = c.rate;
            break;
        default:
            break;
    }
}

void DspEngine::exec_trigger(const AudioCmd& c) {
    if (!store_ || !store_->is_loaded(c.slot)) return;
    const SampleBuffer& sb = store_->slot(c.slot);
    uint32_t sf = c.start_frame;
    uint32_t ef = (c.end_frame > 0 && c.end_frame <= sb.frames) ? c.end_frame : sb.frames;
    if (sf >= ef) return;

    // 3 ms zero-click Mute Group choke
    if (c.mute_group >= 0) {
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[i].active && voices_[i].mute_group == c.mute_group) {
                if (voices_[i].choke_rem == 0) voices_[i].choke_rem = 132;
                voices_[i].mute_group = -1;
            }
        }
    }

    // Choose inactive voice, else steal oldest non-bed voice with round-robin tie-breaker
    int chosen = -1;
    uint32_t oldest = 0;
    for (int step = 0; step < kMaxVoices; ++step) {
        int i = (steal_cursor_ + step) % kMaxVoices;
        if (!voices_[i].active) { chosen = i; break; }
        bool is_long_bed = (voices_[i].end_frame - voices_[i].start_frame) > static_cast<uint32_t>(kSampleRate * 2);
        uint32_t age = voices_[i].frames_played / (is_long_bed ? 8u : 1u);
        if (chosen < 0 || age > oldest) { oldest = age; chosen = i; }
    }
    if (chosen < 0) chosen = steal_cursor_;
    steal_cursor_ = (chosen + 1) % kMaxVoices;

    Voice& vc = voices_[chosen];
    vc = Voice{};
    vc.active = true;
    vc.slot = c.slot;
    vc.bus = c.bus;
    vc.mute_group = c.mute_group;
    vc.start_frame = sf;
    vc.end_frame = ef;
    vc.trim_fade_in = (sf > 0);
    vc.trim_fade_out = (ef < sb.frames);
    vc.pos_int = sf;
    vc.frames_played = 0;
    vc.pos_frac = 0.0f;
    vc.rate = c.rate;

    // Musical MPC velocity curve (preserves ghost-note subtlety while keeping full punches strong)
    float vn = c.vel;
    float vcurve = 0.08f + 0.92f * vn * (0.35f + 0.65f * vn);
    float angle = (c.pan + 1.0f) * 0.25f * kPi;
    float g = c.level * vcurve * 0.88f;
    vc.gain_l = g * cosf(angle);
    vc.gain_r = g * sinf(angle);

    vc.atk_frames = static_cast<uint32_t>(clampf(c.attack_ms, 0.0f, 120.0f) * 0.001f * kSampleRate);
    vc.inv_atk = (vc.atk_frames > 0) ? (1.0f / static_cast<float>(vc.atk_frames)) : 0.0f;
    if (c.decay_ms > 5.0f) {
        vc.decay_frames = static_cast<uint32_t>(clampf(c.decay_ms, 20.0f, 4000.0f) * 0.001f * kSampleRate);
        vc.decay_mul = powf(0.001f, 1.0f / static_cast<float>(vc.decay_frames));
    } else {
        vc.decay_frames = 0;
        vc.decay_mul = 1.0f;
    }
    vc.env_val = 1.0f;

    // Precompute per-voice LPF/HPF coefficients ONCE on trigger (zero per-sample tanf!)
    if (c.lpf_norm < 0.99f) {
        vc.use_lpf = true;
        compute_svf_coeffs(norm_to_lpf_hz(c.lpf_norm), 0.12f,
                           vc.lpf_a1, vc.lpf_a2, vc.lpf_a3, vc.lpf_k);
    }
    if (c.hpf_norm > 0.01f) {
        vc.use_hpf = true;
        float fc = norm_to_hpf_hz(c.hpf_norm);
        float rc = 1.0f / (kTwoPi * fc);
        float dt = 1.0f / static_cast<float>(kSampleRate);
        vc.hpf_a = rc / (rc + dt);
    }
}

void DspEngine::exec_trigger_synth(const AudioCmd& c) {
    if (c.mute_group >= 0) {
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[i].active && voices_[i].mute_group == c.mute_group) {
                if (voices_[i].choke_rem == 0) voices_[i].choke_rem = 132;
                voices_[i].mute_group = -1;
            }
        }
    }

    int chosen = -1;
    float best_score = -1.0f;
    for (int step = 0; step < kMaxVoices; ++step) {
        int i = (steal_cursor_ + step) % kMaxVoices;
        if (!voices_[i].active) { chosen = i; break; }
        float score = static_cast<float>(voices_[i].frames_played);
        if (voices_[i].released) score += 200000.0f;
        if (voices_[i].bus == 1) score *= 0.1f; // Protect bass/bed
        score += (1.0f - voices_[i].env_val) * 80000.0f;
        if (chosen < 0 || score > best_score) { best_score = score; chosen = i; }
    }
    if (chosen < 0) chosen = steal_cursor_;
    steal_cursor_ = (chosen + 1) % kMaxVoices;

    Voice& vc = voices_[chosen];
    vc = Voice{};
    vc.active = true;
    vc.is_synth = true;
    vc.synth_wave = c.synth_wave;
    vc.slot = -2;
    vc.note_tag = c.note_tag;
    vc.bus = c.bus;
    vc.mute_group = c.mute_group;
    vc.max_frames = static_cast<uint32_t>(kSampleRate * 4);

    // Subtle stereo chorus detune (+/- 4.5 cents) for rich analog warmth
    float base_inc = c.rate / static_cast<float>(kSampleRate);
    vc.phase_l = 0.0f;
    vc.phase_r = 0.25f;
    vc.phase_inc_l = base_inc * 0.9974f;
    vc.phase_inc_r = base_inc * 1.0026f;

    float vn = c.vel;
    float vcurve = 0.14f + 0.86f * vn;
    float angle = (c.pan + 1.0f) * 0.25f * kPi;
    float g = c.level * vcurve * 0.72f;
    vc.gain_l = g * cosf(angle);
    vc.gain_r = g * sinf(angle);

    vc.atk_frames = static_cast<uint32_t>(clampf(c.attack_ms, 1.0f, 600.0f) * 0.001f * kSampleRate);
    vc.inv_atk = (vc.atk_frames > 0) ? (1.0f / static_cast<float>(vc.atk_frames)) : 0.0f;
    vc.decay_frames = static_cast<uint32_t>(clampf(c.decay_ms, 20.0f, 2500.0f) * 0.001f * kSampleRate);
    vc.decay_mul = powf(0.001f, 1.0f / static_cast<float>(vc.decay_frames));
    uint32_t rel_frames = static_cast<uint32_t>(clampf(c.release_ms, 15.0f, 1200.0f) * 0.001f * kSampleRate);
    vc.rel_mul = powf(0.001f, 1.0f / static_cast<float>(rel_frames > 0 ? rel_frames : 1u));
    vc.sustain_lvl = c.sustain_lvl;
    vc.hold_sustain = c.hold_sustain;
    vc.released = false;
    vc.env_val = 1.0f;

    if (c.lpf_norm < 0.99f) {
        vc.use_lpf = true;
        compute_svf_coeffs(norm_to_lpf_hz(c.lpf_norm), c.reso_norm,
                           vc.lpf_a1, vc.lpf_a2, vc.lpf_a3, vc.lpf_k);
    }
}

void DspEngine::update_master_svf(float lpf_norm, float reso_norm) {
    if (fabsf_mm(lpf_norm - cached_lpf_) < 0.003f && fabsf_mm(reso_norm - cached_reso_) < 0.005f) {
        return;
    }
    cached_lpf_ = lpf_norm;
    cached_reso_ = reso_norm;
    // Smooth resonance taper near bypass so fully-open cutoff stays completely flat
    float eff_reso = reso_norm * clampf((0.99f - lpf_norm) * 10.0f, 0.0f, 1.0f);
    compute_svf_coeffs(norm_to_lpf_hz(lpf_norm), eff_reso, m_a1_, m_a2_, m_a3_, m_k_);
}

void DspEngine::render_f32(float* out_l, float* out_r, int frames) {
    if (!out_l || !out_r || frames <= 0) return;

    // Dekker seq_cst guard eliminates TOCTOU race with begin_reload()
    in_render_.store(true, std::memory_order_seq_cst);
    if (reload_paused_.load(std::memory_order_seq_cst) || !store_) {
        in_render_.store(false, std::memory_order_seq_cst);
        memset(out_l, 0, sizeof(float) * static_cast<size_t>(frames));
        memset(out_r, 0, sizeof(float) * static_cast<size_t>(frames));
        return;
    }

    drain_cmds();

    float block_peak = 0.0f;
    float block_env = 0.0f;
    // Target delay = dotted 8th note (0.75 beats)
    float tgt_dly_samps = clampf((60.0f / tgt_bpm_) * 0.75f * static_cast<float>(kSampleRate),
                                 4096.0f, static_cast<float>(kDlyMax - 4));

    // Process in 16-sample sub-blocks so master SVF tanf() runs at most once per 16 samples!
    int pos = 0;
    while (pos < frames) {
        int sub = frames - pos;
        if (sub > 16) sub = 16;

        // Smooth master parameters once per 16-sample sub-block (~0.36 ms)
        constexpr float kSubSmooth = 0.08f;
        sm_vol_ += (master_vol_ - sm_vol_) * kSubSmooth;
        sm_lpf_ += (tgt_lpf_ - sm_lpf_) * kSubSmooth;
        sm_reso_ += (tgt_reso_ - sm_reso_) * kSubSmooth;
        sm_hpf_ += (tgt_hpf_ - sm_hpf_) * kSubSmooth;
        sm_rev_ += (tgt_rev_ - sm_rev_) * kSubSmooth;
        sm_dly_ += (tgt_dly_ - sm_dly_) * kSubSmooth;
        sm_dly_samps_ += (tgt_dly_samps - sm_dly_samps_) * 0.02f;

        bool do_master_lpf = (sm_lpf_ < 0.992f);
        if (do_master_lpf) update_master_svf(sm_lpf_, sm_reso_);

        bool do_master_hpf = (sm_hpf_ > 0.01f);
        float m_hpf_a = 0.0f;
        if (do_master_hpf) {
            float fc = norm_to_hpf_hz(sm_hpf_);
            float rc = 1.0f / (kTwoPi * fc);
            float dt = 1.0f / static_cast<float>(kSampleRate);
            m_hpf_a = rc / (rc + dt);
        }

        bool rev_active = (sm_rev_ > 0.004f);
        bool dly_active = (sm_dly_ > 0.004f);

        for (int n = 0; n < sub; ++n) {
            float bus_l = 0.0f, bus_r = 0.0f;
            float send_rev = 0.0f;
            float send_dly_l = 0.0f, send_dly_r = 0.0f;

            for (int v = 0; v < kMaxVoices; ++v) {
                Voice& vc = voices_[v];
                if (!vc.active) continue;

                float sl = 0.0f, sr = 0.0f;
                if (vc.is_synth) {
                    sl = eval_synth_wave(vc.synth_wave, vc.phase_l, vc.phase_inc_l);
                    sr = eval_synth_wave(vc.synth_wave, vc.phase_r, vc.phase_inc_r);
                    vc.phase_l += vc.phase_inc_l;
                    if (vc.phase_l >= 1.0f) vc.phase_l -= 1.0f;
                    vc.phase_r += vc.phase_inc_r;
                    if (vc.phase_r >= 1.0f) vc.phase_r -= 1.0f;
                } else {
                    const SampleBuffer& sb = store_->slot(vc.slot);
                    if (!sb.loaded || vc.pos_int >= sb.frames || vc.pos_int >= vc.end_frame) {
                        vc.active = false;
                        continue;
                    }
                    if (sb.channels == 2) {
                        sl = sample_hermite_ch(sb.pcm.data(), 2, 0, vc.start_frame, vc.end_frame, vc.pos_int, vc.pos_frac);
                        sr = sample_hermite_ch(sb.pcm.data(), 2, 1, vc.start_frame, vc.end_frame, vc.pos_int, vc.pos_frac);
                    } else {
                        sl = sample_hermite_ch(sb.pcm.data(), 1, 0, vc.start_frame, vc.end_frame, vc.pos_int, vc.pos_frac);
                        sr = sl;
                    }
                }

                // Per-voice ADSR envelope + 3 ms choke fade
                float env = vc.env_val;
                if (vc.atk_frames > 0 && vc.frames_played < vc.atk_frames) {
                    env *= static_cast<float>(vc.frames_played) * vc.inv_atk;
                } else if (vc.hold_sustain) {
                    if (vc.released || (vc.max_frames > 0 && vc.frames_played >= vc.max_frames)) {
                        vc.env_val *= vc.rel_mul;
                        if (vc.env_val < 0.0005f) vc.active = false;
                    } else if (vc.decay_frames > 0) {
                        vc.env_val = vc.sustain_lvl + (vc.env_val - vc.sustain_lvl) * vc.decay_mul;
                    }
                    env = vc.env_val;
                } else if (vc.decay_frames > 0) {
                    vc.env_val *= vc.decay_mul;
                    if (vc.env_val < 0.0005f) vc.active = false;
                }
                if (vc.choke_rem > 0) {
                    env *= static_cast<float>(vc.choke_rem) * (1.0f / 132.0f);
                    if (--vc.choke_rem == 0) vc.active = false;
                }
                // Automatic 1.5ms anti-click taper on trimmed sample edges (start_frame / end_frame)
                if (!vc.is_synth) {
                    if (vc.trim_fade_in && vc.frames_played < 64u) {
                        env *= static_cast<float>(vc.frames_played) * (1.0f / 64.0f);
                    }
                    if (vc.trim_fade_out && vc.end_frame > vc.pos_int) {
                        uint32_t rem_s = vc.end_frame - vc.pos_int;
                        if (rem_s < 64u) env *= static_cast<float>(rem_s) * (1.0f / 64.0f);
                    }
                }
                if (vc.bus == 2 && env > block_env) block_env = env;
                sl *= env;
                sr *= env;

                // Optional per-voice LPF (zero tanf!)
                if (vc.use_lpf) {
                    float v3l = sl - vc.lpf_ic2_l;
                    float v1l = vc.lpf_a1 * vc.lpf_ic1_l + vc.lpf_a2 * v3l;
                    float v2l = vc.lpf_ic2_l + vc.lpf_a2 * vc.lpf_ic1_l + vc.lpf_a3 * v3l;
                    vc.lpf_ic1_l = flush_denorm(2.0f * v1l - vc.lpf_ic1_l);
                    vc.lpf_ic2_l = flush_denorm(2.0f * v2l - vc.lpf_ic2_l);
                    sl = v2l;

                    float v3r = sr - vc.lpf_ic2_r;
                    float v1r = vc.lpf_a1 * vc.lpf_ic1_r + vc.lpf_a2 * v3r;
                    float v2r = vc.lpf_ic2_r + vc.lpf_a2 * vc.lpf_ic1_r + vc.lpf_a3 * v3r;
                    vc.lpf_ic1_r = flush_denorm(2.0f * v1r - vc.lpf_ic1_r);
                    vc.lpf_ic2_r = flush_denorm(2.0f * v2r - vc.lpf_ic2_r);
                    sr = v2r;
                }

                // Optional per-voice HPF
                if (vc.use_hpf) {
                    float yl = flush_denorm(vc.hpf_a * (vc.hpf_yl + sl - vc.hpf_xl));
                    vc.hpf_xl = sl; vc.hpf_yl = yl; sl = yl;
                    float yr = flush_denorm(vc.hpf_a * (vc.hpf_yr + sr - vc.hpf_xr));
                    vc.hpf_xr = sr; vc.hpf_yr = yr; sr = yr;
                }

                float vl = sl * vc.gain_l;
                float vr = sr * vc.gain_r;
                bus_l += vl;
                bus_r += vr;

                // Subtle send routing (Bass bus 1 stays tight & dry!)
                if (vc.bus == 2) {
                    send_rev += (vl + vr) * 0.36f;
                    send_dly_l += vl * 0.45f;
                    send_dly_r += vr * 0.45f;
                } else if (vc.bus == 0) {
                    send_rev += (vl + vr) * 0.14f;
                    if (vc.slot == 1 || vc.slot == 5 || vc.slot == 7) {
                        send_dly_l += vl * 0.34f;
                        send_dly_r += vr * 0.34f;
                    }
                }

                // Advance playback cursor
                if (vc.active) {
                    vc.frames_played++;
                    if (vc.is_synth) {
                        if (!vc.hold_sustain && vc.max_frames > 0 && vc.frames_played >= vc.max_frames) {
                            vc.active = false;
                        }
                    } else {
                        float nf = vc.pos_frac + vc.rate;
                        uint32_t adv = static_cast<uint32_t>(nf);
                        vc.pos_int += adv;
                        vc.pos_frac = nf - static_cast<float>(adv);
                        if (vc.pos_int >= vc.end_frame) vc.active = false;
                    }
                }
            }

            // Master 4-tap Hadamard Plate Reverb (clears cleanly when inactive)
            if (rev_active) {
                float r0 = rev0_[rev_i0_];
                float r1 = rev1_[rev_i1_];
                float r2 = rev2_[rev_i2_];
                float r3 = rev3_[rev_i3_];
                rev_lp0_ = flush_denorm(rev_lp0_ + (r0 - rev_lp0_) * 0.42f);
                rev_lp1_ = flush_denorm(rev_lp1_ + (r1 - rev_lp1_) * 0.42f);
                rev_lp2_ = flush_denorm(rev_lp2_ + (r2 - rev_lp2_) * 0.42f);
                rev_lp3_ = flush_denorm(rev_lp3_ + (r3 - rev_lp3_) * 0.42f);
                float h0 = 0.5f * (rev_lp0_ + rev_lp1_ + rev_lp2_ + rev_lp3_);
                float h1 = 0.5f * (rev_lp0_ - rev_lp1_ + rev_lp2_ - rev_lp3_);
                float h2 = 0.5f * (rev_lp0_ + rev_lp1_ - rev_lp2_ - rev_lp3_);
                float h3 = 0.5f * (rev_lp0_ - rev_lp1_ - rev_lp2_ + rev_lp3_);
                constexpr float kFb = 0.72f;
                rev0_[rev_i0_] = send_rev + h0 * kFb;
                rev1_[rev_i1_] = send_rev + h1 * kFb;
                rev2_[rev_i2_] = send_rev + h2 * kFb;
                rev3_[rev_i3_] = send_rev + h3 * kFb;
                bus_l += (h0 + h2) * sm_rev_ * 0.32f;
                bus_r += (h1 - h3) * sm_rev_ * 0.32f;
            } else {
                rev0_[rev_i0_] = 0.0f;
                rev1_[rev_i1_] = 0.0f;
                rev2_[rev_i2_] = 0.0f;
                rev3_[rev_i3_] = 0.0f;
            }
            if (++rev_i0_ >= kRev0) rev_i0_ = 0;
            if (++rev_i1_ >= kRev1) rev_i1_ = 0;
            if (++rev_i2_ >= kRev2) rev_i2_ = 0;
            if (++rev_i3_ >= kRev3) rev_i3_ = 0;

            // Tempo-synced Ping-Pong Dub Delay
            if (dly_active) {
                float rpos = static_cast<float>(dly_wr_) - sm_dly_samps_;
                while (rpos < 0.0f) rpos += static_cast<float>(kDlyMax);
                int r0 = static_cast<int>(rpos) % kDlyMax;
                int r1 = (r0 + 1) % kDlyMax;
                float frac = rpos - floorf(rpos);
                float dl = dly_l_[r0] + (dly_l_[r1] - dly_l_[r0]) * frac;
                float dr = dly_r_[r0] + (dly_r_[r1] - dly_r_[r0]) * frac;
                dly_lp_l_ = flush_denorm(dly_lp_l_ + (dl - dly_lp_l_) * 0.38f);
                dly_lp_r_ = flush_denorm(dly_lp_r_ + (dr - dly_lp_r_) * 0.38f);
                dly_l_[dly_wr_] = send_dly_l + dly_lp_r_ * 0.44f;
                dly_r_[dly_wr_] = send_dly_r + dly_lp_l_ * 0.44f;
                bus_l += dly_lp_l_ * sm_dly_ * 0.45f;
                bus_r += dly_lp_r_ * sm_dly_ * 0.45f;
            } else {
                dly_l_[dly_wr_] = 0.0f;
                dly_r_[dly_wr_] = 0.0f;
            }
            if (++dly_wr_ >= kDlyMax) dly_wr_ = 0;

            // Master LPF (pure linear SVF with smooth bypass crossfade over [0.96, 1.00]!)
            if (do_master_lpf) {
                float v3l = bus_l - m_ic2_l_;
                float v1l = m_a1_ * m_ic1_l_ + m_a2_ * v3l;
                float v2l = m_ic2_l_ + m_a2_ * m_ic1_l_ + m_a3_ * v3l;
                m_ic1_l_ = flush_denorm(2.0f * v1l - m_ic1_l_);
                m_ic2_l_ = flush_denorm(2.0f * v2l - m_ic2_l_);

                float v3r = bus_r - m_ic2_r_;
                float v1r = m_a1_ * m_ic1_r_ + m_a2_ * v3r;
                float v2r = m_ic2_r_ + m_a2_ * m_ic1_r_ + m_a3_ * v3r;
                m_ic1_r_ = flush_denorm(2.0f * v1r - m_ic1_r_);
                m_ic2_r_ = flush_denorm(2.0f * v2r - m_ic2_r_);

                if (sm_lpf_ > 0.96f) {
                    float dry_mix = clampf((sm_lpf_ - 0.96f) / 0.032f, 0.0f, 1.0f);
                    bus_l = v2l + (bus_l - v2l) * dry_mix;
                    bus_r = v2r + (bus_r - v2r) * dry_mix;
                } else {
                    bus_l = v2l;
                    bus_r = v2r;
                }
            } else {
                m_ic1_l_ = flush_denorm(m_ic1_l_ * 0.92f); m_ic2_l_ = flush_denorm(m_ic2_l_ * 0.92f);
                m_ic1_r_ = flush_denorm(m_ic1_r_ * 0.92f); m_ic2_r_ = flush_denorm(m_ic2_r_ * 0.92f);
            }

            // Master HPF (smooth crossfade over [0.01, 0.04] to prevent step click!)
            if (do_master_hpf) {
                float yl = flush_denorm(m_hpf_a * (m_hpf_yl_ + bus_l - m_hpf_xl_));
                m_hpf_xl_ = bus_l; m_hpf_yl_ = yl;
                float yr = flush_denorm(m_hpf_a * (m_hpf_yr_ + bus_r - m_hpf_xr_));
                m_hpf_xr_ = bus_r; m_hpf_yr_ = yr;
                if (sm_hpf_ < 0.04f) {
                    float wet = clampf((sm_hpf_ - 0.01f) / 0.03f, 0.0f, 1.0f);
                    bus_l = bus_l + (yl - bus_l) * wet;
                    bus_r = bus_r + (yr - bus_r) * wet;
                } else {
                    bus_l = yl;
                    bus_r = yr;
                }
            } else {
                m_hpf_xl_ = bus_l; m_hpf_yl_ = flush_denorm(m_hpf_yl_ * 0.92f);
                m_hpf_xr_ = bus_r; m_hpf_yr_ = flush_denorm(m_hpf_yr_ * 0.92f);
            }

            // Studio metronome click (bypasses filter so you always hear the pulse)
            if (click_.active) {
                float cs = sinf(click_.phase) * click_.env * click_.gain;
                click_.phase += click_.inc;
                click_.env *= 0.9962f;
                if (click_.env < 0.001f) click_.active = false;
                bus_l += cs;
                bus_r += cs;
            }

            // Isolated Book View / Ear Quiz A/B preview channel (bypasses studio FX!)
            if (demo_.active) {
                const SampleBuffer& dsb = store_->slot(demo_.slot);
                if (!dsb.loaded || demo_.pos_int >= dsb.frames) {
                    demo_.active = false;
                } else {
                    float dl, dr;
                    if (dsb.channels == 2) {
                        dl = static_cast<float>(dsb.pcm[demo_.pos_int * 2u]) * (1.0f / 32768.0f);
                        dr = static_cast<float>(dsb.pcm[demo_.pos_int * 2u + 1u]) * (1.0f / 32768.0f);
                    } else {
                        dl = static_cast<float>(dsb.pcm[demo_.pos_int]) * (1.0f / 32768.0f);
                        dr = dl;
                    }
                    float dg = demo_.gain;
                    if (demo_.fade_out_rem > 0) {
                        dg *= static_cast<float>(demo_.fade_out_rem) * (1.0f / 132.0f);
                        if (--demo_.fade_out_rem == 0) demo_.active = false;
                    }
                    bus_l += dl * dg;
                    bus_r += dr * dg;
                    if (demo_.active) {
                        demo_.pos_int++;
                        if (demo_.pos_int >= dsb.frames) {
                            if (demo_.loop) demo_.pos_int = 0;
                            else demo_.active = false;
                        }
                    }
                }
            }

            // Smooth pop-free startup fade-in (50ms) and shutdown fade-out (25ms)
            bool fading_out = fade_out_req_.load(std::memory_order_relaxed);
            if (fading_out) {
                io_fade_ -= (1.0f / 1102.0f);
                if (io_fade_ <= 0.0f) {
                    io_fade_ = 0.0f;
                    faded_out_.store(true, std::memory_order_release);
                }
            } else if (io_fade_ < 1.0f) {
                io_fade_ += (1.0f / 2205.0f);
                if (io_fade_ > 1.0f) io_fade_ = 1.0f;
            }

            // Master volume + transparent 0.00% THD soft limiter
            float out_gain = sm_vol_ * io_fade_;
            float fl = soft_limit(bus_l * out_gain);
            float fr = soft_limit(bus_r * out_gain);
            out_l[pos + n] = fl;
            out_r[pos + n] = fr;
            float pk = fabsf_mm(fl) > fabsf_mm(fr) ? fabsf_mm(fl) : fabsf_mm(fr);
            if (pk > block_peak) block_peak = pk;
        }
        pos += sub;
    }

    float prev_pk = peak_meter_.load(std::memory_order_relaxed);
    float next_pk = (block_peak > prev_pk) ? block_peak : (prev_pk * 0.88f);
    peak_meter_.store(next_pk, std::memory_order_relaxed);
    active_env_.store(block_env, std::memory_order_relaxed);
    tele_lpf_.store(sm_lpf_, std::memory_order_relaxed);
    tele_reso_.store(sm_reso_, std::memory_order_relaxed);
    tele_hpf_.store(sm_hpf_, std::memory_order_relaxed);
    tele_rev_.store(sm_rev_, std::memory_order_relaxed);
    tele_dly_.store(sm_dly_, std::memory_order_relaxed);
    in_render_.store(false, std::memory_order_seq_cst);
}

void DspEngine::render_s32_interleaved(int32_t* out_lr, int frames) {
    if (!out_lr || frames <= 0) return;
    float tmp_l[512];
    float tmp_r[512];
    int done = 0;
    while (done < frames) {
        int chunk = frames - done;
        if (chunk > 512) chunk = 512;
        render_f32(tmp_l, tmp_r, chunk);
        for (int i = 0; i < chunk; ++i) {
            out_lr[(done + i) * 2 + 0] = static_cast<int32_t>(clampf(tmp_l[i], -1.0f, 1.0f) * 2147483000.0f);
            out_lr[(done + i) * 2 + 1] = static_cast<int32_t>(clampf(tmp_r[i], -1.0f, 1.0f) * 2147483000.0f);
        }
        done += chunk;
    }
}

} // namespace mm
