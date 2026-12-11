// SPDX-License-Identifier: MIT
// Paginated strictly READ-ONLY SD card WAV browser for Akai MPC Sample (max 256 entries/dir,
// 64-byte WAV header peek, 15s/16MB safety guard, zero writes to foreign SD folders).
#pragma once

#include "types.h"
#include "math_util.h"
#include "sample_store.h"

namespace mm {

struct SdBrowserEntry {
    char name[128];
    bool is_dir;
    uint64_t size_bytes;
};

class SdBrowser {
public:
    static constexpr int kMaxEntries = 256;

    void set_root(const char* sd_root);
    bool open_dir(const char* abs_dir);
    bool enter_selected(char* out_wav_path, size_t cap);
    bool go_parent();

    void move_cursor(int delta);
    int count() const { return count_; }
    int cursor() const { return cursor_; }
    const SdBrowserEntry& entry(int i) const { return entries_[clampi(i, 0, kMaxEntries - 1)]; }
    const char* current_dir() const { return cur_dir_; }
    const char* root_dir() const { return root_dir_; }
    const char* selected_info() const { return sel_info_; }
    bool is_at_root() const;

private:
    void refresh_selected_info();

    char root_dir_[256] = {};
    char cur_dir_[512] = {};
    SdBrowserEntry entries_[kMaxEntries] = {};
    int count_ = 0;
    int cursor_ = 0;
    char sel_info_[48] = {};
};

} // namespace mm
