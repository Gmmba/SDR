#pragma once

#include <string>

namespace sdr {

struct Options {
    bool tx = false, qpsk = false, gui = false, pattern = false;
    double frequency = 800e6;
    std::string uri = "usb:", message = "PRIVET_SDR_2026";
};

} 
