// SPDX-License-Identifier: MIT
#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace mm {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float clampf(float v, float lo, float hi) {
    if (!isfinite(v)) return lo;
    return v < lo ? lo : (v > hi ? hi : v);
}

inline int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float fabsf_mm(float x) {
    return x < 0.0f ? -x : x;
}

inline float flush_denorm(float x) {
    return (fabsf_mm(x) < 1e-20f) ? 0.0f : x;
}

inline float semitones_to_rate(float semi) {
    return powf(2.0f, clampf(semi, -36.0f, 36.0f) / 12.0f);
}

// Transparent soft limiter: 0.00% THD up to 0.85, smooth asymptotic ceiling at 0.99
inline float soft_limit(float x) {
    float ax = fabsf_mm(x);
    if (ax <= 0.85f) return x;
    float over = ax - 0.85f;
    float shaped = 0.85f + 0.14f * (over / (over + 0.14f));
    return x < 0.0f ? -shaped : shaped;
}

inline void str_copy(char* dst, size_t cap, const char* src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (i + 1 < cap && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

inline void str_append(char* dst, size_t cap, const char* src) {
    if (!dst || !src || cap == 0) return;
    size_t len = strlen(dst);
    if (len + 1 >= cap) return;
    str_copy(dst + len, cap - len, src);
}

inline void str_append_int(char* dst, size_t cap, int v) {
    char tmp[16];
    size_t p = 0;
    unsigned int uv;
    if (v < 0) {
        str_append(dst, cap, "-");
        uv = static_cast<unsigned int>(-(v + 1)) + 1u;
    } else {
        uv = static_cast<unsigned int>(v);
    }
    if (uv == 0) {
        tmp[p++] = '0';
    } else {
        char rev[16];
        size_t r = 0;
        while (uv > 0 && r < sizeof(rev)) {
            rev[r++] = static_cast<char>('0' + (uv % 10u));
            uv /= 10u;
        }
        while (r > 0) tmp[p++] = rev[--r];
    }
    tmp[p] = '\0';
    str_append(dst, cap, tmp);
}

inline bool str_eq(const char* a, const char* b) {
    return a && b && strcmp(a, b) == 0;
}

inline uint32_t rgb32(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000u | (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

} // namespace mm
