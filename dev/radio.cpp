#include "radio.hpp"

#include "dsp.hpp"
#include "file.hpp"
#include "monitor.hpp"
#include "options.hpp"

#include <SoapySDR/Device.h>
#include <SoapySDR/Errors.h>
#include <SoapySDR/Formats.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace sdr {

std::atomic<bool> stop{false}, interrupted{false};

namespace {

constexpr long long NS_PER_SAMPLE = 1000;
constexpr long TIMEOUT_US = 1000000;

void write_header(int16_t *data, long long time_ns) {
    data[0] = data[1] = data[10] = data[11] = -1;
    const auto timestamp = static_cast<uint64_t>(time_ns);
    for (int i = 0; i < 8; ++i)
        data[2 + i] = ((timestamp >> (8 * i)) & 0xff) << 4;
}

bool write_buffer(SoapySDRDevice *sdr, SoapySDRStream *stream,
                  const std::vector<int16_t> &buffer, long long time_ns) {
    const void *buffers[] = {buffer.data()};
    int flags = SOAPY_SDR_HAS_TIME;
    const size_t count = buffer.size() / 2;
    const int written = SoapySDRDevice_writeStream(
        sdr, stream, buffers, count, &flags, time_ns, TIMEOUT_US);
    if (written == static_cast<int>(count)) return true;
    if (written < 0) std::fprintf(stderr, "TX: %s\n", SoapySDR_errToStr(written));
    else std::fprintf(stderr, "TX: записано %d из %zu отсчётов\n", written, count);
    return false;
}

void apply_gain(SoapySDRDevice *sdr, int direction, Monitor &m, double &applied) {
    const double requested = m.gain.load();
    if (requested == applied) return;
    if (SoapySDRDevice_setGain(sdr, direction, 0, requested) != 0) {
        std::fprintf(stderr, "Усиление: %s\n", SoapySDRDevice_lastError());
        m.gain = applied;
        return;
    }
    applied = requested;
}

bool transmit(SoapySDRDevice *sdr, SoapySDRStream *stream, size_t mtu,
              const Options &o, Monitor &m, double gain) {
    const auto bits = make_bits(o);
    if (bits.empty()) {
        m.error = "Сообщение TX пустое.";
        std::fprintf(stderr, "%s\n", m.error.c_str());
        return false;
    }
    const auto signal = make_signal(o, bits);
    const size_t frame = HEADER + signal.size();
    const size_t blocks = std::min<size_t>(3, mtu / frame);
    if (!o.pattern && blocks == 0) {
        m.error = "Блок " + std::to_string(frame) + " отсчётов превышает MTU "
                + std::to_string(mtu) + ".";
        std::fprintf(stderr, "%s\n", m.error.c_str());
        return false;
    }
    if (File file{std::fopen("tx_bits.txt", "w")}; file) {
        for (bool bit : bits) std::fprintf(file.get(), "%d\n", int(bit));
    }

    std::vector<int16_t> active(2 * mtu), silence(2 * mtu);
    const long long duration = static_cast<long long>(mtu) * NS_PER_SAMPLE;
    long long time_ns = SoapySDRDevice_getHardwareTime(sdr, nullptr) + 10000000;
    size_t position = 0;
    bool first = true;
    while (!stop.load() && !interrupted.load()) {
        apply_gain(sdr, SOAPY_SDR_TX, m, gain);
        const double amplitude = m.amplitude.load();
#ifdef SDR_GUI
        const size_t phase = position % SPS;
#endif
        auto put = [&](size_t i, IQ x) {
            active[2*i] = static_cast<int16_t>(x.real() * amplitude);
            active[2*i + 1] = static_cast<int16_t>(x.imag() * amplitude);
        };
        if (o.pattern) {
            for (size_t i = 0; i < mtu; ++i) {
                put(i, signal[position]);
                position = (position + 1) % signal.size();
            }
        } else {
            for (size_t b = 0; b < blocks; ++b) {
                write_header(active.data() + 2 * b * frame, time_ns);
                for (size_t i = 0; i < signal.size(); ++i)
                    put(b * frame + HEADER + i, signal[i]);
            }
        }
        if (first) {
            if (File file{std::fopen("txdata.pcm", "wb")}; file)
                std::fwrite(active.data(), sizeof(int16_t), active.size(), file.get());
            first = false;
        }
        if (!write_buffer(sdr, stream, active, time_ns)) return false;
        if (!o.pattern && !write_buffer(sdr, stream, silence, time_ns + duration))
            return false;
        time_ns += o.pattern ? duration : 2 * duration + 200000;
#ifdef SDR_GUI
        if (o.gui) m.update(active.data(), mtu, true, o.pattern ? 0 : frame, blocks * frame, phase);
#endif
    }
    return true;
}

bool receive(SoapySDRDevice *sdr, SoapySDRStream *stream, size_t mtu,
             const Options &o, Monitor &m, double gain) {
    File file(std::fopen("rxdata.pcm", "wb"));
    if (!file) { std::perror("rxdata.pcm"); return false; }
    std::vector<int16_t> buffer(2 * mtu);
    bool ok = true;
    size_t recorded = 0;
    for (size_t i = 0; !stop.load() && !interrupted.load() && (o.gui || i < 2000); ++i) {
        apply_gain(sdr, SOAPY_SDR_RX, m, gain);
        void *buffers[] = {buffer.data()};
        int flags = 0;
        long long time_ns = 0;
        const int n = SoapySDRDevice_readStream(
            sdr, stream, buffers, mtu, &flags, &time_ns, TIMEOUT_US);
        if (n == 0 || n == SOAPY_SDR_TIMEOUT) continue;
        if (n < 0) {
            std::fprintf(stderr, "RX: %s\n", SoapySDR_errToStr(n));
            if (n == SOAPY_SDR_OVERFLOW) continue;
            ok = false;
            break;
        }
        if (i < (o.gui ? 5000u : 2000u)) {
            const size_t saved = std::fwrite(buffer.data(), 2 * sizeof(int16_t), n, file.get());
            recorded += saved;
            if (saved != static_cast<size_t>(n)) { ok = false; break; }
        }
#ifdef SDR_GUI
        if (o.gui) m.update(buffer.data(), n, false);
#endif
    }
    ok = (std::fclose(file.release()) == 0) && ok;
    std::printf("RX: %zu комплексных отсчётов в rxdata.pcm\n", recorded);
    if (ok || recorded > 0) return export_symbols("rxdata.pcm") && ok;
    return false;
}

} 

bool run_radio(const Options &o, Monitor &m) {
    SoapySDRKwargs args{};
    SoapySDRKwargs_set(&args, "driver", "plutosdr");
    SoapySDRKwargs_set(&args, "uri", o.uri.c_str());
    SoapySDRKwargs_set(&args, "loopback", "0");
    auto *sdr = SoapySDRDevice_make(&args);
    SoapySDRKwargs_clear(&args);
    if (!sdr) {
        m.error = std::string("PlutoSDR: ") + SoapySDRDevice_lastError();
        std::fprintf(stderr, "%s\n", m.error.c_str());
        return false;
    }

    const int direction = o.tx ? SOAPY_SDR_TX : SOAPY_SDR_RX;
    const size_t channel = 0;
    const double gain = m.gain.load();
    bool ok = false;
    if (SoapySDRDevice_setSampleRate(sdr, direction, channel, FS) == 0 &&
        SoapySDRDevice_setFrequency(sdr, direction, channel, o.frequency, nullptr) == 0 &&
        SoapySDRDevice_setGain(sdr, direction, channel, gain) == 0) {
        auto *stream = SoapySDRDevice_setupStream(
            sdr, direction, SOAPY_SDR_CS16, &channel, 1, nullptr);
        if (stream) {
            const size_t mtu = SoapySDRDevice_getStreamMTU(sdr, stream);
            if (mtu && SoapySDRDevice_activateStream(sdr, stream, 0, 0, 0) == 0) {
                m.connected = true;
                std::printf("%s %.0f MHz, MTU %zu\n", o.tx ? "TX" : "RX", o.frequency / 1e6, mtu);
                ok = o.tx ? transmit(sdr, stream, mtu, o, m, gain)
                          : receive(sdr, stream, mtu, o, m, gain);
                SoapySDRDevice_deactivateStream(sdr, stream, 0, 0);
                m.connected = false;
            } else {
                m.error = "Ошибка активации потока или нулевой MTU.";
                std::fprintf(stderr, "%s\n", m.error.c_str());
            }
            SoapySDRDevice_closeStream(sdr, stream);
        } else {
            m.error = std::string("setupStream: ") + SoapySDRDevice_lastError();
            std::fprintf(stderr, "%s\n", m.error.c_str());
        }
    } else {
        m.error = std::string("Настройка PlutoSDR: ") + SoapySDRDevice_lastError();
        std::fprintf(stderr, "%s\n", m.error.c_str());
    }
    SoapySDRDevice_unmake(sdr);
    return ok;
}

} 
