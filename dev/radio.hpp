#pragma once

#include <atomic>

namespace sdr {

struct Monitor;
struct Options;

inline constexpr int HEADER = 6;

extern std::atomic<bool> stop, interrupted;

bool run_radio(const Options &o, Monitor &m);

} 
