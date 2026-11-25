#pragma once

#include <chrono>
#include <cstdint>

namespace dronesim {

// Runs a loop at a fixed rate, e.g. 50 times a second (period 20 ms).
//
//     FixedRateLoop loop(20ms);
//     while (running) {
//         do_work();
//         loop.wait_next();   // sleeps until the next 20 ms boundary
//     }
//
// It sleeps until an absolute deadline (sleep_until), not for a fixed amount
// (sleep_for). With sleep_for(20ms), a loop whose work takes 5 ms would run
// every 25 ms. With deadlines, the time spent on work is subtracted
// automatically and the rate stays exact over thousands of iterations.
//
// If the work takes longer than a whole period, the deadline is missed: this is
// counted as an overrun, and the schedule restarts from now instead of firing
// several "catch-up" iterations back to back.
class FixedRateLoop {
public:
    using Clock = std::chrono::steady_clock;

    // Throws std::invalid_argument if period is zero or negative.
    explicit FixedRateLoop(std::chrono::milliseconds period);

    // Sleeps until the next deadline and moves the deadline one period ahead.
    // Returns true if the deadline was met, false if it had already passed
    // (an overrun). Never sleeps after an overrun.
    bool wait_next();

    std::chrono::milliseconds period() const { return period_; }
    std::uint64_t ticks() const { return ticks_; }        // calls to wait_next()
    std::uint64_t overruns() const { return overruns_; }  // deadlines missed

private:
    std::chrono::milliseconds period_;
    Clock::time_point next_deadline_;
    std::uint64_t ticks_{0};
    std::uint64_t overruns_{0};
};

}  // namespace dronesim
