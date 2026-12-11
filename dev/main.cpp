#include "dsp.hpp"
#include "gui.hpp"
#include "monitor.hpp"
#include "options.hpp"
#include "radio.hpp"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

static_assert(std::atomic<bool>::is_always_lock_free);
void on_signal(int) { sdr::interrupted = true; sdr::stop = true; }

bool parse(int argc, char **argv, sdr::Options &o) {
    if (argc < 4 || std::strcmp(argv[2], "--freq") != 0) return false;
    std::string mode = argv[1], frequency = argv[3];
    if (mode == "tx" || mode == "Tx" || mode == "--tx") o.tx = true;
    else if (mode != "rx" && mode != "Rx" && mode != "--rx") return false;
    if (frequency == "2") o.frequency = 850e6;
    else if (frequency == "3") o.frequency = 840e6;
    else if (frequency != "1") return false;
    for (int i = 4; i < argc; ++i) {
        std::string flag = argv[i];
        if (flag == "qpsk") o.qpsk = true;
        else if (flag == "bpsk") o.qpsk = false;
        else if (flag == "--gui") o.gui = true;
        else if (flag == "--pattern") o.pattern = true;
        else return false;
    }
    return !o.pattern || (o.tx && !o.qpsk);
}

}

int main(int argc, char **argv) {
    if (argc == 3 && std::strcmp(argv[1], "--offline") == 0)
        return sdr::export_symbols(argv[2]) ? EXIT_SUCCESS : EXIT_FAILURE;

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    sdr::Options options;
#ifdef SDR_GUI
    if (argc == 1 || (argc == 2 && std::strcmp(argv[1], "--gui") == 0)) {
        options.gui = true;
        return sdr::run_gui(options, false) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
#endif
    if (!parse(argc, argv, options)) {
        std::fprintf(stderr,
            "%s Tx|Rx --freq 1|2|3 [bpsk|qpsk] [--gui] [--pattern]\n"
            "%s --offline rxdata.pcm\n1 = 800 MHz, 2 = 850 MHz, 3 = 840 MHz\n",
            argv[0], argv[0]);
        return EXIT_FAILURE;
    }
    if (options.gui) {
#ifdef SDR_GUI
        return sdr::run_gui(options, true) ? EXIT_SUCCESS : EXIT_FAILURE;
#else
        std::fprintf(stderr, "Пересоберите программу с SDR_GUI\n");
        return EXIT_FAILURE;
#endif
    }
    sdr::Monitor monitor(options.tx);
    return sdr::run_radio(options, monitor) ? EXIT_SUCCESS : EXIT_FAILURE;
}
