// SPDX-License-Identifier: MIT
// Safe Linux ConfigFS USB Mass Storage SD Card Access for Akai MPC Sample (AC50 1.4.0.8).

#include "usb_sd_access.h"
#include "../../core/math_util.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <unistd.h>

namespace mm {

namespace {

constexpr const char* kStateFile = "/run/mpc-method-usb-sd.state";
constexpr const char* kGadgetRoot = "/sys/kernel/config/usb_gadget";
constexpr const char* kUdcClass = "/sys/class/udc";
constexpr const char* kFuncName = "mass_storage.sd";

bool write_text_file(const char* path, const char* text) {
    int fd = ::open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return false;
    size_t len = strlen(text);
    ssize_t wr = ::write(fd, text, len);
    int err = errno;
    ::close(fd);
    errno = err;
    return wr == static_cast<ssize_t>(len);
}

bool read_first_line(const char* path, char* out, size_t cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    bool ok = (fgets(out, static_cast<int>(cap), f) != nullptr);
    fclose(f);
    if (!ok) return false;
    size_t n = strlen(out);
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) {
        out[--n] = '\0';
    }
    return true;
}

bool is_safe_block_name(const char* s) {
    if (!s || !s[0]) return false;
    for (size_t i = 0; s[i]; ++i) {
        if (!isalnum(static_cast<unsigned char>(s[i]))) return false;
    }
    return true;
}

void unescape_mountinfo(const char* src, char* dst, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; src[i] && o + 1 < cap; ++i) {
        if (src[i] == '\\' && src[i + 1] >= '0' && src[i + 1] <= '7' &&
            src[i + 2] >= '0' && src[i + 2] <= '7' &&
            src[i + 3] >= '0' && src[i + 3] <= '7') {
            int val = (src[i + 1] - '0') * 64 + (src[i + 2] - '0') * 8 + (src[i + 3] - '0');
            dst[o++] = static_cast<char>(val);
            i += 3;
        } else {
            dst[o++] = src[i];
        }
    }
    dst[o] = '\0';
}

bool run_exec(const char* const argv[]) {
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        int devnull = ::open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > 2) ::close(devnull);
        }
        execvp(argv[0], const_cast<char* const*>(argv));
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool edisksd_call(const char* part_name, const char* method) {
    if (!is_safe_block_name(part_name)) return false;
    char obj_path[128];
    snprintf(obj_path, sizeof(obj_path), "/io/github/inmusicdev/edisksd/dev/%s", part_name);
    const char* argv[] = {
        "busctl", "call",
        "io.github.inmusicdev.edisksd",
        obj_path,
        "io.github.inmusicdev.edisksd.Filesystem",
        method,
        "a{sv}", "0",
        nullptr
    };
    return run_exec(argv);
}

bool derive_parent_disk(const char* part, char* disk_out, size_t cap) {
    if (!is_safe_block_name(part)) return false;
    char sys_p[128];
    snprintf(sys_p, sizeof(sys_p), "/sys/block/%s", part);
    struct stat st = {};
    if (stat(sys_p, &st) == 0 && S_ISDIR(st.st_mode)) {
        str_copy(disk_out, cap, part);
        return true;
    }
    // Strip partition suffix: mmcblk1p1 -> mmcblk1, sda1 -> sda
    str_copy(disk_out, cap, part);
    size_t n = strlen(disk_out);
    while (n > 0 && isdigit(static_cast<unsigned char>(disk_out[n - 1]))) --n;
    if (n > 1 && disk_out[n - 1] == 'p' && isdigit(static_cast<unsigned char>(disk_out[n - 2]))) {
        --n;
    }
    disk_out[n] = '\0';
    if (!is_safe_block_name(disk_out)) return false;
    snprintf(sys_p, sizeof(sys_p), "/sys/block/%s", disk_out);
    return (stat(sys_p, &st) == 0 && S_ISDIR(st.st_mode));
}

struct MountRow {
    char mp[256];
    char dev[128];
};

bool parse_mountinfo_line(const char* line, MountRow& row) {
    // Format: id parent major:minor root mountpoint opts ... - fstype source superopts
    const char* sep = strstr(line, " - ");
    if (!sep) return false;

    // Extract field 5 (mountpoint)
    const char* p = line;
    for (int f = 0; f < 4; ++f) {
        p = strchr(p, ' ');
        if (!p || p >= sep) return false;
        while (*p == ' ') ++p;
    }
    const char* mp_end = strchr(p, ' ');
    if (!mp_end || mp_end > sep) return false;
    char raw_mp[256];
    size_t mplen = static_cast<size_t>(mp_end - p);
    if (mplen >= sizeof(raw_mp)) mplen = sizeof(raw_mp) - 1;
    memcpy(raw_mp, p, mplen);
    raw_mp[mplen] = '\0';
    unescape_mountinfo(raw_mp, row.mp, sizeof(row.mp));

    // After " - ": fstype source
    const char* q = sep + 3;
    const char* fs_end = strchr(q, ' ');
    if (!fs_end) return false;
    q = fs_end + 1;
    while (*q == ' ') ++q;
    const char* dev_end = q;
    while (*dev_end && *dev_end != ' ' && *dev_end != '\n') ++dev_end;
    size_t dlen = static_cast<size_t>(dev_end - q);
    if (dlen >= sizeof(row.dev)) dlen = sizeof(row.dev) - 1;
    memcpy(row.dev, q, dlen);
    row.dev[dlen] = '\0';
    return true;
}

void find_root_disk(char* disk_out, size_t cap) {
    if (!disk_out || cap == 0) return;
    disk_out[0] = '\0';
    struct stat st = {};
    if (stat("/", &st) != 0) return;
    char linkp[96], target[256] = {};
    snprintf(linkp, sizeof(linkp), "/sys/dev/block/%u:%u", major(st.st_dev), minor(st.st_dev));
    ssize_t n = readlink(linkp, target, sizeof(target) - 1);
    if (n <= 0) return;
    target[n] = '\0';
    const char* base = strrchr(target, '/');
    base = base ? base + 1 : target;
    derive_parent_disk(base, disk_out, cap);
}

bool find_sd_mount(const char* hint_path, char* mp_out, size_t mp_cap,
                   char* part_out, size_t part_cap, char* disk_out, size_t disk_cap) {
    char root_disk[32] = {};
    find_root_disk(root_disk, sizeof(root_disk));

    FILE* f = fopen("/proc/self/mountinfo", "rb");
    if (!f) return false;

    char best_mp[256] = {};
    char best_dev[128] = {};
    size_t best_len = 0;

    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        MountRow r;
        if (!parse_mountinfo_line(line, r)) continue;
        if (!root_disk[0] && strcmp(r.mp, "/") == 0 && strncmp(r.dev, "/dev/", 5) == 0) {
            derive_parent_disk(r.dev + 5, root_disk, sizeof(root_disk));
        }
        if (strncmp(r.dev, "/dev/", 5) != 0) continue;

        size_t mpl = strlen(r.mp);
        bool matches = false;
        if (hint_path && hint_path[0] && strncmp(hint_path, r.mp, mpl) == 0 &&
            (hint_path[mpl] == '\0' || hint_path[mpl] == '/')) {
            matches = (mpl > best_len);
        } else if ((!hint_path || !hint_path[0]) && strncmp(r.mp, "/media/", 7) == 0 &&
                   strncmp(r.dev, "/dev/mmcblk", 11) == 0) {
            matches = (mpl > best_len);
        }
        if (matches && strcmp(r.mp, "/") != 0) {
            best_len = mpl;
            str_copy(best_mp, sizeof(best_mp), r.mp);
            str_copy(best_dev, sizeof(best_dev), r.dev);
        }
    }
    fclose(f);

    if (best_len == 0 || strncmp(best_dev, "/dev/", 5) != 0) return false;
    const char* part = best_dev + 5;
    char disk[32] = {};
    if (!derive_parent_disk(part, disk, sizeof(disk))) return false;
    if (root_disk[0] && strcmp(disk, root_disk) == 0) return false; // Never touch rootfs!

    str_copy(mp_out, mp_cap, best_mp);
    str_copy(part_out, part_cap, part);
    str_copy(disk_out, disk_cap, disk);
    return true;
}

bool any_disk_partition_mounted(const char* disk, char* out_mp, size_t mp_cap,
                                char* out_part, size_t part_cap) {
    FILE* f = fopen("/proc/self/mountinfo", "rb");
    if (!f) return true; // Fail-safe: never assume unmounted if mountinfo cannot be read!
    char prefix[48];
    snprintf(prefix, sizeof(prefix), "/dev/%s", disk);
    size_t plen = strlen(prefix);
    bool found = false;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        MountRow r;
        if (!parse_mountinfo_line(line, r)) continue;
        if (strncmp(r.dev, prefix, plen) == 0) {
            char next_c = r.dev[plen];
            if (next_c == '\0' || next_c == 'p' || isdigit(static_cast<unsigned char>(next_c))) {
                found = true;
                if (out_mp && mp_cap > 0) str_copy(out_mp, mp_cap, r.mp);
                if (out_part && part_cap > 0) str_copy(out_part, part_cap, r.dev + 5);
                break;
            }
        }
    }
    fclose(f);
    return found;
}

bool find_usb_gadget(char* gadget_out, size_t g_cap, char* cfg_out, size_t c_cap,
                     char* udc_out, size_t u_cap) {
    // Ensure dwc3 port is in peripheral mode if currently host/otg
    const char* dwc3_mode = "/sys/kernel/debug/usb/fcc00000.usb/mode";
    char mode_buf[32] = {};
    if (read_first_line(dwc3_mode, mode_buf, sizeof(mode_buf)) &&
        (strcmp(mode_buf, "host") == 0 || strcmp(mode_buf, "otg") == 0)) {
        write_text_file(dwc3_mode, "device\n");
        for (int i = 0; i < 30; ++i) {
            struct stat st = {};
            if (stat("/sys/class/udc/fcc00000.usb", &st) == 0) break;
            usleep(100000);
        }
    }

    DIR* d = opendir(kGadgetRoot);
    if (!d) return false;
    bool found = false;
    bool found_bound = false;
    struct dirent* ent;
    while ((ent = readdir(d)) != nullptr) {
        if (ent->d_name[0] == '.') continue;
        char gpath[256], udc_path[288];
        snprintf(gpath, sizeof(gpath), "%s/%s", kGadgetRoot, ent->d_name);
        snprintf(udc_path, sizeof(udc_path), "%s/UDC", gpath);
        struct stat st = {};
        if (stat(udc_path, &st) != 0) continue;

        char cur_udc[64] = {};
        read_first_line(udc_path, cur_udc, sizeof(cur_udc));
        bool was_bound = (cur_udc[0] != '\0');
        if (!was_bound) {
            DIR* ud = opendir(kUdcClass);
            if (ud) {
                struct dirent* ue;
                while ((ue = readdir(ud)) != nullptr) {
                    if (ue->d_name[0] == '.') continue;
                    str_copy(cur_udc, sizeof(cur_udc), ue->d_name);
                    break;
                }
                closedir(ud);
            }
        }
        if (!cur_udc[0]) continue;

        char cfgs_dir[288];
        snprintf(cfgs_dir, sizeof(cfgs_dir), "%s/configs", gpath);
        DIR* cd = opendir(cfgs_dir);
        if (!cd) continue;
        char cpath[288] = {};
        struct dirent* ce;
        while ((ce = readdir(cd)) != nullptr) {
            if (ce->d_name[0] == '.') continue;
            snprintf(cpath, sizeof(cpath), "%s/%s", cfgs_dir, ce->d_name);
            struct stat cst = {};
            if (stat(cpath, &cst) == 0 && S_ISDIR(cst.st_mode)) break;
            cpath[0] = '\0';
        }
        closedir(cd);
        if (!cpath[0]) continue;

        // Prefer already-bound active gadget over an unbound leftover
        if (!found || (was_bound && !found_bound)) {
            str_copy(gadget_out, g_cap, gpath);
            str_copy(cfg_out, c_cap, cpath);
            str_copy(udc_out, u_cap, cur_udc);
            found = true;
            found_bound = was_bound;
            if (found_bound) break;
        }
    }
    closedir(d);
    return found;
}

void remount_disk_partitions(const char* disk, const char* orig_part, const char* orig_mp) {
    sync();
    usleep(200000);
    char sys_blk[96];
    snprintf(sys_blk, sizeof(sys_blk), "/sys/block/%s", disk);
    bool tried_any = false;
    DIR* bd = opendir(sys_blk);
    if (bd) {
        size_t dlen = strlen(disk);
        struct dirent* ent;
        while ((ent = readdir(bd)) != nullptr) {
            if (strncmp(ent->d_name, disk, dlen) == 0 && ent->d_name[dlen] != '\0') {
                edisksd_call(ent->d_name, "Mount");
                tried_any = true;
            }
        }
        closedir(bd);
    }
    if (!tried_any && orig_part && orig_part[0]) {
        edisksd_call(orig_part, "Mount");
    }

    // Wait up to 3.5s for edisksd to finish remounting
    for (int i = 0; i < 35; ++i) {
        if (any_disk_partition_mounted(disk, nullptr, 0, nullptr, 0)) return;
        usleep(100000);
    }

    // Fallback direct mount if edisksd did not remount
    if (orig_part && orig_part[0] && orig_mp && orig_mp[0]) {
        char dev_path[64];
        snprintf(dev_path, sizeof(dev_path), "/dev/%s", orig_part);
        const char* argv[] = {"mount", dev_path, orig_mp, nullptr};
        run_exec(argv);
    }
}

} // namespace

bool UsbSdAccess::enable(const char* sd_hint_path, char* err_out, size_t err_cap) {
    if (active_) return true;

    disk_[0] = part_[0] = mountpoint_[0] = gadget_[0] = config_[0] = udc_[0] = '\0';

    if (!find_sd_mount(sd_hint_path, mountpoint_, sizeof(mountpoint_),
                       part_, sizeof(part_), disk_, sizeof(disk_))) {
        str_copy(err_out, err_cap, "SD card mount not found");
        return false;
    }

    if (!find_usb_gadget(gadget_, sizeof(gadget_), config_, sizeof(config_), udc_, sizeof(udc_))) {
        str_copy(err_out, err_cap, "USB gadget not available on host");
        return false;
    }

    // Step 1: Flush and unmount every mounted partition of the SD card BEFORE exporting!
    sync();
    for (int tries = 0; tries < 6; ++tries) {
        char mp[256] = {}, pnm[32] = {};
        if (!any_disk_partition_mounted(disk_, mp, sizeof(mp), pnm, sizeof(pnm))) break;
        if (!edisksd_call(pnm, "Unmount")) {
            (void)umount2(mp, 0); // Strict non-lazy unmount only!
        }
        usleep(150000);
    }

    if (any_disk_partition_mounted(disk_, nullptr, 0, nullptr, 0)) {
        remount_disk_partitions(disk_, part_, mountpoint_);
        str_copy(err_out, err_cap, "SD busy - cannot unmount safely");
        return false;
    }

    // Step 2: Persist newline-delimited recovery metadata to /run (space-safe for run.sh trap!)
    {
        FILE* sf = fopen(kStateFile, "wb");
        if (sf) {
            fprintf(sf, "%s\n%s\n%s\n%s\n%s\n", disk_, part_, gadget_, udc_, mountpoint_);
            fclose(sf);
        }
    }

    // Step 3: Reconfigure Linux ConfigFS gadget to attach mass_storage.sd LUN 0 -> /dev/<disk>
    char udc_path[300], func_dir[300], lun_rem[340], lun_ro[340], lun_file[340], link_path[340];
    snprintf(udc_path, sizeof(udc_path), "%s/UDC", gadget_);
    snprintf(func_dir, sizeof(func_dir), "%s/functions/%s", gadget_, kFuncName);
    snprintf(lun_rem, sizeof(lun_rem), "%s/lun.0/removable", func_dir);
    snprintf(lun_ro, sizeof(lun_ro), "%s/lun.0/ro", func_dir);
    snprintf(lun_file, sizeof(lun_file), "%s/lun.0/file", func_dir);
    snprintf(link_path, sizeof(link_path), "%s/%s", config_, kFuncName);

    char dev_blk[64];
    snprintf(dev_blk, sizeof(dev_blk), "/dev/%s\n", disk_);
    char udc_line[80];
    snprintf(udc_line, sizeof(udc_line), "%s\n", udc_);

    bool ok = true;
    (void)write_text_file(udc_path, "\n");
    if (mkdir(func_dir, 0755) != 0 && errno != EEXIST) ok = false;
    if (ok) (void)write_text_file(lun_rem, "1\n");
    if (ok) (void)write_text_file(lun_ro, "0\n");
    if (ok && !write_text_file(lun_file, dev_blk)) ok = false;
    if (ok) {
        (void)unlink(link_path);
        if (symlink(func_dir, link_path) != 0) ok = false;
    }
    if (ok && !write_text_file(udc_path, udc_line)) ok = false;

    if (!ok) {
        // Immediate clean rollback so USB and SD card are never left broken!
        (void)write_text_file(lun_file, "\n");
        (void)unlink(link_path);
        (void)rmdir(func_dir);
        (void)write_text_file(udc_path, udc_line);
        unlink(kStateFile);
        remount_disk_partitions(disk_, part_, mountpoint_);
        str_copy(err_out, err_cap, "USB mass storage bind failed");
        return false;
    }

    active_ = true;
    return true;
}

bool UsbSdAccess::disable(char* err_out, size_t err_cap) {
    if (!active_) return true;

    char udc_path[300], func_dir[300], lun_file[340], lun_eject[340], link_path[340];
    snprintf(udc_path, sizeof(udc_path), "%s/UDC", gadget_);
    snprintf(func_dir, sizeof(func_dir), "%s/functions/%s", gadget_, kFuncName);
    snprintf(lun_file, sizeof(lun_file), "%s/lun.0/file", func_dir);
    snprintf(lun_eject, sizeof(lun_eject), "%s/lun.0/forced_eject", func_dir);
    snprintf(link_path, sizeof(link_path), "%s/%s", config_, kFuncName);

    char udc_line[80];
    snprintf(udc_line, sizeof(udc_line), "%s\n", udc_);

    if (!write_text_file(lun_file, "\n")) {
        (void)write_text_file(lun_eject, "1\n");
        usleep(150000);
    }
    (void)write_text_file(udc_path, "\n");
    (void)unlink(link_path);
    (void)rmdir(func_dir);
    (void)write_text_file(udc_path, udc_line);

    remount_disk_partitions(disk_, part_, mountpoint_);
    unlink(kStateFile);
    active_ = false;

    if (!any_disk_partition_mounted(disk_, nullptr, 0, nullptr, 0)) {
        str_copy(err_out, err_cap, "SD remount pending - check card");
        return false;
    }
    return true;
}

} // namespace mm
