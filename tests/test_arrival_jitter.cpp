#include <chrono>
#include <cstdint>

#include "check.h"
#include "dronesim/arrival_jitter.hpp"

using namespace dronesim;
using Clock = ArrivalJitter::Clock;
using std::chrono::microseconds;
using std::chrono::milliseconds;

static const Clock::time_point t0 = Clock::time_point{} + std::chrono::hours(1);

static ArrivalJitter make() { return ArrivalJitter(milliseconds(20), milliseconds(1)); }

// Arrivals at t0 and then after each of `gaps_us`, one after the other.
template <std::size_t N>
static JitterStats run(const std::int64_t (&gaps_us)[N]) {
    ArrivalJitter j = make();
    Clock::time_point t = t0;
    j.on_arrival(t);
    for (std::int64_t gap : gaps_us) {
        t += microseconds(gap);
        j.on_arrival(t);
    }
    return j.stats();
}

static void test_nothing_measured_yet() {
    ArrivalJitter j = make();
    JitterStats s = j.stats();
    CHECK(s.intervals == 0);
    CHECK(s.min_us == 0);
    CHECK(s.max_us == 0);
    CHECK(s.mean_us == 0);
    CHECK(s.within_tolerance == 0);

    j.on_arrival(t0);  // one arrival is not a gap yet
    s = j.stats();
    CHECK(s.intervals == 0);
    CHECK(s.min_us == 0);
    CHECK(s.mean_us == 0);
}

static void test_steady_rate() {
    const std::int64_t gaps[] = {20000, 20000, 20000, 20000, 20000};
    const JitterStats s = run(gaps);
    CHECK(s.intervals == 5);
    CHECK(s.min_us == 20000);
    CHECK(s.max_us == 20000);
    CHECK(s.mean_us == 20000);
    CHECK(s.within_tolerance == 5);
}

static void test_min_max_mean() {
    const std::int64_t gaps[] = {22000, 18000, 25000, 15000};
    const JitterStats s = run(gaps);
    CHECK(s.intervals == 4);
    CHECK(s.min_us == 15000);  // not stuck at the 0 it started from
    CHECK(s.max_us == 25000);
    CHECK(s.mean_us == 20000);
    CHECK(s.within_tolerance == 0);
}

static void test_the_first_gap_sets_both_ends() {
    const std::int64_t gaps[] = {30000, 31000};
    const JitterStats s = run(gaps);
    CHECK(s.min_us == 30000);
    CHECK(s.max_us == 31000);
}

static void test_microsecond_precision() {
    const std::int64_t gaps[] = {20400, 20400, 20400};
    const JitterStats s = run(gaps);
    CHECK(s.min_us == 20400);
    CHECK(s.mean_us == 20400);
}

static void test_mean_rounds_down() {
    const std::int64_t gaps[] = {20000, 20001};
    const JitterStats s = run(gaps);
    CHECK(s.mean_us == 20000);
}

static void test_tolerance_includes_both_ends() {
    const std::int64_t gaps[] = {19000, 21000, 18999, 21001, 20500, 19500};
    const JitterStats s = run(gaps);
    CHECK(s.intervals == 6);
    CHECK(s.within_tolerance == 4);  // 19000, 21000, 20500 and 19500
}

static void test_short_gaps_are_outside_too() {
    const std::int64_t gaps[] = {0, 5000, 10000};  // a duplicate arrives right away
    const JitterStats s = run(gaps);
    CHECK(s.within_tolerance == 0);
    CHECK(s.min_us == 0);
    CHECK(s.max_us == 10000);
    CHECK(s.mean_us == 5000);
}

int main() {
    RUN(test_nothing_measured_yet);
    RUN(test_steady_rate);
    RUN(test_min_max_mean);
    RUN(test_the_first_gap_sets_both_ends);
    RUN(test_microsecond_precision);
    RUN(test_mean_rounds_down);
    RUN(test_tolerance_includes_both_ends);
    RUN(test_short_gaps_are_outside_too);
    return finish();
}
