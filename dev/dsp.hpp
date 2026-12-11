#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <vector>

namespace sdr {

struct Options;

using IQ = std::complex<double>;
inline constexpr double FS = 1e6;
inline constexpr int SPS = 10;

struct Gardner {
    IQ filtered{}, symbol{};
    double next = SPS - 1, error = 0;

    bool push(IQ x, bool correct);

private:
    IQ interpolate(double t) const;

    std::array<IQ, SPS> history{};
    std::array<IQ, 4 * SPS> ring{};
    IQ previous{};
    std::size_t index = 0;
    double last = 0;
    bool started = false;
};

std::vector<bool> make_bits(const Options &options);
std::vector<IQ> make_signal(const Options &o, const std::vector<bool> &bits);
bool export_symbols(const char *path);

}
