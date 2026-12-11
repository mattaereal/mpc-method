// SPDX-License-Identifier: MIT
// Heap-managed stereo/mono WAV SampleStore (up to 64 MB RAM cap, zero bump-allocator leaks).
// Supports 8/16/24/32-bit PCM, IEEE Float 32, WAVE_FORMAT_EXTENSIBLE, and anti-aliased resampling.
#pragma once

#include "types.h"
#include <vector>

namespace mm {

struct SampleBuffer {
    bool loaded = false;
    uint8_t channels = 1;       // 1 (mono) or 2 (interleaved stereo L,R)
    uint32_t frames = 0;        // Number of stereo/mono sample frames at 44100 Hz
    std::vector<int16_t> pcm;   // Size = frames * channels
    WaveformPeaks peaks = {};
};

struct WavHeaderInfo {
    bool valid = false;
    uint16_t audio_format = 0;
    uint16_t channels = 0;
    uint32_t sample_rate = 0;
    uint16_t bits_per_sample = 0;
    uint32_t data_offset = 0;
    uint32_t data_bytes = 0;
    uint32_t frame_count = 0;
    float duration_sec = 0.0f;
};

class SampleStore {
public:
    static constexpr size_t kMaxTotalRamBytes = 64u * 1024u * 1024u; // 64 MB budget on 2 GB RK3566
    static constexpr float kMaxClipSec = 15.0f;                      // Safe guard against 50 MB full tracks
    static constexpr uint32_t kMaxClipFrames = static_cast<uint32_t>(kSampleRate * kMaxClipSec);

    void clear_all();
    void unload_slot(int slot);

    static bool inspect_wav_header(const uint8_t* data, size_t size, WavHeaderInfo& out, size_t total_file_bytes = 0);

    // Loads WAV from memory into slot (frees prior slot RAM immediately, resamples to 44.1 kHz cleanly).
    bool load_wav_memory(int slot, const uint8_t* data, size_t size);
    bool load_wav_file(int slot, const char* path);

    // Direct PCM load (for unit tests, mic capture, or offline Resample Pad)
    bool load_pcm(int slot, const int16_t* interleaved, uint32_t frames, uint8_t channels);

    const SampleBuffer& slot(int idx) const;
    bool is_loaded(int idx) const;
    size_t total_ram_bytes() const { return total_ram_bytes_; }

    // Audio helpers for clean chopping & click audits
    uint32_t find_zero_crossing(int slot, uint32_t target_frame, uint32_t radius_frames = 88) const;
    float boundary_click_delta(int slot, uint32_t start_frame) const;

private:
    void compute_peaks(SampleBuffer& sb);
    void recompute_ram_usage();

    SampleBuffer slots_[kTotalSlots];
    SampleBuffer empty_;
    size_t total_ram_bytes_ = 0;
};

} // namespace mm
