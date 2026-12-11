// SPDX-License-Identifier: MIT
// Shared 320x240 XRGB8888 software Canvas, Studio Slate / Warm Paper Palettes,
// antialiased Noto Sans typography, and geometric vector primitives (lines, circles, blending).
#pragma once

#include "types.h"
#include "font_atlas.h"
#include "math_util.h"

#include <stdlib.h>

namespace mm {

struct Rect {
    int x;
    int y;
    int w;
    int h;
};

struct Palette {
    uint32_t bg;
    uint32_t card;
    uint32_t card_hi;
    uint32_t inset;
    uint32_t border;
    uint32_t ink;
    uint32_t ink_dim;
    uint32_t accent;      // Akai terracotta
    uint32_t accent_ink;  // Text drawn on top of accent
    uint32_t green;       // Pocket / goal met / hats
    uint32_t amber;       // Swing / snare / step cursor
    uint32_t sky;         // Chords / synth / presets
    uint32_t rec_red;     // Armed record badge
};

inline Palette palette_for(UiTheme t) {
    if (t == UiTheme::WarmPaper) {
        return {
            rgb32(236, 230, 218), // Warm daylight paper
            rgb32(226, 219, 205), // Card surface
            rgb32(214, 205, 188), // Raised strip
            rgb32(232, 226, 214), // Inset canvas
            rgb32(182, 172, 155), // Hairline border
            rgb32(24,  27,  32),  // Deep charcoal ink
            rgb32(90,  96,  106), // Muted ink
            rgb32(198, 72,  44),  // Terracotta Akai accent
            rgb32(250, 247, 240), // Cream text on accent
            rgb32(34,  118, 78),  // Forest pocket green
            rgb32(194, 122, 20),  // Warm ochre amber
            rgb32(38,  100, 148), // Slate sky blue
            rgb32(202, 42,  42),  // Record red
        };
    }
    return {
        rgb32(14,  17,  22),  // Deep low-glare studio slate (DEFAULT!)
        rgb32(23,  28,  37),  // Card surface
        rgb32(33,  40,  53),  // Raised strip
        rgb32(11,  14,  19),  // Inset canvas
        rgb32(52,  62,  79),  // Hairline border
        rgb32(238, 234, 225), // Warm crisp white ink
        rgb32(144, 154, 172), // Muted slate ink
        rgb32(232, 92,  60),  // Akai terracotta glow
        rgb32(14,  17,  22),  // Dark ink on bright accent
        rgb32(54,  204, 134), // Studio emerald
        rgb32(238, 178, 58),  // Warm gold
        rgb32(88,  176, 232), // Clean sky blue
        rgb32(235, 64,  64),  // Record red
    };
}

inline uint32_t blend_pixel(uint32_t bg, uint32_t fg, uint8_t alpha) {
    if (alpha == 0) return bg;
    if (alpha == 255) return fg;
    uint32_t inv = 255u - alpha;
    uint32_t r = (((fg >> 16) & 0xFFu) * alpha + ((bg >> 16) & 0xFFu) * inv + 127u) / 255u;
    uint32_t g = (((fg >> 8)  & 0xFFu) * alpha + ((bg >> 8)  & 0xFFu) * inv + 127u) / 255u;
    uint32_t b = ((fg         & 0xFFu) * alpha + (bg         & 0xFFu) * inv + 127u) / 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

inline const AaFont& card_font_for(FontSize sz) {
    if (sz == FontSize::Normal) return kFont10;
    if (sz == FontSize::ExtraLarge) return kFont16;
    return kFont13;
}

class Canvas {
public:
    explicit Canvas(uint32_t* fb) : fb_(fb) {}

    void clear(uint32_t c) {
        for (int i = 0; i < kScreenW * kScreenH; ++i) fb_[i] = c;
    }

    inline void pixel(int x, int y, uint32_t c) {
        if (x >= 0 && x < kScreenW && y >= 0 && y < kScreenH) {
            fb_[y * kScreenW + x] = c;
        }
    }

    inline void pixel_alpha(int x, int y, uint32_t c, uint8_t alpha) {
        if (x >= 0 && x < kScreenW && y >= 0 && y < kScreenH) {
            uint32_t& dst = fb_[y * kScreenW + x];
            dst = blend_pixel(dst, c, alpha);
        }
    }

    void fill(int x, int y, int w, int h, uint32_t c) {
        if (w <= 0 || h <= 0) return;
        int x0 = clampi(x, 0, kScreenW);
        int y0 = clampi(y, 0, kScreenH);
        int x1 = clampi(x + w, 0, kScreenW);
        int y1 = clampi(y + h, 0, kScreenH);
        for (int yy = y0; yy < y1; ++yy) {
            uint32_t* row = fb_ + yy * kScreenW;
            for (int xx = x0; xx < x1; ++xx) row[xx] = c;
        }
    }

    void fill_alpha(int x, int y, int w, int h, uint32_t c, uint8_t alpha) {
        if (w <= 0 || h <= 0 || alpha == 0) return;
        if (alpha == 255) { fill(x, y, w, h, c); return; }
        int x0 = clampi(x, 0, kScreenW);
        int y0 = clampi(y, 0, kScreenH);
        int x1 = clampi(x + w, 0, kScreenW);
        int y1 = clampi(y + h, 0, kScreenH);
        for (int yy = y0; yy < y1; ++yy) {
            uint32_t* row = fb_ + yy * kScreenW;
            for (int xx = x0; xx < x1; ++xx) row[xx] = blend_pixel(row[xx], c, alpha);
        }
    }

    void rect(int x, int y, int w, int h, uint32_t c) {
        fill(x, y, w, 1, c);
        fill(x, y + h - 1, w, 1, c);
        fill(x, y, 1, h, c);
        fill(x + w - 1, y, 1, h, c);
    }

    void draw_line(int x0, int y0, int x1, int y1, uint32_t c, int thick = 1) {
        int dx = abs(x1 - x0);
        int sx = x0 < x1 ? 1 : -1;
        int dy = -abs(y1 - y0);
        int sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true) {
            if (thick <= 1) {
                pixel(x0, y0, c);
            } else {
                fill(x0, y0, thick, thick, c);
            }
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    // Smooth sub-pixel antialiased filled circle (zero jagged pixel perimeter!)
    void fill_circle(int cx, int cy, int r, uint32_t c) {
        if (r <= 0) { pixel(cx, cy, c); return; }
        float rf = static_cast<float>(r);
        for (int dy = -r - 1; dy <= r + 1; ++dy) {
            int yy = cy + dy;
            if (yy < 0 || yy >= kScreenH) continue;
            uint32_t* row = fb_ + yy * kScreenW;
            for (int dx = -r - 1; dx <= r + 1; ++dx) {
                int xx = cx + dx;
                if (xx < 0 || xx >= kScreenW) continue;
                float d = sqrtf(static_cast<float>(dx * dx + dy * dy));
                float cov = clampf((rf + 0.5f) - d, 0.0f, 1.0f);
                if (cov >= 0.996f) row[xx] = c;
                else if (cov > 0.004f) row[xx] = blend_pixel(row[xx], c, static_cast<uint8_t>(cov * 255.0f));
            }
        }
    }

    // Smooth sub-pixel antialiased 1.6px circle ring
    void draw_circle(int cx, int cy, int r, uint32_t c) {
        if (r <= 0) { pixel(cx, cy, c); return; }
        float rf = static_cast<float>(r);
        constexpr float kHalfThick = 0.85f;
        for (int dy = -r - 2; dy <= r + 2; ++dy) {
            int yy = cy + dy;
            if (yy < 0 || yy >= kScreenH) continue;
            uint32_t* row = fb_ + yy * kScreenW;
            for (int dx = -r - 2; dx <= r + 2; ++dx) {
                int xx = cx + dx;
                if (xx < 0 || xx >= kScreenW) continue;
                float d = sqrtf(static_cast<float>(dx * dx + dy * dy));
                float dist_ring = fabsf_mm(d - rf);
                float cov = clampf((kHalfThick + 0.5f) - dist_ring, 0.0f, 1.0f);
                if (cov >= 0.996f) row[xx] = c;
                else if (cov > 0.004f) row[xx] = blend_pixel(row[xx], c, static_cast<uint8_t>(cov * 255.0f));
            }
        }
    }

    int text_w(const AaFont& f, const char* s) const {
        if (!s) return 0;
        int w = 0;
        for (size_t i = 0; s[i]; ++i) {
            unsigned char ch = static_cast<unsigned char>(s[i]);
            if (ch < 32 || ch > 126) ch = '?';
            w += f.glyphs[ch - 32].adv;
        }
        return w;
    }

    void text(const AaFont& f, int x, int y, const char* s, uint32_t col, int max_x = kScreenW - 2) {
        if (!s) return;
        int cx = x;
        for (size_t i = 0; s[i]; ++i) {
            unsigned char ch = static_cast<unsigned char>(s[i]);
            if (ch < 32 || ch > 126) ch = '?';
            const AaGlyph& g = f.glyphs[ch - 32];
            if (cx + g.adv > max_x) break;
            if (g.w > 0 && g.h > 0) {
                const uint8_t* src = f.alpha + g.offset;
                int gx0 = cx + g.x_off;
                int gy0 = y + g.y_off;
                for (int row = 0; row < g.h; ++row) {
                    int py = gy0 + row;
                    if (py < 0 || py >= kScreenH) continue;
                    uint32_t* dst = fb_ + py * kScreenW;
                    const uint8_t* srow = src + row * g.w;
                    for (int col_i = 0; col_i < g.w; ++col_i) {
                        uint8_t a = srow[col_i];
                        if (!a) continue;
                        int px = gx0 + col_i;
                        if (px >= 0 && px < max_x && px < kScreenW) {
                            dst[px] = blend_pixel(dst[px], col, a);
                        }
                    }
                }
            }
            cx += g.adv;
        }
    }

    void text_center(const AaFont& f, int cx, int y, const char* s, uint32_t col) {
        int w = text_w(f, s);
        text(f, cx - w / 2, y, s, col, kScreenW - 2);
    }

    void text_right(const AaFont& f, int rx, int y, const char* s, uint32_t col) {
        int w = text_w(f, s);
        text(f, rx - w, y, s, col, rx + 2);
    }

    void pill(const AaFont& f, int x, int y, int w, int h,
              uint32_t bg, uint32_t bdr, const char* lbl, uint32_t ink) {
        fill(x, y, w, h, bg);
        rect(x, y, w, h, bdr);
        int ty = y + (h - static_cast<int>(f.line_h)) / 2;
        text_center(f, x + w / 2, ty, lbl, ink);
    }

    int draw_wrapped(const AaFont& f, int x, int y, int max_w, int max_y,
                     const char* body, uint32_t col, int skip_lines = 0, int extra_leading = 2) {
        if (!body || !body[0]) return 0;
        const int line_step = static_cast<int>(f.line_h) + extra_leading;
        int total_lines = 0;
        int cur_y = y;

        const char* p = body;
        while (*p) {
            while (*p == ' ') ++p;
            if (!*p) break;

            char line[96];
            size_t len = 0;
            const char* last_space_p = nullptr;
            size_t last_space_len = 0;

            while (*p && *p != '\n' && len + 1 < sizeof(line)) {
                line[len] = *p;
                line[len + 1] = '\0';
                if (*p == ' ') {
                    last_space_p = p;
                    last_space_len = len;
                }
                if (text_w(f, line) > max_w) {
                    if (last_space_p && last_space_len > 0) {
                        line[last_space_len] = '\0';
                        p = last_space_p + 1;
                    } else {
                        line[len] = '\0';
                    }
                    break;
                }
                ++len;
                ++p;
            }
            if (*p == '\n') ++p;
            line[len] = '\0';

            if (total_lines >= skip_lines) {
                if (cur_y + static_cast<int>(f.line_h) <= max_y) {
                    text(f, x, cur_y, line, col, x + max_w + 4);
                    cur_y += line_step;
                }
            }
            total_lines++;
        }
        return total_lines;
    }

private:
    uint32_t* fb_;
};

} // namespace mm
