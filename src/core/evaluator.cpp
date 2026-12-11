// SPDX-License-Identifier: MIT
#include "evaluator.h"
#include "math_util.h"

namespace mm {

void evaluate_groove(const SequenceData& seq, float swing_pct, StudioReport& out) {
    memset(&out, 0, sizeof(out));
    out.evaluated = true;
    out.min_vel = 127;
    out.max_vel = 0;

    const int sc = clampi(seq.step_count, 16, kSeqMaxSteps);
    bool bar1_kick = false, bar2_kick = false;
    bool bar1_snare = false, bar2_snare = false;
    bool bar1_hat = false, bar2_hat = false;

    double sum_off = 0.0;
    double sum_off_sq = 0.0;
    int timed_cnt = 0;

    for (int s = 0; s < sc; ++s) {
        int bar = (s / 16) % 2;
        uint16_t merged_mask = 0;
        uint8_t step_v = 0;
        int8_t step_o = 0;

        for (int tr = 0; tr < kNumTracks; ++tr) {
            const StepCell& cell = seq.tracks[tr][s];
            if (cell.pad_mask == 0) continue;
            merged_mask |= cell.pad_mask;
            if (cell.vel > step_v) {
                step_v = cell.vel;
                step_o = cell.micro_ms;
            }
            out.total_hits++;
            if (cell.vel > 0) {
                if (cell.vel < out.min_vel) out.min_vel = cell.vel;
                if (cell.vel > out.max_vel) out.max_vel = cell.vel;
            }
            sum_off += static_cast<double>(cell.micro_ms);
            sum_off_sq += static_cast<double>(cell.micro_ms) * static_cast<double>(cell.micro_ms);
            timed_cnt++;

            if (cell.pad_mask & ((1u << 0) | (1u << 4))) {
                out.kick_hits++;
                if (bar == 0) bar1_kick = true; else bar2_kick = true;
            }
            if (cell.pad_mask & ((1u << 1) | (1u << 5))) {
                out.snare_hits++;
                if (bar == 0) bar1_snare = true; else bar2_snare = true;
            }
            if (cell.pad_mask & ((1u << 2) | (1u << 6) | (1u << 9))) {
                out.hat_hits++;
                if (bar == 0) bar1_hat = true; else bar2_hat = true;
            }
            if ((s % 2) == 1) {
                out.sync_16th_hits++;
            }
        }

        if (s < kSeqSteps2Bar && merged_mask != 0) {
            out.step_vel[s] = step_v;
            out.step_offset_ms[s] = step_o;
        }
    }

    if (out.total_hits == 0) out.min_vel = 0;
    if (timed_cnt > 0) {
        double mean = sum_off / static_cast<double>(timed_cnt);
        double var = (sum_off_sq / static_cast<double>(timed_cnt)) - mean * mean;
        out.avg_offset_ms = static_cast<float>(mean);
        out.spread_ms = static_cast<float>(sqrt(var > 0.0 ? var : 0.0));
    }

    auto write_timing_note = [&](char* dst, size_t cap) {
        if (timed_cnt == 0) {
            str_copy(dst, cap, "Press SEQ REC or place grid hits first.");
            return;
        }
        if (out.avg_offset_ms < -14.0f) {
            str_copy(dst, cap, "Pocket: slightly early (");
            str_append_int(dst, cap, static_cast<int>(out.avg_offset_ms));
            str_append(dst, cap, "ms). Relax!");
        } else if (out.avg_offset_ms > 14.0f) {
            str_copy(dst, cap, "Pocket: laid back (+");
            str_append_int(dst, cap, static_cast<int>(out.avg_offset_ms));
            str_append(dst, cap, "ms Dilla feel).");
        } else {
            str_copy(dst, cap, "Pocket: centered (spread ");
            str_append_int(dst, cap, static_cast<int>(out.spread_ms + 0.5f));
            str_append(dst, cap, "ms).");
        }
    };

    bool has_kick = (bar1_kick || bar2_kick) && out.kick_hits >= 2;
    bool has_snare = (bar1_snare || bar2_snare) && out.snare_hits >= 2;
    bool has_hats = (bar1_hat || bar2_hat) && out.hat_hits >= 4;
    out.mastered = has_kick && has_snare && has_hats;

    if (out.mastered) {
        str_copy(out.headline, sizeof(out.headline), "SOLID GROOVE LOCKED IN!");
        write_timing_note(out.coach_1, sizeof(out.coach_1));
        if (swing_pct >= 54.0f && out.sync_16th_hits > 0) {
            str_copy(out.coach_2, sizeof(out.coach_2), "Nice 16th Swing bounce on 'e' and 'a'!");
        } else if (static_cast<int>(out.max_vel) - static_cast<int>(out.min_vel) >= 22) {
            str_copy(out.coach_2, sizeof(out.coach_2), "Great velocity contrast across your kit.");
        } else {
            str_copy(out.coach_2, sizeof(out.coach_2), "Tip: soften offbeat hats for extra bounce.");
        }
    } else {
        str_copy(out.headline, sizeof(out.headline), "KEEP BUILDING YOUR GROOVE");
        if (!has_kick) {
            str_copy(out.coach_1, sizeof(out.coach_1), "Add Kicks (P1) on Beats 1 and 3.");
        } else if (!has_snare) {
            str_copy(out.coach_1, sizeof(out.coach_1), "Anchor Snare (P2) on Beats 2 and 4.");
        } else {
            str_copy(out.coach_1, sizeof(out.coach_1), "Layer steady Hi-Hats (P3) on top.");
        }
        write_timing_note(out.coach_2, sizeof(out.coach_2));
    }
}

} // namespace mm
