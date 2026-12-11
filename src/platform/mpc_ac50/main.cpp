// SPDX-License-Identifier: MIT
// Akai MPC Sample 1.4.0.8 standalone entrypoint for MPC Method OS.

#include "../../core/studio.h"
#include "../../core/ui_paper.h"
#include "alsa_audio.h"
#include "drm_display.h"
#include "midi_surface.h"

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
    const char* course_dir = nullptr;
    const char* profile_path = nullptr;
    const char* project_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--course") == 0 && i + 1 < argc) course_dir = argv[++i];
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
    PowerKeyMonitor pwr;
    pwr.open_all();

    if (!display.open()) {
        fprintf(stderr, "mpc-method: DRM display failed to open\n");
        pwr.close_all();
        return 1;
    }
    surface.open();

    // Render initial Lotus Boot Splash immediately so SD card WAV loading feels instant!
    mm::render_studio_frame(studio, fb);
    display.present_xrgb8888(fb);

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
    }
    if (project_path && project_path[0]) {
        studio.load_active_project(project_path);
    }

    // Drain initial AC50 hardware SysEx 0x42 pot report (MainVolume CC 19 & K1..K3) BEFORE opening ALSA!
    for (int i = 0; i < 4; ++i) {
        surface.poll(studio);
        usleep(8000);
    }

    audio.start(&studio.dsp());

    double last_tick = now_sec();
    double last_frame = 0.0;
    constexpr double kFrameInterval = 1.0 / 30.0;

    while (!g_stop && studio.exit_action() == mm::ExitAction::None) {
        surface.poll(studio);
        if (pwr.poll_power_pressed()) {
            studio.on_button(mm::Button::Power, true);
        }

        double now = now_sec();
        float dt = static_cast<float>(now - last_tick);
        last_tick = now;
        studio.tick(dt);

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

        if (profile_path && studio.consume_profile_dirty()) {
            char jbuf[1024];
            size_t n = studio.export_profile_json(jbuf, sizeof(jbuf));
            if (n > 0) write_atomic(profile_path, jbuf, n);
        }

        usleep(4000);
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
    if (act == mm::ExitAction::PowerOff) { int rc = system("systemctl poweroff"); (void)rc; return 43; }
    return 0;
}
