#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace dronesim {

struct JitterStats {
    std::uint64_t intervals{0};         // gaps measured: one less than the arrivals
    std::int64_t min_us{0};             // shortest gap, microseconds (0 if none)
    std::int64_t max_us{0};             // longest gap
    std::int64_t mean_us{0};            // average gap, rounded down
    std::uint64_t within_tolerance{0};  // gaps no further than the tolerance from nominal
};

// Measures the time between consecutive arrivals: how steady the packet
// rate really is. With a sender at 50 Hz the nominal gap is 20 ms; the
// spread around it is the jitter.
//
// A gap counts as within tolerance when it is at least nominal - tolerance
// and at most nominal + tolerance (both ends included).
//
// Times are passed in by the caller and never go backward. Microsecond
// precision: a gap of 20.4 ms is 20400, not 20. Not thread-safe.
class ArrivalJitter {
public:
    using Clock = std::chrono::steady_clock;

    ArrivalJitter(std::chrono::microseconds nominal, std::chrono::microseconds tolerance);

    void on_arrival(Clock::time_point time);

    JitterStats stats() const;

private:
    std::chrono::microseconds nominal_;
    std::chrono::microseconds tolerance_;
    std::optional<Clock::time_point> last_{};
    std::uint64_t intervals_{0};
    std::int64_t sum_us_{0};
    std::int64_t min_us_{0};
    std::int64_t max_us_{0};
    std::uint64_t within_{0};
};

}  // namespace dronesim
