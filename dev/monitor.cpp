#include "monitor.hpp"

#ifdef SDR_GUI

#include "radio.hpp"

#include <algorithm>
#include <cmath>

namespace sdr {
namespace {

void fft(std::array<IQ, FFT_SIZE> &a) {
    constexpr double PI = 3.14159265358979323846;
    for (int i = 1, j = 0; i < FFT_SIZE; ++i) {
        int bit = FFT_SIZE / 2;
        for (; (j & bit); bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= FFT_SIZE; len *= 2) {
        const IQ step = std::polar(1.0, -2 * PI / len);
        for (int base = 0; base < FFT_SIZE; base += len) {
            IQ factor(1, 0);
            for (int j = 0; j < len / 2; ++j) {
                IQ even = a[base + j];
                IQ odd = a[base + j + len / 2] * factor;
                a[base + j] = even + odd;
                a[base + j + len / 2] = even - odd;
                factor *= step;
            }
        }
    }
}

} 

void Monitor::update(const int16_t *data, size_t count, bool tx, size_t frame,
                     size_t valid, size_t phase) {
    std::lock_guard<std::mutex> lock(mutex);
    auto &p = plots;
    p.i.clear(); p.q.clear();
    p.filtered_i.clear(); p.filtered_q.clear();
    double power = 0;
    p.peak = 0;
    for (size_t j = 0; j < count; ++j) {
        IQ x(data[2*j], data[2*j + 1]);
        p.i.push_back(x.real());
        p.q.push_back(x.imag());
        power += std::norm(x);
        p.peak = std::max(p.peak, std::abs(x));
        if (tx) {
            const size_t within = frame ? j % frame : j + phase;
            const size_t header = frame ? HEADER : 0;
            if ((!frame || j < valid) && within >= header && (within - header) % SPS == 0) {
                p.symbol_i.push_back(x.real() / 32768);
                p.symbol_q.push_back(x.imag() / 32768);
            }
        } else {
            if (sync.push(x, gardner.load())) {
                p.symbol_i.push_back(sync.symbol.real());
                p.symbol_q.push_back(sync.symbol.imag());
            }
            p.filtered_i.push_back(sync.filtered.real() / SPS);
            p.filtered_q.push_back(sync.filtered.imag() / SPS);
        }
    }
    if (p.symbol_i.size() > 1024) {
        p.symbol_i.erase(p.symbol_i.begin(), p.symbol_i.end() - 1024);
        p.symbol_q.erase(p.symbol_q.begin(), p.symbol_q.end() - 1024);
    }
    p.timing_error = sync.error;
    p.phase = std::fmod(sync.next, SPS);
    p.rms = std::sqrt(power / count);
    p.samples += count;

    if (p.buffers++ % 8 == 0 && count >= FFT_SIZE) {
        constexpr double PI = 3.14159265358979323846;
        std::array<IQ, FFT_SIZE> spectrum{};
        for (int i = 0; i < FFT_SIZE; ++i) {
            double window = 0.5 - 0.5 * std::cos(2 * PI * i / (FFT_SIZE - 1));
            spectrum[i] = IQ(data[2*i], data[2*i + 1]) * (window / 32768);
        }
        fft(spectrum);
        std::rotate(p.waterfall.begin(), p.waterfall.begin() + FFT_SIZE, p.waterfall.end());
        for (int i = 0; i < FFT_SIZE; ++i) {
            double magnitude = std::abs(spectrum[(i + FFT_SIZE/2) % FFT_SIZE]);
            p.waterfall[p.waterfall.size() - FFT_SIZE + i] =
                20 * std::log10(magnitude / FFT_SIZE + 1e-12);
        }
    }
}

Plots Monitor::snapshot() {
    std::lock_guard<std::mutex> lock(mutex);
    return plots;
}

}

#endif
