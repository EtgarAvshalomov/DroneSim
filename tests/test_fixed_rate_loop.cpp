#include <chrono>
#include <stdexcept>
#include <thread>

#include "check.h"
#include "dronesim/fixed_rate_loop.hpp"
#include "dronesim/timer_resolution.hpp"

using dronesim::FixedRateLoop;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// Desktop timers are coarse: by default Windows wakes threads in steps of
// ~15.6 ms, and may ignore requests for a finer timer. So these tests use
// periods well above that, busy-wait for "work" (exact, unlike sleep_for),
// and allow up to one timer step of lateness.
constexpr auto kTimerSlack = 20ms;

// Simulates work that takes exactly `d`, without relying on the sleep timer.
static void busy_work(Clock::duration d) {
    const auto until = Clock::now() + d;
    while (Clock::now() < until) {
    }
}

static void test_rejects_bad_period() {
    bool threw_zero = false;
    try {
        FixedRateLoop loop(0ms);
    } catch (const std::invalid_argument&) {
        threw_zero = true;
    }
    CHECK(threw_zero);

    bool threw_negative = false;
    try {
        FixedRateLoop loop(-5ms);
    } catch (const std::invalid_argument&) {
        threw_negative = true;
    }
    CHECK(threw_negative);
}

static void test_runs_at_the_requested_rate() {
    FixedRateLoop loop(50ms);
    const auto start = Clock::now();
    for (int i = 0; i < 6; ++i) loop.wait_next();
    const auto elapsed = Clock::now() - start;
    CHECK(elapsed >= 295ms);  // 6 periods of 50 ms
    CHECK(elapsed < 300ms + kTimerSlack);
    CHECK(loop.ticks() == 6);
    CHECK(loop.overruns() == 0);
}

// The key property: time spent on work does not add up.
// With sleep_for(50ms) this loop would take 6 * (10 + 50) = 360 ms.
static void test_work_time_does_not_cause_drift() {
    FixedRateLoop loop(50ms);
    const auto start = Clock::now();
    for (int i = 0; i < 6; ++i) {
        busy_work(10ms);         // "work"
        CHECK(loop.wait_next());  // still on time
    }
    const auto elapsed = Clock::now() - start;
    CHECK(elapsed >= 295ms);
    CHECK(elapsed < 300ms + kTimerSlack);  // clearly less than sleep_for's 360 ms
    CHECK(loop.overruns() == 0);
}

static void test_overrun_is_detected() {
    FixedRateLoop loop(10ms);
    busy_work(40ms);                     // work longer than a whole period
    const auto before = Clock::now();
    CHECK(!loop.wait_next());            // deadline already missed
    CHECK(Clock::now() - before < 5ms);  // and it did not sleep
    CHECK(loop.overruns() == 1);
    CHECK(loop.ticks() == 1);
}

// After a long stall the loop must not fire several iterations back to back
// to "catch up" - it restarts the schedule from now.
static void test_no_burst_after_overrun() {
    FixedRateLoop loop(50ms);
    busy_work(200ms);   // misses about 4 deadlines
    loop.wait_next();   // overrun, returns immediately
    const auto start = Clock::now();
    for (int i = 0; i < 3; ++i) CHECK(loop.wait_next());
    const auto elapsed = Clock::now() - start;
    CHECK(elapsed >= 145ms);  // 3 real periods, not 3 instant catch-ups
    CHECK(loop.overruns() == 1);
}

// Every single period must be close to the requested one, not only the
// total. A sleep that wakes on the 15.6 ms system tick still gets the total
// right, but its periods come out as 15.6 or 31.2 ms instead of 20.
static void test_each_period_is_steady() {
    FixedRateLoop loop(20ms);
    loop.wait_next();
    auto last = Clock::now();
    const int periods = 50;
    int steady = 0;
    for (int i = 0; i < periods; ++i) {
        loop.wait_next();
        const auto now = Clock::now();
        const auto gap = now - last;
        if (gap >= 18ms && gap <= 22ms) ++steady;
        last = now;
    }
    CHECK(steady >= periods * 9 / 10);
}

int main() {
    dronesim::TimerResolution fine_timer;
    RUN(test_rejects_bad_period);
    RUN(test_runs_at_the_requested_rate);
    RUN(test_work_time_does_not_cause_drift);
    RUN(test_overrun_is_detected);
    RUN(test_no_burst_after_overrun);
    RUN(test_each_period_is_steady);
    return finish();
}
