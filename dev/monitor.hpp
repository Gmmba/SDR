#pragma once

#include <atomic>
#include <string>

#ifdef SDR_GUI
#include "dsp.hpp"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>
#endif

namespace sdr {

#ifdef SDR_GUI
inline constexpr int FFT_SIZE = 256, WATERFALL_ROWS = 128;

struct Plots {
    std::vector<float> i, q, filtered_i, filtered_q, symbol_i, symbol_q;
    std::vector<float> waterfall = std::vector<float>(FFT_SIZE * WATERFALL_ROWS, -140);
    std::size_t buffers = 0, samples = 0;
    double timing_error = 0, phase = 0, rms = 0, peak = 0;
};
#endif

struct Monitor {
    std::atomic<double> gain, amplitude{2000};
    std::atomic<bool> gardner{true}, connected{false}, finished{false};
    std::string error;

    explicit Monitor(bool tx) : gain(tx ? -10.0 : 40.0) {}

#ifdef SDR_GUI
    void update(const std::int16_t *data, std::size_t count, bool tx, std::size_t frame = 0,
                std::size_t valid = 0, std::size_t phase = 0);
    Plots snapshot();

private:
    Gardner sync;
    std::mutex mutex;
    Plots plots;
#endif
};

} 
