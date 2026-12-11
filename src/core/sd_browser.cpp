// SPDX-License-Identifier: MIT
#include "sd_browser.h"
#include "math_util.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

namespace mm {

namespace {

bool has_wav_ext(const char* name) {
    if (!name) return false;
    size_t n = strlen(name);
    if (n < 4) return false;
    const char* ext = name + (n - 4);
    return ext[0] == '.' &&
           tolower(static_cast<unsigned char>(ext[1])) == 'w' &&
           tolower(static_cast<unsigned char>(ext[2])) == 'a' &&
           tolower(static_cast<unsigned char>(ext[3])) == 'v';
}

bool dir_exists(const char* path) {
    struct stat st = {};
    return path && path[0] && (stat(path, &st) == 0) && S_ISDIR(st.st_mode);
}

int cmp_entry(const SdBrowserEntry& a, const SdBrowserEntry& b) {
    if (a.is_dir != b.is_dir) return a.is_dir ? -1 : 1;
    return strcasecmp(a.name, b.name);
}

} // namespace

void SdBrowser::set_root(const char* sd_root) {
    root_dir_[0] = '\0';
    cur_dir_[0] = '\0';
    count_ = 0;
    cursor_ = 0;
    sel_info_[0] = '\0';
    if (!sd_root || !sd_root[0]) return;

    str_copy(root_dir_, sizeof(root_dir_), sd_root);
    size_t n = strlen(root_dir_);
    while (n > 1 && root_dir_[n - 1] == '/') root_dir_[--n] = '\0';

    // Default to standard Akai Samples folder if present, else MPC-Method/courses, else SD root
    char pref[384];
    snprintf(pref, sizeof(pref), "%s/MPC-Sample/Samples", root_dir_);
    if (dir_exists(pref)) {
        open_dir(pref);
        return;
    }
    snprintf(pref, sizeof(pref), "%s/MPC-Method/courses/01-mpc-fundamentals/samples", root_dir_);
    if (dir_exists(pref)) {
        open_dir(pref);
        return;
    }
    open_dir(root_dir_);
}

bool SdBrowser::is_at_root() const {
    return !root_dir_[0] || strcmp(cur_dir_, root_dir_) == 0;
}

bool SdBrowser::open_dir(const char* abs_dir) {
    if (!abs_dir || !abs_dir[0] || strlen(abs_dir) >= sizeof(cur_dir_)) return false;
    DIR* d = opendir(abs_dir);
    if (!d) return false;

    str_copy(cur_dir_, sizeof(cur_dir_), abs_dir);
    size_t n = strlen(cur_dir_);
    while (n > 1 && cur_dir_[n - 1] == '/') cur_dir_[--n] = '\0';

    count_ = 0;
    cursor_ = 0;

    if (!is_at_root() && count_ < kMaxEntries) {
        SdBrowserEntry& up = entries_[count_++];
        memset(&up, 0, sizeof(up));
        str_copy(up.name, sizeof(up.name), "..");
        up.is_dir = true;
    }

    struct dirent* ent;
    while ((ent = readdir(d)) != nullptr && count_ < kMaxEntries) {
        if (ent->d_name[0] == '.') continue;
        if (strlen(ent->d_name) >= sizeof(SdBrowserEntry::name)) continue;
        char full[768];
        int fn = snprintf(full, sizeof(full), "%s/%s", cur_dir_, ent->d_name);
        if (fn <= 0 || static_cast<size_t>(fn) >= sizeof(full)) continue;
        struct stat st = {};
        if (lstat(full, &st) != 0) continue; // Never follow symlinks outside sd_root!
        if (S_ISLNK(st.st_mode)) continue;

        if (S_ISDIR(st.st_mode)) {
            SdBrowserEntry& e = entries_[count_++];
            memset(&e, 0, sizeof(e));
            str_copy(e.name, sizeof(e.name), ent->d_name);
            e.is_dir = true;
        } else if (S_ISREG(st.st_mode) && has_wav_ext(ent->d_name)) {
            SdBrowserEntry& e = entries_[count_++];
            memset(&e, 0, sizeof(e));
            str_copy(e.name, sizeof(e.name), ent->d_name);
            e.is_dir = false;
            e.size_bytes = (st.st_size > 0) ? static_cast<uint64_t>(st.st_size) : 0ULL;
        }
    }
    closedir(d);

    // Keep ".." pinned at index 0, sort the rest cleanly
    int sort_start = (!is_at_root() && count_ > 0 && strcmp(entries_[0].name, "..") == 0) ? 1 : 0;
    for (int i = sort_start; i < count_; ++i) {
        for (int j = i + 1; j < count_; ++j) {
            if (cmp_entry(entries_[j], entries_[i]) < 0) {
                SdBrowserEntry tmp = entries_[i];
                entries_[i] = entries_[j];
                entries_[j] = tmp;
            }
        }
    }
    refresh_selected_info();
    return true;
}

void SdBrowser::move_cursor(int delta) {
    if (count_ <= 0 || delta == 0) return;
    cursor_ = ((cursor_ + delta) % count_ + count_) % count_;
    refresh_selected_info();
}

void SdBrowser::refresh_selected_info() {
    sel_info_[0] = '\0';
    if (count_ <= 0 || cursor_ < 0 || cursor_ >= count_) {
        str_copy(sel_info_, sizeof(sel_info_), "No WAV files in folder");
        return;
    }
    const SdBrowserEntry& e = entries_[cursor_];
    if (e.is_dir) {
        str_copy(sel_info_, sizeof(sel_info_), strcmp(e.name, "..") == 0 ? "Parent Folder" : "Folder (B3 to open)");
        return;
    }
    if (e.size_bytes > 16ULL * 1024ULL * 1024ULL) {
        str_copy(sel_info_, sizeof(sel_info_), "Too large (>16 MB limit)");
        return;
    }
    char full[768];
    int fn = snprintf(full, sizeof(full), "%s/%s", cur_dir_, e.name);
    if (fn <= 0 || static_cast<size_t>(fn) >= sizeof(full)) {
        str_copy(sel_info_, sizeof(sel_info_), "Path too long");
        return;
    }
    FILE* f = fopen(full, "rb");
    if (!f) {
        str_copy(sel_info_, sizeof(sel_info_), "Unreadable file");
        return;
    }
    uint8_t hdr[512] = {};
    size_t rd = fread(hdr, 1, sizeof(hdr), f);
    fclose(f);
    WavHeaderInfo info;
    if (!SampleStore::inspect_wav_header(hdr, rd, info, static_cast<size_t>(e.size_bytes))) {
        snprintf(sel_info_, sizeof(sel_info_), "WAV (%u KB) - B3 to load",
                 static_cast<unsigned>((e.size_bytes + 512ULL) / 1024ULL));
        return;
    }
    if (info.duration_sec > SampleStore::kMaxClipSec) {
        snprintf(sel_info_, sizeof(sel_info_), "%.1fs (trims to 15s)", info.duration_sec);
    } else {
        snprintf(sel_info_, sizeof(sel_info_), "%.1fs  %s  %uHz  %dbit",
                 info.duration_sec, info.channels == 2 ? "Stereo" : "Mono",
                 info.sample_rate, info.bits_per_sample);
    }
}

bool SdBrowser::enter_selected(char* out_wav_path, size_t cap) {
    if (out_wav_path && cap > 0) out_wav_path[0] = '\0';
    if (count_ <= 0 || cursor_ < 0 || cursor_ >= count_) return false;
    const SdBrowserEntry& e = entries_[cursor_];
    if (e.is_dir) {
        if (strcmp(e.name, "..") == 0) return go_parent();
        char next[768];
        int nn = snprintf(next, sizeof(next), "%s/%s", cur_dir_, e.name);
        if (nn <= 0 || static_cast<size_t>(nn) >= sizeof(cur_dir_)) return false;
        return open_dir(next);
    }
    if (e.size_bytes > 16ULL * 1024ULL * 1024ULL) return false;
    if (out_wav_path && cap > 0) {
        int wn = snprintf(out_wav_path, cap, "%s/%s", cur_dir_, e.name);
        if (wn <= 0 || static_cast<size_t>(wn) >= cap) {
            out_wav_path[0] = '\0';
            return false;
        }
    }
    return true;
}

bool SdBrowser::go_parent() {
    if (is_at_root()) return false;
    char parent[512];
    str_copy(parent, sizeof(parent), cur_dir_);
    char* slash = strrchr(parent, '/');
    if (!slash || slash == parent) return open_dir(root_dir_);
    *slash = '\0';
    // Never escape above root_dir_
    if (strlen(parent) < strlen(root_dir_) || strncmp(parent, root_dir_, strlen(root_dir_)) != 0) {
        return open_dir(root_dir_);
    }
    return open_dir(parent);
}

} // namespace mm
