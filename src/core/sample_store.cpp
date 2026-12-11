// SPDX-License-Identifier: MIT
#include "sample_store.h"
#include "math_util.h"

#include <stdio.h>

namespace mm {

namespace {

inline uint16_t rd_u16_le(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t rd_u32_le(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

inline float decode_sample_f32(const uint8_t* p, uint16_t fmt, uint16_t bits) {
    if (fmt == 3 && bits == 32) {
        uint32_t u = rd_u32_le(p);
        float f = 0.0f;
        memcpy(&f, &u, sizeof(f));
        return isfinite(f) ? clampf(f, -1.0f, 1.0f) : 0.0f;
    }
    if (fmt == 1) {
        if (bits == 8) {
            return (static_cast<float>(p[0]) - 128.0f) * (1.0f / 128.0f);
        }
        if (bits == 16) {
            int16_t s = static_cast<int16_t>(rd_u16_le(p));
            return static_cast<float>(s) * (1.0f / 32768.0f);
        }
        if (bits == 24) {
            int32_t s = (static_cast<int32_t>(p[0]) << 8) |
                        (static_cast<int32_t>(p[1]) << 16) |
                        (static_cast<int32_t>(p[2]) << 24);
            return static_cast<float>(s >> 8) * (1.0f / 8388608.0f);
        }
        if (bits == 32) {
            int32_t s = static_cast<int32_t>(rd_u32_le(p));
            return static_cast<float>(s) * (1.0f / 2147483648.0f);
        }
    }
    return 0.0f;
}

// Windowed-sinc anti-aliased resample (Blackman window, 8-tap radius) for 48k/96k -> 44.1k
void resample_sinc(const std::vector<float>& src, uint32_t src_frames, uint8_t ch,
                   uint32_t src_rate, std::vector<int16_t>& dst, uint32_t& out_frames) {
    double ratio = static_cast<double>(src_rate) / static_cast<double>(kSampleRate);
    uint32_t est = static_cast<uint32_t>(static_cast<double>(src_frames) / ratio + 0.5);
    if (est == 0) { dst.clear(); out_frames = 0; return; }
    if (est > SampleStore::kMaxClipFrames) est = SampleStore::kMaxClipFrames;

    dst.resize(static_cast<size_t>(est) * ch);
    out_frames = est;

    // Low-pass cutoff factor prevents aliasing when downsampling (e.g. 48k/96k -> 44.1k)
    const double cutoff = (ratio > 1.0) ? (0.94 / ratio) : 0.96;
    const int radius = (ratio > 1.5) ? 10 : 6;
    const double inv_radius = 1.0 / static_cast<double>(radius);

    for (uint32_t i = 0; i < est; ++i) {
        double center = static_cast<double>(i) * ratio;
        int c_int = static_cast<int>(floor(center));
        int lo = c_int - radius + 1;
        int hi = c_int + radius;
        if (lo < 0) lo = 0;
        if (hi >= static_cast<int>(src_frames)) hi = static_cast<int>(src_frames) - 1;

        double acc[2] = {0.0, 0.0};
        double wsum = 0.0;
        for (int k = lo; k <= hi; ++k) {
            double dx = static_cast<double>(k) - center;
            double x = dx * cutoff;
            double sinc = (fabs(x) < 1e-8) ? 1.0 : (sin(kPi * x) / (kPi * x));
            double wn = dx * inv_radius;
            // Hann/Blackman window
            double win = 0.42 + 0.50 * cos(kPi * wn) + 0.08 * cos(kTwoPi * wn);
            double w = sinc * win;
            wsum += w;
            size_t base = static_cast<size_t>(k) * ch;
            acc[0] += src[base] * w;
            if (ch == 2) acc[1] += src[base + 1] * w;
        }
        double norm = (fabs(wsum) > 1e-9) ? (1.0 / wsum) : 1.0;
        for (uint8_t c = 0; c < ch; ++c) {
            float v = clampf(static_cast<float>(acc[c] * norm), -1.0f, 1.0f);
            dst[static_cast<size_t>(i) * ch + c] = static_cast<int16_t>(v * 32767.0f);
        }
    }
}

} // namespace

void SampleStore::clear_all() {
    for (int i = 0; i < kTotalSlots; ++i) {
        unload_slot(i);
    }
    total_ram_bytes_ = 0;
}

void SampleStore::unload_slot(int slot) {
    if (slot < 0 || slot >= kTotalSlots) return;
    SampleBuffer& sb = slots_[slot];
    sb.loaded = false;
    sb.channels = 1;
    sb.frames = 0;
    std::vector<int16_t>().swap(sb.pcm); // Guaranteed heap deallocation!
    memset(&sb.peaks, 0, sizeof(sb.peaks));
    recompute_ram_usage();
}

void SampleStore::recompute_ram_usage() {
    size_t sum = 0;
    for (int i = 0; i < kTotalSlots; ++i) {
        sum += slots_[i].pcm.size() * sizeof(int16_t);
    }
    total_ram_bytes_ = sum;
}

bool SampleStore::inspect_wav_header(const uint8_t* data, size_t size, WavHeaderInfo& out, size_t total_file_bytes) {
    memset(&out, 0, sizeof(out));
    if (!data || size < 44) return false;
    if (memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) return false;

    const size_t full_sz = (total_file_bytes > size) ? total_file_bytes : size;
    bool has_fmt = false;
    bool has_data = false;
    size_t pos = 12;
    while (pos + 8 <= size) {
        uint32_t csz = rd_u32_le(data + pos + 4);
        size_t payload = pos + 8;
        if (payload > size) break;
        size_t avail = size - payload;
        size_t chunk_len = (csz <= avail) ? csz : avail;

        if (memcmp(data + pos, "fmt ", 4) == 0 && chunk_len >= 16) {
            uint16_t raw_fmt = rd_u16_le(data + payload + 0);
            out.channels = rd_u16_le(data + payload + 2);
            out.sample_rate = rd_u32_le(data + payload + 4);
            out.bits_per_sample = rd_u16_le(data + payload + 14);
            if (raw_fmt == 0xFFFE && chunk_len >= 40) {
                // WAVE_FORMAT_EXTENSIBLE: check first 2 bytes of SubFormat GUID (1=PCM, 3=IEEE Float)
                out.audio_format = rd_u16_le(data + payload + 24);
            } else {
                out.audio_format = raw_fmt;
            }
            has_fmt = true;
        } else if (memcmp(data + pos, "data", 4) == 0) {
            out.data_offset = static_cast<uint32_t>(payload);
            size_t data_avail = (full_sz > payload) ? (full_sz - payload) : 0u;
            out.data_bytes = static_cast<uint32_t>((csz <= data_avail) ? csz : data_avail);
            has_data = true;
        }

        uint64_t adv = 8ULL + static_cast<uint64_t>(csz) + (csz & 1u);
        if (adv > static_cast<uint64_t>(size - pos)) break;
        pos += static_cast<size_t>(adv);
    }

    if (!has_fmt || !has_data) return false;
    if (out.audio_format != 1 && out.audio_format != 3) return false;
    if (out.channels < 1 || out.channels > 2) return false;
    if (out.sample_rate < 8000 || out.sample_rate > 192000) return false;
    if (out.audio_format == 1 &&
        out.bits_per_sample != 8 && out.bits_per_sample != 16 &&
        out.bits_per_sample != 24 && out.bits_per_sample != 32) {
        return false;
    }
    if (out.audio_format == 3 && out.bits_per_sample != 32) return false;

    uint32_t bytes_per_frame = static_cast<uint32_t>(out.channels) * (out.bits_per_sample / 8u);
    if (bytes_per_frame == 0) return false;
    out.frame_count = out.data_bytes / bytes_per_frame;
    if (out.frame_count == 0) return false;
    out.duration_sec = static_cast<float>(out.frame_count) / static_cast<float>(out.sample_rate);
    out.valid = true;
    return true;
}

bool SampleStore::load_wav_memory(int slot, const uint8_t* data, size_t size) {
    if (slot < 0 || slot >= kTotalSlots) return false;
    WavHeaderInfo info;
    if (!inspect_wav_header(data, size, info)) return false;

    // Check 64 MB budget BEFORE unloading the destination slot so a rejected load preserves existing audio!
    const uint8_t ch = static_cast<uint8_t>(info.channels);
    const uint32_t bps = info.bits_per_sample / 8u;
    const uint32_t max_src_frames = static_cast<uint32_t>(
        static_cast<double>(info.sample_rate) * static_cast<double>(kMaxClipSec));
    uint32_t src_frames = info.frame_count;
    if (src_frames > max_src_frames) src_frames = max_src_frames;

    uint32_t est_dst_frames = (info.sample_rate == kSampleRate)
        ? src_frames
        : static_cast<uint32_t>(static_cast<double>(src_frames) * kSampleRate / info.sample_rate + 1.0);
    if (est_dst_frames > kMaxClipFrames) est_dst_frames = kMaxClipFrames;
    size_t needed_bytes = static_cast<size_t>(est_dst_frames) * ch * sizeof(int16_t);
    size_t cur_slot_bytes = slots_[slot].pcm.size() * sizeof(int16_t);
    size_t projected = (total_ram_bytes_ >= cur_slot_bytes) ? (total_ram_bytes_ - cur_slot_bytes) : 0u;
    if (projected + needed_bytes > kMaxTotalRamBytes) {
        return false;
    }

    unload_slot(slot);

    SampleBuffer& sb = slots_[slot];
    const uint8_t* src_ptr = data + info.data_offset;

    if (info.sample_rate == kSampleRate && info.audio_format == 1 && info.bits_per_sample == 16) {
        // Fast path: exact 44.1 kHz 16-bit PCM (zero resampling overhead)
        sb.pcm.resize(static_cast<size_t>(src_frames) * ch);
        for (uint32_t i = 0; i < src_frames * ch; ++i) {
            sb.pcm[i] = static_cast<int16_t>(rd_u16_le(src_ptr + static_cast<size_t>(i) * 2u));
        }
        sb.frames = src_frames;
        sb.channels = ch;
    } else if (info.sample_rate == kSampleRate) {
        sb.pcm.resize(static_cast<size_t>(src_frames) * ch);
        for (uint32_t i = 0; i < src_frames * ch; ++i) {
            float v = decode_sample_f32(src_ptr + static_cast<size_t>(i) * bps, info.audio_format, info.bits_per_sample);
            sb.pcm[i] = static_cast<int16_t>(v * 32767.0f);
        }
        sb.frames = src_frames;
        sb.channels = ch;
    } else {
        std::vector<float> tmp(static_cast<size_t>(src_frames) * ch);
        for (uint32_t i = 0; i < src_frames * ch; ++i) {
            tmp[i] = decode_sample_f32(src_ptr + static_cast<size_t>(i) * bps, info.audio_format, info.bits_per_sample);
        }
        resample_sinc(tmp, src_frames, ch, info.sample_rate, sb.pcm, sb.frames);
        sb.channels = ch;
    }

    if (sb.frames == 0) {
        unload_slot(slot);
        return false;
    }
    sb.loaded = true;
    compute_peaks(sb);
    recompute_ram_usage();
    return true;
}

bool SampleStore::load_wav_file(int slot, const char* path) {
    if (!path || !path[0]) return false;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz <= 44 || sz > 24L * 1024L * 1024L) { // Guard >24 MB raw files on SD
        fclose(f);
        return false;
    }
    rewind(f);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    size_t rd = fread(buf.data(), 1, buf.size(), f);
    fclose(f);
    if (rd != buf.size()) return false;
    return load_wav_memory(slot, buf.data(), buf.size());
}

bool SampleStore::load_pcm(int slot, const int16_t* interleaved, uint32_t frames, uint8_t channels) {
    if (slot < 0 || slot >= kTotalSlots || !interleaved || frames == 0) return false;
    if (channels != 1 && channels != 2) return false;
    if (frames > kMaxClipFrames) frames = kMaxClipFrames;
    unload_slot(slot);
    size_t needed = static_cast<size_t>(frames) * channels * sizeof(int16_t);
    if (total_ram_bytes_ + needed > kMaxTotalRamBytes) return false;

    SampleBuffer& sb = slots_[slot];
    sb.channels = channels;
    sb.frames = frames;
    sb.pcm.assign(interleaved, interleaved + static_cast<size_t>(frames) * channels);
    sb.loaded = true;
    compute_peaks(sb);
    recompute_ram_usage();
    return true;
}

const SampleBuffer& SampleStore::slot(int idx) const {
    if (idx < 0 || idx >= kTotalSlots) return empty_;
    return slots_[idx];
}

bool SampleStore::is_loaded(int idx) const {
    return idx >= 0 && idx < kTotalSlots && slots_[idx].loaded && slots_[idx].frames > 0;
}

void SampleStore::compute_peaks(SampleBuffer& sb) {
    memset(&sb.peaks, 0, sizeof(sb.peaks));
    if (!sb.loaded || sb.frames == 0) return;
    const uint8_t ch = sb.channels;
    for (int b = 0; b < kPeakBins; ++b) {
        uint32_t f0 = static_cast<uint32_t>((static_cast<uint64_t>(b) * sb.frames) / kPeakBins);
        uint32_t f1 = static_cast<uint32_t>((static_cast<uint64_t>(b + 1) * sb.frames) / kPeakBins);
        if (f1 <= f0) f1 = f0 + 1;
        if (f1 > sb.frames) f1 = sb.frames;
        int32_t lo = 32767, hi = -32768;
        uint32_t stride = (f1 - f0 > 256u) ? ((f1 - f0) / 256u) : 1u;
        for (uint32_t f = f0; f < f1; f += stride) {
            int32_t v = (ch == 2)
                ? ((static_cast<int32_t>(sb.pcm[f * 2u]) + static_cast<int32_t>(sb.pcm[f * 2u + 1u])) >> 1)
                : static_cast<int32_t>(sb.pcm[f]);
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        sb.peaks.min_val[b] = static_cast<int8_t>(clampi(lo >> 8, -127, 127));
        sb.peaks.max_val[b] = static_cast<int8_t>(clampi(hi >> 8, -127, 127));
    }
    sb.peaks.valid = true;
}

uint32_t SampleStore::find_zero_crossing(int slot_idx, uint32_t target_frame, uint32_t radius) const {
    if (!is_loaded(slot_idx)) return target_frame;
    const SampleBuffer& sb = slots_[slot_idx];
    if (target_frame >= sb.frames) target_frame = sb.frames - 1;
    uint32_t lo = (target_frame > radius) ? (target_frame - radius) : 0;
    uint32_t hi = (target_frame + radius < sb.frames) ? (target_frame + radius) : (sb.frames - 1);

    auto mono_at = [&](uint32_t f) -> int32_t {
        if (sb.channels == 2) {
            return (static_cast<int32_t>(sb.pcm[f * 2u]) + static_cast<int32_t>(sb.pcm[f * 2u + 1u])) >> 1;
        }
        return static_cast<int32_t>(sb.pcm[f]);
    };

    uint32_t best = target_frame;
    int32_t best_score = 0x7FFFFFFF;
    for (uint32_t f = lo; f < hi; ++f) {
        int32_t a = mono_at(f);
        int32_t b = mono_at(f + 1);
        bool crosses = (a <= 0 && b >= 0) || (a >= 0 && b <= 0);
        int32_t dist = (f > target_frame) ? static_cast<int32_t>(f - target_frame)
                                          : static_cast<int32_t>(target_frame - f);
        int32_t mag = (a < 0 ? -a : a);
        int32_t score = (crosses ? 0 : 100000) + dist * 64 + (mag >> 4);
        if (score < best_score) {
            best_score = score;
            best = f;
        }
    }
    return best;
}

float SampleStore::boundary_click_delta(int slot_idx, uint32_t start_frame) const {
    if (!is_loaded(slot_idx)) return 0.0f;
    const SampleBuffer& sb = slots_[slot_idx];
    if (start_frame >= sb.frames) return 0.0f;
    float s0 = (sb.channels == 2)
        ? 0.5f * (sb.pcm[start_frame * 2u] + sb.pcm[start_frame * 2u + 1u]) / 32768.0f
        : static_cast<float>(sb.pcm[start_frame]) / 32768.0f;
    return fabsf_mm(s0);
}

} // namespace mm
