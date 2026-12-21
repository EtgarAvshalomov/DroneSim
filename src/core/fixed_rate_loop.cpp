#include "dronesim/fixed_rate_loop.hpp"

#include <stdexcept>

#include "dronesim/precise_sleep.hpp"

namespace dronesim {

FixedRateLoop::FixedRateLoop(std::chrono::milliseconds period) : period_(period), next_deadline_(Clock::now() + period) {
    if(period <= std::chrono::milliseconds::zero()) throw std::invalid_argument("Period must be greater than 0");
}

bool FixedRateLoop::wait_next() {
    ticks_++;
    Clock::time_point now = Clock::now();
    if(now > next_deadline_) {
        overruns_++;
        next_deadline_ = now + period_;
        return false;
    }
    sleep_until_precise(next_deadline_);
    next_deadline_ += period_;
    return true;
}

}  // namespace dronesim
