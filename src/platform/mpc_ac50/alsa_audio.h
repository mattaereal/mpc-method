// SPDX-License-Identifier: MIT
#pragma once

#include "../../core/dsp.h"
#include <atomic>
#include <pthread.h>

namespace mm {

class AlsaAudio {
public:
    ~AlsaAudio() { stop(); }

    bool start(DspEngine* dsp);
    void stop();

private:
    static void* thread_entry(void* arg);
    void run_loop();

    DspEngine* dsp_ = nullptr;
    void* dl_handle_ = nullptr;
    void* pcm_ = nullptr;
    pthread_t thread_{};
    bool thread_started_ = false;
    int period_frames_ = 128;
    std::atomic<bool> running_{false};
};

} // namespace mm
