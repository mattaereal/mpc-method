// SPDX-License-Identifier: MIT
// Safe Linux ConfigFS USB Mass Storage SD Card Access for Akai MPC Sample (AC50 1.4.0.8).
// Guarantees the microSD card is cleanly unmounted (via edisksd / umount2) before exposing
// the block device over USB-C, and cleanly detached + remounted on exit.
#pragma once

#include <stddef.h>

namespace mm {

class UsbSdAccess {
public:
    ~UsbSdAccess() { if (active_) disable(nullptr, 0); }

    bool enable(const char* sd_hint_path, char* err_out, size_t err_cap);
    bool disable(char* err_out, size_t err_cap);
    bool is_active() const { return active_; }
    const char* mountpoint() const { return mountpoint_; }

private:
    bool active_ = false;
    char disk_[32] = {};
    char part_[32] = {};
    char mountpoint_[256] = {};
    char gadget_[256] = {};
    char config_[288] = {};
    char udc_[64] = {};
};

} // namespace mm
