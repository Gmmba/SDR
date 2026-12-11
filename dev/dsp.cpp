#include "dsp.hpp"

#include "file.hpp"
#include "options.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <unistd.h>

namespace sdr {

IQ Gardner::interpolate(double t) const {
    const auto i = static_cast<size_t>(t);
    const double fraction = t - i;
    return ring[i % ring.size()] * (1 - fraction)
         + ring[(i + 1) % ring.size()] * fraction;
}

bool Gardner::push(IQ x, bool correct) {
    filtered += x - history[index % SPS];
    history[index % SPS] = x;
    ring[index % ring.size()] = filtered;
    if (static_cast<double>(index++) < std::ceil(next)) return false;
    symbol = interpolate(next) / 32768.0;
    if (started) {
        const IQ midpoint = interpolate((last + next) / 2) / 32768.0;
        error = std::real(std::conj(midpoint) * (symbol - previous));
    }
    started = true;
    previous = symbol;
    last = next;
    next += SPS - (correct ? std::clamp(0.02 * error, -0.5, 0.5) : 0);
    return true;
}

std::vector<bool> make_bits(const Options &options) {
    if (options.pattern) return {1, 0, 0, 1, 1, 0, 0, 1, 1, 1};
    std::vector<bool> bits;
    for (const unsigned char c : options.message)
        for (int bit = 7; bit >= 0; --bit) bits.push_back((c >> bit) & 1);
    return bits;
}

std::vector<IQ> make_signal(const Options &o, const std::vector<bool> &bits) {
    constexpr double QPSK_SCALE = 0.7071067811865475;
    std::vector<IQ> signal;
    for (size_t i = 0; i < bits.size(); i += o.qpsk ? 2 : 1) {
        const double b = bits[i] ? -1 : 1;
        IQ symbol(o.pattern ? -b : b, 0);
        if (o.qpsk) symbol = QPSK_SCALE * IQ(b, bits[i + 1] ? -1 : 1);
        signal.insert(signal.end(), SPS, symbol);
    }
    return signal;
}

bool export_symbols(const char *path) {
    File input(std::fopen(path, "rb"));
    if (!input) { std::perror(path); return false; }
    char temp[] = "symbols.txt.XXXXXX";
    const int fd = mkstemp(temp);
    if (fd < 0) { std::perror("symbols.txt"); return false; }
    File output(fdopen(fd, "w"));
    if (!output) {
        std::perror("symbols.txt");
        close(fd);
        std::remove(temp);
        return false;
    }

    Gardner sync;
    std::array<int16_t, 8192> iq{};
    bool ok = true;
    for (size_t bytes; ok && (bytes = std::fread(iq.data(), 1, sizeof iq, input.get()));) {
        if (bytes % (2 * sizeof(int16_t))) { ok = false; break; }
        for (size_t i = 0; i < bytes / sizeof(int16_t); i += 2) {
            if (sync.push(IQ(iq[i], iq[i + 1]), true) &&
                std::fprintf(output.get(), "%.9g %.9g\n", sync.symbol.real(),
                             sync.symbol.imag()) < 0) {
                ok = false;
                break;
            }
        }
    }
    ok = !std::ferror(input.get()) && ok;
    ok = (std::fclose(output.release()) == 0) && ok;
    if (ok && std::rename(temp, "symbols.txt") == 0) return true;
    std::remove(temp);
    std::fprintf(stderr, "Ошибка обработки IQ-файла или записи symbols.txt\n");
    return false;
}

}
