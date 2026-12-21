#pragma once

#include <chrono>

namespace dronesim {

// Sleeps until `deadline` with sub-millisecond accuracy.
//
// std::this_thread::sleep_until is not enough on Windows with MinGW: it
// wakes up on the ~15.6 ms system tick even after timeBeginPeriod(1), so a
// 20 ms period comes out as 15.6 or 31.2 ms. On Windows this uses a
// high-resolution waitable timer instead (Windows 10 1803 and later); if
// one cannot be created, and on other systems, it falls back to
// std::this_thread::sleep_until.
//
// Returns at once if the deadline has already passed.
void sleep_until_precise(std::chrono::steady_clock::time_point deadline);

}  // namespace dronesim
