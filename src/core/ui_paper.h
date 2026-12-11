// SPDX-License-Identifier: MIT
// "Paper & Console" 320x240 UI renderer for MPC Method OS (Warm Paper + Studio Slate themes).
#pragma once

#include "studio.h"

namespace mm {

void render_studio_frame(const Studio& studio, uint32_t* fb_xrgb8888);

} // namespace mm
