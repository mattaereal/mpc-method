// SPDX-License-Identifier: MIT
#include "evaluator.h"
#include "math_util.h"

namespace mm {

void evaluate_sequence(const ChapterDef& ch, const SequenceData& seq,
                       float swing_pct, bool ear_quiz_passed, StudioReport& out) {
    memset(&out, 0, sizeof(out));
    out.evaluated = true;
    out.min_vel = 127;
    out.max_vel = 0;

    const int sc = clampi(seq.step_count, kSeqSteps2Bar, kSeqMaxSteps);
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

    // Plain musician-grade timing summary (never punishes J Dilla laid-back pocket!)
    auto write_timing_note = [&](char* dst, size_t cap) {
        if (timed_cnt == 0) {
            str_copy(dst, cap, "Press [SEQ REC] to record your take.");
            return;
        }
        if (out.avg_offset_ms < -14.0f) {
            str_copy(dst, cap, "Pocket: slightly rushing (");
            str_append_int(dst, cap, static_cast<int>(out.avg_offset_ms));
            str_append(dst, cap, "ms). Relax!");
        } else if (out.avg_offset_ms > 14.0f) {
            str_copy(dst, cap, "Pocket: laid back (+");
            str_append_int(dst, cap, static_cast<int>(out.avg_offset_ms));
            str_append(dst, cap, "ms Dilla feel!).");
        } else {
            str_copy(dst, cap, "Pocket: centered (spread ");
            str_append_int(dst, cap, static_cast<int>(out.spread_ms + 0.5f));
            str_append(dst, cap, "ms).");
        }
    };

    if (ch.check_kind == CheckKind::GroovePresence) {
        bool sustained_kick = bar1_kick && bar2_kick;
        bool sustained_snare = bar1_snare && bar2_snare;
        bool has_hats = (bar1_hat && bar2_hat) && out.hat_hits >= 4;
        out.mastered = sustained_kick && sustained_snare && has_hats;

        if (out.mastered) {
            str_copy(out.headline, sizeof(out.headline), "GROOVE LOCKED - CHAPTER MASTERED!");
            write_timing_note(out.coach_1, sizeof(out.coach_1));
            int vspan = static_cast<int>(out.max_vel) - static_cast<int>(out.min_vel);
            if (vspan >= 22) {
                str_copy(out.coach_2, sizeof(out.coach_2), "Great velocity touch! Ready for Ch. 1.");
            } else {
                str_copy(out.coach_2, sizeof(out.coach_2), "Tip: soften offbeat hats for extra bounce.");
            }
        } else {
            str_copy(out.headline, sizeof(out.headline), "KEEP BUILDING YOUR 2-BAR GROOVE");
            if (!sustained_kick) {
                str_copy(out.coach_1, sizeof(out.coach_1), "Add Kicks (P1) across BOTH Bar 1 & Bar 2.");
            } else if (!sustained_snare) {
                str_copy(out.coach_1, sizeof(out.coach_1), "Anchor Snare (P2) on Beats 2 & 4.");
            } else {
                str_copy(out.coach_1, sizeof(out.coach_1), "Layer steady 8th Hats (P3) on both bars.");
            }
            write_timing_note(out.coach_2, sizeof(out.coach_2));
        }
    } else if (ch.check_kind == CheckKind::SwingEarCommit) {
        bool has_16ths = (out.sync_16th_hits >= 2);
        bool has_swing = (swing_pct >= 54.0f);
        bool has_groove = (out.kick_hits >= 2 && out.snare_hits >= 2);
        out.mastered = has_groove && has_16ths && has_swing && ear_quiz_passed;

        if (out.mastered) {
            str_copy(out.headline, sizeof(out.headline), "MPC SWING MASTERED - REAL BOUNCE!");
            write_timing_note(out.coach_1, sizeof(out.coach_1));
            str_copy(out.coach_2, sizeof(out.coach_2), "16th offbeats + Swing + Ear A/B locked!");
        } else {
            str_copy(out.headline, sizeof(out.headline), "DIAL IN YOUR 16TH SWING GROOVE");
            if (!has_groove || !has_16ths) {
                str_copy(out.coach_1, sizeof(out.coach_1), "Record 16th offbeats ('e'/'a') on P1/P3!");
            } else if (!has_swing) {
                str_copy(out.coach_1, sizeof(out.coach_1), "Open [SHIFT+P14] & raise K3 Swing >= 54%.");
            } else {
                str_copy(out.coach_1, sizeof(out.coach_1), "Pass the Straight vs Swung Ear Check!");
            }
            write_timing_note(out.coach_2, sizeof(out.coach_2));
        }
    } else {
        out.mastered = (out.total_hits >= 4);
        str_copy(out.headline, sizeof(out.headline), "FREE STUDIO SESSION");
        write_timing_note(out.coach_1, sizeof(out.coach_1));
        str_copy(out.coach_2, sizeof(out.coach_2), "Full chapter coaching arrives in M2-M4.");
    }
}

} // namespace mm
