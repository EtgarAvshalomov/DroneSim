#include "dronesim/arrival_jitter.hpp"

namespace dronesim {

ArrivalJitter::ArrivalJitter(std::chrono::microseconds nominal, std::chrono::microseconds tolerance)
    : nominal_(nominal), tolerance_(tolerance) {}

void ArrivalJitter::on_arrival(Clock::time_point time) {
    if (last_) {
        const std::int64_t gap =
            std::chrono::duration_cast<std::chrono::microseconds>(time - *last_).count();
        if (intervals_ == 0 || gap < min_us_) min_us_ = gap;
        if (intervals_ == 0 || gap > max_us_) max_us_ = gap;
        ++intervals_;
        sum_us_ += gap;
        const std::int64_t off = gap - nominal_.count();
        if (off >= -tolerance_.count() && off <= tolerance_.count()) ++within_;
    }
    last_ = time;
}

JitterStats ArrivalJitter::stats() const {
    JitterStats s;
    s.intervals = intervals_;
    s.min_us = min_us_;
    s.max_us = max_us_;
    s.mean_us = intervals_ == 0 ? 0 : sum_us_ / static_cast<std::int64_t>(intervals_);
    s.within_tolerance = within_;
    return s;
}

}  // namespace dronesim
