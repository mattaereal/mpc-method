// SPDX-License-Identifier: MIT
// Single reusable Stereo DspEngine (zero globals, lock-free command queue, 0.00% THD soft_limit).
// Identical DSP code runs for live ALSA playback AND offline Resample Pad / WAV export.
#pragma once

#include "sample_store.h"
#include <atomic>

namespace mm {

struct Voice {
    bool active = false;
    bool is_synth = false;
    uint8_t synth_wave = 0; // 0=Saw, 1=Square, 2=Sine
    int slot = -1;
    int note_tag = -1;
    uint8_t bus = 0; // 0=Drums, 1=Bass (dry mono-centered), 2=Chops/Chords/Synth (stereo + reverb/delay)
    int8_t mute_group = -1;
    uint32_t start_frame = 0;
    uint32_t end_frame = 0;
    uint32_t pos_int = 0;
    uint32_t frames_played = 0;
    uint32_t max_frames = 0;
    float pos_frac = 0.0f;
    float rate = 1.0f;
    float phase_l = 0.0f;
    float phase_r = 0.0f;
    float phase_inc_l = 0.0f;
    float phase_inc_r = 0.0f;
    float gain_l = 0.0f;
    float gain_r = 0.0f;

    // Attack/Decay/Sustain/Release + zero-click mute choke
    uint32_t atk_frames = 0;
    float inv_atk = 0.0f;
    uint32_t decay_frames = 0; // 0 = full sample tail
    float env_val = 1.0f;
    float decay_mul = 1.0f;
    float sustain_lvl = 0.0f;
    float rel_mul = 0.9985f;
    bool hold_sustain = false;
    bool released = false;
    bool trim_fade_in = false;
    bool trim_fade_out = false;
    uint16_t choke_rem = 0;

    // Cached per-voice LPF + HPF Cytomic SVF (zero per-sample tanf!)
    bool use_lpf = false;
    float lpf_g = 0.0f, lpf_k = 1.4f, lpf_a1 = 0.0f, lpf_a2 = 0.0f, lpf_a3 = 0.0f;
    float lpf_ic1_l = 0.0f, lpf_ic2_l = 0.0f, lpf_ic1_r = 0.0f, lpf_ic2_r = 0.0f;

    bool use_hpf = false;
    float hpf_a = 0.0f;
    float hpf_xl = 0.0f, hpf_yl = 0.0f, hpf_xr = 0.0f, hpf_yr = 0.0f;
};

struct DemoVoice {
    bool active = false;
    bool loop = false;
    int slot = -1;
    uint32_t pos_int = 0;
    float gain = 0.85f;
    uint16_t fade_out_rem = 0;
};

struct ClickVoice {
    bool active = false;
    float phase = 0.0f;
    float inc = 0.0f;
    float env = 0.0f;
    float gain = 0.0f;
};

enum class SynthWave : uint8_t {
    Saw = 0,
    Square = 1,
    Sine = 2,
};

enum class AudioCmdType : uint8_t {
    TriggerPad = 0,
    StopTrack = 1,
    StopAllVoices = 2,
    TriggerClick = 3,
    PlayDemo = 4,
    StopDemo = 5,
    SetMasterVol = 6,
    SetMasterFx = 7,
    TriggerSynth = 8,
    ReleaseVoice = 9,
    ClearFxBuffers = 10,
};

struct AudioCmd {
    AudioCmdType type;
    int slot;
    int note_tag;
    uint8_t bus;
    uint8_t synth_wave;
    int8_t mute_group;
    uint32_t start_frame;
    uint32_t end_frame;
    float vel;
    float level;
    float pan;
    float rate; // Playback rate for samples, Hz frequency for synth
    float attack_ms;
    float decay_ms;
    float sustain_lvl;
    float release_ms;
    float lpf_norm;
    float reso_norm;
    float hpf_norm;
    bool hold_sustain;
    bool loop;
    bool accent;
};

class DspEngine {
public:
    void init(const SampleStore* store);
    void set_store(const SampleStore* store) { store_ = store; }

    // Safe main-thread / reload pause guard so SampleStore edits never race the ALSA thread
    void begin_reload();
    void end_reload();

    // Thread-safe SPSC command API (call from UI/Engine thread)
    void trigger_pad(int slot, const PadParams& p, float vel_0_1, float extra_gain = 1.0f);
    void trigger_raw(int slot, float vel_0_1, float level, float pan, int8_t mute_group,
                     uint8_t bus, float rate = 1.0f, uint32_t sf = 0, uint32_t ef = 0);
    // Built-in stereo-detuned PolyBLEP synth voice for Ableton Learning-Synths lessons (zero RAM!)
    void trigger_synth(float freq_hz, SynthWave wave, float vel_0_1, float level,
                       float pan, int8_t mute_group, int note_tag,
                       float attack_ms, float decay_ms, float sustain_lvl, float release_ms,
                       float lpf_norm = 1.0f, float reso_norm = 0.14f, bool hold_sustain = false);
    void release_tag(int note_tag);
    void clear_fx_buffers();
    void stop_all_voices();
    void trigger_click(bool accent, float gain = 0.28f);

    // Isolated Book View / Ear Quiz A/B audio channel (never disturbs active beat!)
    void play_demo(int slot, bool loop = true, float gain = 0.86f);
    void stop_demo();

    void set_master_volume(float vol_0_1);
    void set_master_fx(float lpf_norm, float reso_norm, float hpf_norm, float rev_send, float dly_send, float bpm);
    void request_fade_out() { fade_out_req_.store(true, std::memory_order_release); }
    void reset_fade_in() {
        fade_out_req_.store(false, std::memory_order_release);
        faded_out_.store(false, std::memory_order_release);
        io_fade_ = 0.0f;
        sm_vol_ = 0.0f;
    }
    void skip_startup_fade() {
        fade_out_req_.store(false, std::memory_order_release);
        faded_out_.store(false, std::memory_order_release);
        io_fade_ = 1.0f;
        sm_vol_ = master_vol_;
    }
    bool is_faded_out() const { return faded_out_.load(std::memory_order_acquire); }

    // Audio render (call from ALSA thread OR offline renderer)
    void render_f32(float* out_l, float* out_r, int frames);
    void render_s32_interleaved(int32_t* out_lr, int frames);

    // Live output peak & DSP telemetry for VU / curve / envelope animation (lock-free)
    float peak_meter() const { return peak_meter_.load(std::memory_order_relaxed); }
    float active_env_level() const { return active_env_.load(std::memory_order_relaxed); }
    float master_lpf_norm() const { return tele_lpf_.load(std::memory_order_relaxed); }
    float master_reso_norm() const { return tele_reso_.load(std::memory_order_relaxed); }
    float master_hpf_norm() const { return tele_hpf_.load(std::memory_order_relaxed); }
    float master_rev_send() const { return tele_rev_.load(std::memory_order_relaxed); }
    float master_dly_send() const { return tele_dly_.load(std::memory_order_relaxed); }

private:
    static constexpr uint32_t kCmdCap = 512; // Power of 2
    void push_cmd(const AudioCmd& c);
    void drain_cmds();
    void exec_cmd(const AudioCmd& c);
    void exec_trigger(const AudioCmd& c);
    void exec_trigger_synth(const AudioCmd& c);
    void update_master_svf(float lpf_norm, float reso_norm);

    const SampleStore* store_ = nullptr;
    std::atomic<bool> reload_paused_{false};
    std::atomic<bool> in_render_{false};

    AudioCmd cmds_[kCmdCap];
    std::atomic<uint32_t> cmd_head_{0};
    std::atomic<uint32_t> cmd_tail_{0};

    Voice voices_[kMaxVoices];
    DemoVoice demo_;
    ClickVoice click_;

    float master_vol_ = 0.85f;
    float sm_vol_ = 0.0f;
    float io_fade_ = 0.0f;
    std::atomic<bool> fade_out_req_{false};
    std::atomic<bool> faded_out_{false};
    int steal_cursor_ = 0;

    // Master FX targets & smoothed values
    float tgt_lpf_ = 1.0f;
    float tgt_reso_ = 0.14f;
    float tgt_hpf_ = 0.0f;
    float tgt_rev_ = 0.14f;
    float tgt_dly_ = 0.0f;
    float tgt_bpm_ = 90.0f;

    float sm_lpf_ = 1.0f;
    float sm_reso_ = 0.14f;
    float sm_hpf_ = 0.0f;
    float sm_rev_ = 0.14f;
    float sm_dly_ = 0.0f;

    // Cached master SVF coefficients
    float cached_lpf_ = -1.0f;
    float cached_reso_ = -1.0f;
    float m_a1_ = 0.0f, m_a2_ = 0.0f, m_a3_ = 0.0f, m_k_ = 1.4f;
    float m_ic1_l_ = 0.0f, m_ic2_l_ = 0.0f;
    float m_ic1_r_ = 0.0f, m_ic2_r_ = 0.0f;

    // Master HPF
    float m_hpf_xl_ = 0.0f, m_hpf_yl_ = 0.0f;
    float m_hpf_xr_ = 0.0f, m_hpf_yr_ = 0.0f;

    // Compact 4-tap Hadamard Plate Reverb (all prime lengths)
    static constexpr int kRev0 = 1499, kRev1 = 1913, kRev2 = 2371, kRev3 = 2819;
    float rev0_[kRev0] = {};
    float rev1_[kRev1] = {};
    float rev2_[kRev2] = {};
    float rev3_[kRev3] = {};
    int rev_i0_ = 0, rev_i1_ = 0, rev_i2_ = 0, rev_i3_ = 0;
    float rev_lp0_ = 0.0f, rev_lp1_ = 0.0f, rev_lp2_ = 0.0f, rev_lp3_ = 0.0f;

    // Tempo-synced Ping-Pong Dub Delay (up to 1.5s)
    static constexpr int kDlyMax = 66150;
    float dly_l_[kDlyMax] = {};
    float dly_r_[kDlyMax] = {};
    int dly_wr_ = 0;
    float sm_dly_samps_ = 22050.0f;
    float dly_lp_l_ = 0.0f, dly_lp_r_ = 0.0f;

    std::atomic<float> peak_meter_{0.0f};
    std::atomic<float> active_env_{0.0f};
    std::atomic<float> tele_lpf_{1.0f};
    std::atomic<float> tele_reso_{0.14f};
    std::atomic<float> tele_hpf_{0.0f};
    std::atomic<float> tele_rev_{0.14f};
    std::atomic<float> tele_dly_{0.0f};
};

} // namespace mm
