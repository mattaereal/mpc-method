// SPDX-License-Identifier: MIT
// Akai MPC Sample 1.4.0.8 standalone entrypoint for MPC Method OS (v1.0.0).
// Supports multi-course scanning, SD WAV browser, WAV/Stems/XPM export & safe USB SD Access.

#include "../../core/studio.h"
#include "../../core/ui_paper.h"
#include "alsa_audio.h"
#include "drm_display.h"
#include "midi_surface.h"
#include "usb_sd_access.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

double now_sec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
}

bool write_atomic(const char* path, const char* data, size_t len) {
    char tmp[1024];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(tmp)) return false;
    FILE* f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = (fwrite(data, 1, len, f) == len) && (fflush(f) == 0) && (fsync(fileno(f)) == 0);
    bool cl = (fclose(f) == 0);
    if (!ok || !cl) { unlink(tmp); return false; }
    if (rename(tmp, path) != 0) { unlink(tmp); return false; }
    return true;
}

void ensure_dir(const char* path) {
    if (!path || !path[0]) return;
    char tmp[512];
    mm::str_copy(tmp, sizeof(tmp), path);
    for (char* p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

struct PowerKeyMonitor {
    static constexpr int kMaxEv = 16;
    int fds[kMaxEv];

    PowerKeyMonitor() {
        for (int i = 0; i < kMaxEv; ++i) fds[i] = -1;
    }

    static bool has_power_key(int fd) {
        unsigned long keybits[(KEY_MAX / (8 * sizeof(unsigned long))) + 1] = {};
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keybits)), keybits) < 0) return false;
        return (keybits[KEY_POWER / (8 * sizeof(unsigned long))] &
                (1UL << (KEY_POWER % (8 * sizeof(unsigned long))))) != 0;
    }

    void open_all() {
        for (int i = 0; i < kMaxEv; ++i) {
            char p[32];
            snprintf(p, sizeof(p), "/dev/input/event%d", i);
            int fd = ::open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            if (has_power_key(fd)) fds[i] = fd;
            else ::close(fd);
        }
    }

    void close_all() {
        for (int i = 0; i < kMaxEv; ++i) {
            if (fds[i] >= 0) { ::close(fds[i]); fds[i] = -1; }
        }
    }

    bool poll_power_pressed() {
        bool hit = false;
        struct input_event ev;
        for (int i = 0; i < kMaxEv; ++i) {
            if (fds[i] < 0) continue;
            while (::read(fds[i], &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev))) {
                if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1) hit = true;
            }
        }
        return hit;
    }
};

} // namespace

int main(int argc, char** argv) {
    const char* sd_root = nullptr;
    const char* courses_dir = nullptr;
    const char* course_dir = nullptr;
    const char* profile_path = nullptr;
    const char* project_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--sd-root") == 0 && i + 1 < argc) sd_root = argv[++i];
        else if (strcmp(argv[i], "--courses-dir") == 0 && i + 1 < argc) courses_dir = argv[++i];
        else if (strcmp(argv[i], "--course") == 0 && i + 1 < argc) course_dir = argv[++i];
        else if (strcmp(argv[i], "--profile") == 0 && i + 1 < argc) profile_path = argv[++i];
        else if (strcmp(argv[i], "--project") == 0 && i + 1 < argc) project_path = argv[++i];
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    static mm::Studio studio;
    static uint32_t fb[mm::kScreenW * mm::kScreenH];
    studio.init();

    mm::DrmDisplay display;
    mm::MidiSurface surface;
    mm::AlsaAudio audio;
    mm::UsbSdAccess usb_sd;
    PowerKeyMonitor pwr;
    pwr.open_all();

    if (!display.open()) {
        fprintf(stderr, "mpc-method: DRM display failed to open\n");
        pwr.close_all();
        return 1;
    }
    surface.open();

    // Render initial Lotus Boot Splash immediately so SD WAV loading feels instant!
    mm::render_studio_frame(studio, fb);
    display.present_xrgb8888(fb);

    if (sd_root && sd_root[0]) {
        studio.set_sd_root(sd_root);
    } else if (course_dir && course_dir[0]) {
        studio.set_sd_root(course_dir);
    }
    if (courses_dir && courses_dir[0]) {
        studio.scan_courses_dir(courses_dir);
    }
    if (course_dir && course_dir[0]) {
        studio.load_course_from_dir(course_dir);
    }
    if (profile_path && profile_path[0]) {
        FILE* f = fopen(profile_path, "rb");
        if (f) {
            char buf[2048] = {};
            size_t rd = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            if (rd > 0) studio.load_profile_json(buf, rd);
        }
        // If profile points to a different installed course pack, switch to it cleanly
        if (studio.course_pack_count() > 1 && studio.profile().active_course[0]) {
            for (int i = 0; i < studio.course_pack_count(); ++i) {
                if (strcmp(studio.course_pack(i).id, studio.profile().active_course) == 0 &&
                    strcmp(studio.course_pack(i).id, studio.course().id) != 0) {
                    bool was_boot = (studio.view() == mm::ViewMode::BootSplash);
                    studio.load_course_from_dir(studio.course_pack(i).dir);
                    studio.select_lesson(studio.profile().last_lesson);
                    if (was_boot) studio.open_view(mm::ViewMode::BootSplash);
                    break;
                }
            }
        }
    }
    if (project_path && project_path[0]) {
        studio.load_active_project(project_path);
    }

    // Drain initial AC50 hardware SysEx 0x42 pot report BEFORE opening ALSA!
    for (int i = 0; i < 4; ++i) {
        surface.poll(studio);
        usleep(8000);
    }
    studio.sync_knob_targets();

    audio.start(&studio.dsp());

    double last_tick = now_sec();
    double last_frame = 0.0;
    constexpr double kFrameInterval = 1.0 / 30.0;
    bool profile_save_pending = false;

    while (!g_stop && studio.exit_action() == mm::ExitAction::None) {
        surface.poll(studio);
        if (pwr.poll_power_pressed()) {
            studio.on_button(mm::Button::Power, true);
        }

        double now = now_sec();
        float dt = static_cast<float>(now - last_tick);
        last_tick = now;
        studio.tick(dt);

        // Handle safe In-OS USB SD Card Access transitions
        if (studio.consume_usb_sd_enter()) {
            mm::render_studio_frame(studio, fb);
            display.present_xrgb8888(fb);

            if (profile_path) {
                char jbuf[1024];
                size_t n = studio.export_profile_json(jbuf, sizeof(jbuf));
                if (n > 0) write_atomic(profile_path, jbuf, n);
                profile_save_pending = false;
            }
            if (project_path) studio.save_active_project(project_path);
            sync();
            audio.stop();

            char err[64] = {};
            const char* hint = (sd_root && sd_root[0]) ? sd_root : course_dir;
            if (usb_sd.enable(hint, err, sizeof(err))) {
                studio.set_usb_sd_state(mm::UsbSdStatus::Active,
                                        "Ready! Copy files, eject on PC, press B3");
            } else {
                studio.set_usb_sd_state(mm::UsbSdStatus::Error,
                                        err[0] ? err : "Could not share SD over USB");
                studio.dsp().clear_fx_buffers();
                studio.dsp().reset_fade_in();
                audio.start(&studio.dsp());
            }
            last_tick = now_sec();
        }

        if (studio.consume_usb_sd_exit()) {
            mm::render_studio_frame(studio, fb);
            display.present_xrgb8888(fb);

            char err[64] = {};
            bool ok = usb_sd.disable(err, sizeof(err));
            if (ok) {
                if (sd_root && sd_root[0]) studio.set_sd_root(sd_root);
                else if (course_dir && course_dir[0]) studio.set_sd_root(course_dir);
                if (courses_dir && courses_dir[0]) studio.scan_courses_dir(courses_dir);
                const char* reload_dir = studio.active_course_dir()[0] ? studio.active_course_dir() : course_dir;
                if (reload_dir && reload_dir[0]) studio.load_course_from_dir(reload_dir);
            }
            studio.dsp().clear_fx_buffers();
            studio.dsp().reset_fade_in();
            audio.start(&studio.dsp());
            studio.finish_usb_sd_exit(ok, ok ? "SD Card Reconnected & Reloaded!" : err);
            last_tick = now_sec();
        }

        // Handle Export Mix, Stems & XPM request from Settings
        if (studio.consume_export_wav_request() && !usb_sd.is_active()) {
            char wav_dir[384] = {};
            if (sd_root && sd_root[0]) {
                int wn = snprintf(wav_dir, sizeof(wav_dir), "%s/MPC-Sample/Samples/MPC-Method", sd_root);
                if (wn <= 0 || static_cast<size_t>(wn) >= sizeof(wav_dir)) wav_dir[0] = '\0';
            } else if (project_path && project_path[0]) {
                mm::str_copy(wav_dir, sizeof(wav_dir), project_path);
                char* slash = strrchr(wav_dir, '/');
                if (!slash) mm::str_copy(wav_dir, sizeof(wav_dir), ".");
                else if (slash == wav_dir) mm::str_copy(wav_dir, sizeof(wav_dir), "/");
                else *slash = '\0';
            }
            if (wav_dir[0]) {
                ensure_dir(wav_dir);
                if (studio.export_stems_and_xpm(wav_dir)) {
                    studio.show_toast("Exported WAV + 4 Stems + XPM!", 2.4f);
                } else {
                    studio.show_toast("Export failed (check SD card)", 1.8f);
                }
            } else {
                studio.show_toast("Export failed (no SD path)", 1.8f);
            }
            last_tick = now_sec();
        }

        if (now - last_frame >= kFrameInterval) {
            last_frame = now;
            uint8_t pad_leds[mm::kNumPads][3];
            studio.get_pad_leds_127(pad_leds);
            surface.sync_pad_leds(pad_leds);

            uint8_t btn_leds[static_cast<int>(mm::Button::Count)];
            studio.get_button_leds(btn_leds);
            surface.sync_button_leds(btn_leds);

            mm::render_studio_frame(studio, fb);
            display.present_xrgb8888(fb);
        }

        if (studio.consume_profile_dirty()) profile_save_pending = true;
        // Defer SD fsync while playback is active to avoid sequencer jitter (fixes P1 #15!)
        if (profile_save_pending && profile_path && !usb_sd.is_active() &&
            (!studio.is_playing() || studio.view() != mm::ViewMode::Lesson)) {
            char jbuf[1024];
            size_t n = studio.export_profile_json(jbuf, sizeof(jbuf));
            if (n > 0) write_atomic(profile_path, jbuf, n);
            profile_save_pending = false;
        }

        usleep(4000);
    }

    if (usb_sd.is_active()) {
        usb_sd.disable(nullptr, 0);
    }

    mm::ExitAction act = studio.exit_action();
    if (profile_path) {
        char jbuf[1024];
        size_t n = studio.export_profile_json(jbuf, sizeof(jbuf));
        if (n > 0) write_atomic(profile_path, jbuf, n);
    }
    if (project_path) {
        studio.save_active_project(project_path);
    }

    audio.stop();
    surface.close();
    display.close();
    pwr.close_all();
    sync();

    if (act == mm::ExitAction::LaunchMpcApp) return 42;
    if (act == mm::ExitAction::Reboot) { int rc = system("systemctl reboot"); (void)rc; return 43; }
    if (act == mm::ExitAction::PowerOff) { int rc = system("systemctl poweroff"); (void)rc; return 44; }
    return 0;
}
