// SPDX-License-Identifier: MIT
// Ableton-style Step Grid widget mapped consistently to Option 1 (1 Beat per Row on the 4x4 MPC pads):
//   Top row    (P13..P16) = Beat 1 (1  e  &  a)
//   Row 2      (P9..P12)  = Beat 2 (2  e  &  a)
//   Row 3      (P5..P8)   = Beat 3 (3  e  &  a)
//   Bottom row (P1..P4)   = Beat 4 (4  e  &  a)
#include "widgets.h"
#include "studio.h"

#include <stdio.h>

namespace mm {

namespace {

// Option 1: 1 Beat per Row, reading top-to-bottom left-to-right!
inline int pad_to_step_16(int pad) {
    int row_from_top = 3 - (pad / 4);
    int col = pad % 4;
    return row_from_top * 4 + col;
}

inline int step_16_to_pad(int step) {
    int row_from_top = (step / 4) & 3;
    int col = step & 3;
    return (3 - row_from_top) * 4 + col;
}

inline bool step_allowed_for_subdiv(int step, uint8_t subdiv) {
    if (subdiv <= 4) return (step % 4) == 0; // Col 0 only (Beats 1, 2, 3, 4)
    if (subdiv <= 8) return (step % 2) == 0; // Cols 0 & 2 (1 & 2 & 3 & 4 &)
    return true;                             // All 16 steps (1 e & a)
}

uint32_t lane_col(const Palette& p, uint8_t cidx) {
    switch (cidx & 3) {
        case 0: return p.accent;
        case 1: return p.amber;
        case 2: return p.green;
        default: return p.sky;
    }
}

Rgb lane_rgb(uint8_t cidx) {
    static const Rgb kCols[4] = {
        {118, 42, 26},  // Kick terracotta
        {118, 82, 18},  // Snare amber
        {28, 108, 68},  // Hat emerald
        {34, 86, 124},  // Bass/Chord sky
    };
    return kCols[cidx & 3];
}

void evaluate_grid_goal(WidgetContext& ctx) {
    if (ctx.state.goal_met) return;
    const GoalSpec& g = ctx.lesson.goal;

    if (g.kind == GoalKind::PlaceSteps) {
        int ln = clampi(g.target_lane, 0, clampi(ctx.lesson.grid_lane_count - 1, 0, kMaxStepLanes - 1));
        uint8_t slot = ctx.lesson.grid_lanes[ln].pad_slot;
        uint16_t mask = ctx.studio.step_mask_for_slot(slot);
        int cnt = ctx.studio.count_steps_for_slot(slot);
        bool ok = false;
        if (g.target_mask != 0) {
            ok = (mask & g.target_mask) == g.target_mask;
        } else {
            ok = (cnt >= g.min_hits) && (ctx.state.edits_made > 0);
        }
        if (ok) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
            ctx.studio.show_toast("Groove locked! Press B3: Next >", 2.0f);
        }
    } else if (g.kind == GoalKind::MoveParam) {
        float span = ctx.state.param_max_seen - ctx.state.param_min_seen;
        if (span >= g.min_delta) {
            ctx.state.goal_met = true;
            ctx.studio.mark_current_lesson_completed();
            ctx.studio.show_toast("Hear that bounce! Press B3: Next >", 2.0f);
        }
    }
}

} // namespace

void StepGridWidget::on_enter(WidgetContext& ctx) {
    ctx.state = WidgetState{};
    ctx.state.active_lane = clampi(ctx.lesson.grid_initial_lane, 0,
                                   clampi(ctx.lesson.grid_lane_count - 1, 0, kMaxStepLanes - 1));
    ctx.state.preset_idx = 0;

    ctx.studio.set_recording(false);
    if (ctx.lesson.grid_show_swing) {
        ctx.studio.set_swing_pct(50.0f);
        ctx.state.param_start_val = 0.0f;
        ctx.state.param_min_seen = 0.0f;
        ctx.state.param_max_seen = 0.0f;
    }

    if (!ctx.lesson.carry_pattern) {
        ctx.studio.clear_active_sequence();
        for (int i = 0; i < ctx.lesson.grid_lane_count; ++i) {
            ctx.studio.apply_ascii_lane(ctx.lesson.grid_lanes[i].pad_slot, ctx.lesson.grid_lanes[i].starter);
        }
    } else {
        // Carry forward prior lanes; seed any completely empty earlier lane that has a starter
        for (int i = 0; i < ctx.lesson.grid_lane_count; ++i) {
            uint8_t slot = ctx.lesson.grid_lanes[i].pad_slot;
            if (ctx.studio.count_steps_for_slot(slot) == 0 && ctx.lesson.grid_lanes[i].starter[0]) {
                // Only auto-seed non-target foundation lanes (or if all lanes are empty)
                if (i != ctx.lesson.grid_initial_lane || !ctx.studio.has_recorded_notes()) {
                    ctx.studio.apply_ascii_lane(slot, ctx.lesson.grid_lanes[i].starter);
                }
            }
        }
    }
}

void StepGridWidget::on_pad(WidgetContext& ctx, int pad, uint8_t velocity, bool pressed) {
    if (!pressed || pad < 0 || pad >= kNumPads) return;

    int step = pad_to_step_16(pad);
    if (!step_allowed_for_subdiv(step, ctx.lesson.grid_subdivision)) {
        ctx.studio.show_toast("Tap the glowing beat pads for this step", 1.2f);
        return;
    }

    int ln = clampi(ctx.state.active_lane, 0, clampi(ctx.lesson.grid_lane_count - 1, 0, kMaxStepLanes - 1));
    uint8_t slot = ctx.lesson.grid_lanes[ln].pad_slot;
    bool now_on = ctx.studio.toggle_step_for_slot(step, slot, clampi(velocity, 84, 124));
    ctx.state.edits_made++;

    if (now_on) {
        ctx.studio.trigger_slot_direct(slot, clampi(velocity, 92, 124), pad);
    } else {
        ctx.studio.dsp().trigger_click(false, 0.14f);
    }

    // Auto-start playback on first pad toggle so music begins effortlessly!
    if (!ctx.studio.is_playing()) {
        ctx.studio.set_playing(true, false);
    }
    evaluate_grid_goal(ctx);
}

void StepGridWidget::on_button(WidgetContext& ctx, Button btn, bool pressed) {
    if (!pressed) return;

    if (btn == Button::Play) {
        ctx.studio.set_playing(!ctx.studio.is_playing(), false);
    } else if (btn == Button::Stop) {
        ctx.studio.set_playing(false);
    } else if (btn == Button::Minus || btn == Button::Plus) {
        if (ctx.lesson.grid_lane_count > 1) {
            int dir = (btn == Button::Plus) ? 1 : -1;
            ctx.state.active_lane = (ctx.state.active_lane + dir + ctx.lesson.grid_lane_count) %
                                    ctx.lesson.grid_lane_count;
            uint8_t slot = ctx.lesson.grid_lanes[ctx.state.active_lane].pad_slot;
            if (!ctx.studio.is_playing() && (ctx.studio.time_sec() - ctx.state.last_lane_audition) > 0.20f) {
                ctx.studio.trigger_slot_direct(slot, 92, -1);
                ctx.state.last_lane_audition = ctx.studio.time_sec();
            } else {
                ctx.studio.dsp().trigger_click(false, 0.14f);
            }
            char msg[36];
            snprintf(msg, sizeof(msg), "Lane: %s", ctx.lesson.grid_lanes[ctx.state.active_lane].name);
            ctx.studio.show_toast(msg, 0.9f);
        }
    } else if (btn == Button::B2 && ctx.lesson.preset_count > 0) {
        const StepPreset& pr = ctx.lesson.presets[ctx.state.preset_idx % ctx.lesson.preset_count];
        ctx.state.preset_idx = (ctx.state.preset_idx + 1) % ctx.lesson.preset_count;

        for (int i = 0; i < ctx.lesson.grid_lane_count; ++i) {
            ctx.studio.apply_ascii_lane(ctx.lesson.grid_lanes[i].pad_slot, pr.patterns[i]);
        }
        if (pr.bpm > 40.0f) {
            ctx.studio.set_bpm(pr.bpm);
        }
        ctx.state.edits_made++;
        if (!ctx.studio.is_playing()) ctx.studio.set_playing(true, false);
        char msg[40];
        snprintf(msg, sizeof(msg), "Loaded: %s", pr.name);
        ctx.studio.show_toast(msg, 1.5f);
        evaluate_grid_goal(ctx);
    }
}

void StepGridWidget::on_param_changed(WidgetContext& ctx, KnobParam param, float norm) {
    if (param == KnobParam::Swing) {
        if (norm < ctx.state.param_min_seen) ctx.state.param_min_seen = norm;
        if (norm > ctx.state.param_max_seen) ctx.state.param_max_seen = norm;
        if (!ctx.studio.is_playing()) ctx.studio.set_playing(true, false);
        evaluate_grid_goal(ctx);
    }
}

void StepGridWidget::on_encoder(WidgetContext& ctx, int delta) {
    // Data Wheel ALWAYS selects the active drum lane across ALL StepGrid lessons (1.3, 1.4, AND 1.6!)
    // Never stutters or retriggers your playing sequence when spinning quickly!
    if (ctx.lesson.grid_lane_count > 1) {
        int dir = (delta > 0) ? 1 : -1;
        ctx.state.active_lane = (ctx.state.active_lane + dir + ctx.lesson.grid_lane_count) %
                                ctx.lesson.grid_lane_count;
        uint8_t slot = ctx.lesson.grid_lanes[ctx.state.active_lane].pad_slot;
        if (!ctx.studio.is_playing() && (ctx.studio.time_sec() - ctx.state.last_lane_audition) > 0.22f) {
            ctx.studio.trigger_slot_direct(slot, 90, -1);
            ctx.state.last_lane_audition = ctx.studio.time_sec();
        } else {
            ctx.studio.dsp().trigger_click(false, 0.14f);
        }
        char msg[36];
        snprintf(msg, sizeof(msg), "Lane: %s", ctx.lesson.grid_lanes[ctx.state.active_lane].name);
        ctx.studio.show_toast(msg, 0.9f);
    }
}

void StepGridWidget::on_tick(WidgetContext& ctx, float dt) {
    (void)ctx;
    (void)dt;
}

void StepGridWidget::render_body(const WidgetContext& ctx, Canvas& c, const Palette& p, Rect body) const {
    const Studio& s = ctx.studio;
    const LessonSpec& l = ctx.lesson;
    const uint8_t subdiv = l.grid_subdivision;
    const int lanes = clampi(l.grid_lane_count, 1, kMaxStepLanes);
    const int cur_st = s.is_playing() ? s.current_step_16() : -1;

    // Left panel: Stacked Ableton Drum Lanes (x = 8..236)
    const int gx = 8;
    const int gw = 228;
    const int gy = body.y + 4;
    const int gh = l.grid_show_swing ? (body.h - 32) : (body.h - 10);

    c.fill(gx, gy, gw, gh, p.card);
    c.rect(gx, gy, gw, gh, p.border);

    // Beat / subdivision header strip (extra gap on 16ths so Swung 'e'/'a' columns NEVER collide!)
    const int lbl_w = (subdiv == 16) ? 42 : 50;
    const int grid_x = gx + lbl_w + 2;
    const int grid_w = gw - lbl_w - 6;

    int visible_cols = (subdiv <= 4) ? 4 : (subdiv <= 8 ? 8 : 16);
    int col_stride = grid_w / visible_cols;
    int cell_w = (subdiv == 16) ? 7 : (col_stride - 2);
    if (cell_w < 7) cell_w = 7;

    // Swing pixel shift capped at 3px inside a 4px inter-column gap (zero overlap even at 68% Swing!)
    float sw_norm = (clampf(s.swing_pct(), 50.0f, 68.0f) - 50.0f) / 18.0f;
    int sw_shift = l.grid_show_swing ? static_cast<int>(sw_norm * 3.0f + 0.5f) : 0;

    static const char* kSub16[4] = {"1", "e", "&", "a"};
    for (int vc = 0; vc < visible_cols; ++vc) {
        int step = (subdiv <= 4) ? (vc * 4) : (subdiv <= 8 ? (vc * 2) : vc);
        bool is_odd16 = (subdiv == 16) && ((vc % 2) == 1);
        int cx = grid_x + vc * col_stride + (is_odd16 ? sw_shift : 0);
        char hdr[4];
        if (subdiv <= 4) {
            snprintf(hdr, sizeof(hdr), "%d", vc + 1);
            c.text_center(kFont11B, cx + cell_w / 2, gy + 2, hdr, p.ink);
        } else if (subdiv <= 8) {
            if ((vc % 2) == 0) snprintf(hdr, sizeof(hdr), "%d", (vc / 2) + 1);
            else str_copy(hdr, sizeof(hdr), "&");
            c.text_center(kFont10, cx + cell_w / 2, gy + 3, hdr, (vc % 2 == 0) ? p.ink : p.sky);
        } else {
            if ((vc % 4) == 0) snprintf(hdr, sizeof(hdr), "%d", (vc / 4) + 1);
            else str_copy(hdr, sizeof(hdr), kSub16[vc % 4]);
            uint32_t hcol = (vc % 4 == 0) ? p.ink : (is_odd16 ? p.amber : p.ink_dim);
            c.text_center(kFont10, cx + cell_w / 2, gy + 3, hdr, hcol);
        }
        // Bright Cyan Playhead Marker Bar right above the active column!
        bool col_ph = (cur_st >= 0) &&
                      ((subdiv <= 4 && (cur_st / 4) == vc) ||
                       (subdiv == 8 && (cur_st / 2) == vc) ||
                       (subdiv == 16 && cur_st == vc));
        if (col_ph) {
            c.fill(cx, gy + 16, cell_w, 3, p.sky);
        }
        (void)step;
    }

    // Draw stacked lanes (top-down: Hat -> Snare -> Kick, matching Ableton Learning Music!)
    int row_area_y = gy + 20;
    int row_area_h = gh - 24;
    int row_h = clampi(row_area_h / lanes - 4, 20, 44);
    int row_gap = (lanes > 1) ? clampi((row_area_h - row_h * lanes) / (lanes - 1), 3, 10) : 0;
    int start_y = row_area_y + (row_area_h - (row_h * lanes + row_gap * (lanes - 1))) / 2;

    for (int draw_i = 0; draw_i < lanes; ++draw_i) {
        // Stack highest sound on top (Hat -> Snare -> Kick)
        int ln = (lanes - 1) - draw_i;
        const StepLaneDef& ld = l.grid_lanes[ln];
        int ry = start_y + draw_i * (row_h + row_gap);
        bool active_ln = (ln == ctx.state.active_lane);
        uint32_t col = lane_col(p, ld.color_idx);

        c.fill(gx + 3, ry, lbl_w - 4, row_h, active_ln ? p.card_hi : p.inset);
        c.rect(gx + 3, ry, lbl_w - 4, row_h, active_ln ? col : p.border);
        if (active_ln) c.fill(gx + 3, ry, 3, row_h, col);

        char short_name[10];
        str_copy(short_name, sizeof(short_name), ld.name);
        if (strcmp(ld.name, "Closed Hat") == 0) str_copy(short_name, sizeof(short_name), "Hat");
        c.text_center(active_ln ? kFont11B : kFont10, gx + 3 + (lbl_w - 4) / 2,
                      ry + (row_h - 11) / 2, short_name, active_ln ? p.ink : p.ink_dim);

        for (int vc = 0; vc < visible_cols; ++vc) {
            int step = (subdiv <= 4) ? (vc * 4) : (subdiv <= 8 ? (vc * 2) : vc);
            bool is_odd16 = (subdiv == 16) && ((vc % 2) == 1);
            int cx = grid_x + vc * col_stride + (is_odd16 ? sw_shift : 0);
            bool on = s.has_step_for_slot(step, ld.pad_slot);
            bool is_ph = (cur_st >= 0) &&
                         ((subdiv <= 4 && (cur_st / 4) == vc) ||
                          (subdiv == 8 && (cur_st / 2) == vc) ||
                          (subdiv == 16 && cur_st == vc));

            uint32_t bg = on ? col : (is_ph ? p.card_hi : ((step % 4 == 0) ? p.card_hi : p.inset));
            c.fill(cx, ry, cell_w, row_h, bg);
            if (is_ph) {
                // High-contrast double ring so playhead pops unmistakably on bright Yellow/Red/Green!
                c.rect(cx, ry, cell_w, row_h, p.sky);
                if (on && cell_w >= 6 && row_h >= 6) {
                    c.rect(cx + 1, ry + 1, cell_w - 2, row_h - 2, p.bg);
                }
            } else if (on) {
                c.rect(cx, ry, cell_w, row_h, col);
            } else if (active_ln && l.goal.kind == GoalKind::PlaceSteps &&
                       l.goal.target_lane == ln && (l.goal.target_mask & (1u << step))) {
                c.rect(cx, ry, cell_w, row_h, p.amber);
            } else {
                c.rect(cx, ry, cell_w, row_h, p.border);
            }
        }
    }

    // Right panel: Exact 1:1 4x4 Physical MPC Pad Legend (Option 1: 1 Beat per Row!)
    int px0 = 242;
    int py0 = gy;
    int pw = 70;
    int ph = gh;
    c.fill(px0, py0, pw, ph, p.card);
    c.rect(px0, py0, pw, ph, p.border);
    c.text_center(kFont10, px0 + pw / 2, py0 + 3, "4x4 Pads", p.ink_dim);

    const StepLaneDef& cur_ld = l.grid_lanes[clampi(ctx.state.active_lane, 0, lanes - 1)];
    uint32_t cur_col = lane_col(p, cur_ld.color_idx);

    const int cell = l.grid_show_swing ? 11 : 13;
    const int gap = 2;
    const int mat_w = cell * 4 + gap * 3;
    const int mx0 = px0 + (pw - mat_w) / 2;
    const int my0 = py0 + (l.grid_show_swing ? 16 : 18);
    for (int r = 0; r < 4; ++r) {
        for (int col_i = 0; col_i < 4; ++col_i) {
            int st = r * 4 + col_i;
            int sx = mx0 + col_i * (cell + gap);
            int sy = my0 + r * (cell + gap);
            bool allowed = step_allowed_for_subdiv(st, subdiv);
            bool on = allowed && s.has_step_for_slot(st, cur_ld.pad_slot);
            bool is_ph = (cur_st == st);

            if (!allowed) {
                c.fill(sx, sy, cell, cell, p.inset);
            } else {
                uint32_t bg = on ? cur_col : (is_ph ? p.sky : p.inset);
                c.fill(sx, sy, cell, cell, bg);
                if (is_ph) {
                    c.rect(sx, sy, cell, cell, p.ink);
                    if (on) c.rect(sx + 1, sy + 1, cell - 2, cell - 2, p.bg);
                } else {
                    c.rect(sx, sy, cell, cell, on ? cur_col : p.border);
                }
                if (col_i == 0 && !on && cell >= 12) {
                    char bn[4];
                    snprintf(bn, sizeof(bn), "%d", r + 1);
                    c.text_center(kFont10, sx + cell / 2, sy + 1, bn, is_ph ? p.accent_ink : p.ink_dim);
                }
            }
        }
    }

    char edit_lbl[16];
    str_copy(edit_lbl, sizeof(edit_lbl), cur_ld.name);
    if (strcmp(cur_ld.name, "Closed Hat") == 0) str_copy(edit_lbl, sizeof(edit_lbl), "Hat");
    if (l.grid_show_swing) {
        char compact[22];
        snprintf(compact, sizeof(compact), "< %s >", edit_lbl);
        c.text_center(kFont10, px0 + pw / 2, py0 + ph - 14, compact, cur_col);
    } else if (lanes > 1) {
        char compact[22];
        snprintf(compact, sizeof(compact), "< %s >", edit_lbl);
        c.text_center(kFont11B, px0 + pw / 2, my0 + 4 * (cell + gap) + 3, compact, cur_col);
        c.text_center(kFont10, px0 + pw / 2, py0 + ph - 14, "Wheel: Lane", p.ink_dim);
    } else {
        c.text_center(kFont10, px0 + pw / 2, my0 + 4 * (cell + gap) + 4, edit_lbl, cur_col);
        c.text_center(kFont10, px0 + pw / 2, py0 + ph - 14, "Col 1 = 1-4", p.ink_dim);
    }

    // Optional visual Swing shift strip directly below the grid (Lesson 1.6)
    if (l.grid_show_swing) {
        int sy = gy + gh + 4;
        c.fill(8, sy, 304, 24, p.card);
        c.rect(8, sy, 304, 24, p.border);
        char slbl[24];
        snprintf(slbl, sizeof(slbl), "Swing %d%%:", static_cast<int>(s.swing_pct() + 0.5f));
        c.text(kFont11B, 14, sy + 5, slbl, p.amber);

        int bx = 104;
        c.fill(bx, sy + 11, 186, 2, p.border);
        int sh_px = static_cast<int>(sw_norm * 18.0f + 0.5f);
        for (int i = 0; i < 4; ++i) {
            bool odd = (i % 2) == 1;
            int x = bx + i * 54 + (odd ? sh_px : 0);
            uint32_t dc = odd ? p.amber : p.green;
            c.fill(x - 2, sy + 5, 5, 14, dc);
            c.text(kFont10, x + 5, sy + 5, kSub16[i], dc);
        }
    }
}

void StepGridWidget::get_pad_leds(const WidgetContext& ctx, uint8_t out_rgb[kNumPads][3]) const {
    memset(out_rgb, 0, kNumPads * 3); // Inactive subdivision pads stay 100% DARK!

    const Studio& s = ctx.studio;
    const LessonSpec& l = ctx.lesson;
    int ln = clampi(ctx.state.active_lane, 0, clampi(l.grid_lane_count - 1, 0, kMaxStepLanes - 1));
    const StepLaneDef& ld = l.grid_lanes[ln];
    Rgb col = lane_rgb(ld.color_idx);
    int cur_st = s.is_playing() ? s.current_step_16() : -1;

    for (int st = 0; st < 16; ++st) {
        if (!step_allowed_for_subdiv(st, l.grid_subdivision)) continue;
        int pad = step_16_to_pad(st);
        bool on = s.has_step_for_slot(st, ld.pad_slot);
        bool is_ph = (st == cur_st);
        bool odd_swing = l.grid_show_swing && ((st % 2) == 1);

        if (is_ph) {
            // Maximum contrast on physical RGB pads (complementary to Red Kick, Yellow Snare, AND Green Hat!):
            // Electric Magenta/Violet on filled steps, vivid Electric Cyan on empty steps!
            if (on) {
                out_rgb[pad][0] = 122; out_rgb[pad][1] = 16; out_rgb[pad][2] = 127;
            } else {
                out_rgb[pad][0] = 0; out_rgb[pad][1] = 104; out_rgb[pad][2] = 127;
            }
        } else if (on) {
            out_rgb[pad][0] = col.r;
            out_rgb[pad][1] = col.g;
            out_rgb[pad][2] = col.b;
        } else if (odd_swing) {
            // Subtle warm amber hint showing which pads Swing shifts ('e' and 'a')
            out_rgb[pad][0] = 24; out_rgb[pad][1] = 16; out_rgb[pad][2] = 4;
        } else if ((st % 4) == 0) {
            // Downbeat Column 0 gets a soft visible guide glow
            out_rgb[pad][0] = 18; out_rgb[pad][1] = 20; out_rgb[pad][2] = 24;
        } else {
            out_rgb[pad][0] = 9; out_rgb[pad][1] = 11; out_rgb[pad][2] = 14;
        }
    }
}

void StepGridWidget::get_button_leds(const WidgetContext& ctx, uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    memset(out_btn, 0, static_cast<int>(Button::Count));
    out_btn[static_cast<int>(Button::Play)] = ctx.studio.is_playing() ? 255 : 65;
    out_btn[static_cast<int>(Button::Stop)] = ctx.studio.is_playing() ? 130 : 30;
}

} // namespace mm
