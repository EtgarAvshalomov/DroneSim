#include <chrono>
#include <cstdint>

#include "check.h"
#include "dronesim/link_state.hpp"

using namespace dronesim;
using std::chrono::milliseconds;
using Clock = LinkMonitor::Clock;

static const Clock::time_point t0{};  // tests run on made-up time, starting here
static const milliseconds kPeriod{1000};

// One evaluation period that starts at `start`: `received` packets, 10 ms apart,
// of which the first `lost` each report one lost packet before them. Then the
// period ends and update() runs. Returns the state update() reports.
static LinkState period(LinkMonitor& m, Clock::time_point start, int received, int lost) {
    for (int i = 0; i < received; ++i) {
        m.on_packet(start + milliseconds(10 * i), i < lost ? 1u : 0u);
    }
    return m.update(start + kPeriod);
}

// ---- Waiting / Connected ----

static void test_starts_waiting_and_stays_waiting_without_packets() {
    LinkMonitor m;
    CHECK(m.state() == LinkState::Waiting);
    CHECK(m.update(t0 + milliseconds(3600 * 1000)) == LinkState::Waiting);  // no watchdog before the first packet
}

static void test_first_packet_connects() {
    LinkMonitor m;
    m.on_packet(t0, 0);
    CHECK(m.state() == LinkState::Connected);
}

static void test_clean_periods_stay_connected() {
    LinkMonitor m;
    for (int p = 0; p < 5; ++p) {
        CHECK(period(m, t0 + kPeriod * p, 50, 0) == LinkState::Connected);
    }
}

// ---- degrading, thresholds compared exactly ----

static void test_degrades_at_exactly_the_threshold() {
    LinkMonitor m;
    CHECK(period(m, t0, 16, 4) == LinkState::Degraded);  // 4 / 20 = 20%
}

static void test_just_below_the_threshold_stays_connected() {
    LinkMonitor m;
    CHECK(period(m, t0, 81, 19) == LinkState::Connected);  // 19 / 100 = 19%
}

static void test_state_changes_only_when_the_period_ends() {
    LinkMonitor m;
    for (int i = 0; i < 16; ++i) m.on_packet(t0 + milliseconds(10 * i), i < 4 ? 1u : 0u);
    CHECK(m.update(t0 + milliseconds(990)) == LinkState::Connected);
    CHECK(m.update(t0 + kPeriod) == LinkState::Degraded);
}

// ---- recovering, and hysteresis ----

static void test_recovers_at_exactly_the_threshold() {
    LinkMonitor m;
    period(m, t0, 16, 4);
    CHECK(period(m, t0 + kPeriod, 19, 1) == LinkState::Connected);  // 1 / 20 = 5%
}

static void test_just_above_the_recover_threshold_stays_degraded() {
    LinkMonitor m;
    period(m, t0, 16, 4);
    CHECK(period(m, t0 + kPeriod, 18, 1) == LinkState::Degraded);  // 1 / 19 = 5.3%
}

static void test_loss_between_the_thresholds_keeps_either_state() {
    LinkMonitor connected;
    CHECK(period(connected, t0, 90, 10) == LinkState::Connected);  // 10%
    CHECK(period(connected, t0 + kPeriod, 90, 10) == LinkState::Connected);

    LinkMonitor degraded;
    period(degraded, t0, 16, 4);
    CHECK(period(degraded, t0 + kPeriod, 90, 10) == LinkState::Degraded);
    CHECK(period(degraded, t0 + kPeriod * 2, 90, 10) == LinkState::Degraded);
}

static void test_each_period_starts_from_zero() {
    // A terrible period followed by a clean one recovers: losses do not carry over.
    LinkMonitor m;
    CHECK(period(m, t0, 10, 10) == LinkState::Degraded);
    CHECK(period(m, t0 + kPeriod, 50, 0) == LinkState::Connected);
}

// ---- watchdog ----

static void test_watchdog_fires_at_lost_timeout() {
    LinkMonitor m;
    m.on_packet(t0, 0);
    const Clock::time_point last = t0 + milliseconds(300);
    m.on_packet(last, 0);
    CHECK(m.update(last + milliseconds(999)) != LinkState::Lost);
    CHECK(m.update(last + milliseconds(1000)) == LinkState::Lost);
    CHECK(m.update(last + milliseconds(5000)) == LinkState::Lost);
}

static void test_watchdog_fires_from_degraded() {
    LinkMonitor m;
    period(m, t0, 16, 4);
    CHECK(m.state() == LinkState::Degraded);
    // last packet was at t0 + 150 ms
    CHECK(m.update(t0 + milliseconds(150 + 1000)) == LinkState::Lost);
}

static void test_packet_after_lost_degrades_not_connects() {
    LinkMonitor m;
    m.on_packet(t0, 0);
    m.update(t0 + milliseconds(2000));
    CHECK(m.state() == LinkState::Lost);
    m.on_packet(t0 + milliseconds(2500), 0);
    CHECK(m.state() == LinkState::Degraded);
}

static void test_clean_period_after_lost_connects() {
    LinkMonitor m;
    period(m, t0, 10, 10);  // heavy loss right before the outage
    m.update(t0 + milliseconds(5000));
    CHECK(m.state() == LinkState::Lost);
    const Clock::time_point back = t0 + milliseconds(6000);
    CHECK(period(m, back, 50, 0) == LinkState::Connected);
}

static void test_lost_resets_the_period() {
    // The period restarts at the packet that ends Lost, so it is judged a full
    // period later, on what arrived after the outage only.
    LinkMonitor m;
    m.on_packet(t0, 0);
    m.update(t0 + milliseconds(1500));
    CHECK(m.state() == LinkState::Lost);
    const Clock::time_point back = t0 + milliseconds(1700);
    m.on_packet(back, 0);
    m.on_packet(back + milliseconds(500), 0);
    CHECK(m.update(back + milliseconds(990)) == LinkState::Degraded);
    CHECK(m.update(back + kPeriod) == LinkState::Connected);
}

// ---- configuration ----

static void test_empty_period_changes_nothing() {
    LinkConfig cfg;
    cfg.lost_timeout = milliseconds(5000);
    LinkMonitor m(cfg);
    period(m, t0, 50, 0);
    CHECK(m.update(t0 + kPeriod * 2) == LinkState::Connected);  // no packets, no losses

    LinkMonitor d(cfg);
    period(d, t0, 16, 4);
    CHECK(d.update(t0 + kPeriod * 2) == LinkState::Degraded);
}

static void test_custom_thresholds() {
    LinkConfig cfg;
    cfg.degrade_loss_pct = 50;
    cfg.recover_loss_pct = 0;
    LinkMonitor m(cfg);
    CHECK(period(m, t0, 60, 40) == LinkState::Connected);   // 40%
    CHECK(period(m, t0 + kPeriod, 50, 50) == LinkState::Degraded);  // 50%
    CHECK(period(m, t0 + kPeriod * 2, 99, 1) == LinkState::Degraded);  // 1%
    CHECK(period(m, t0 + kPeriod * 3, 50, 0) == LinkState::Connected);  // 0%
}

int main() {
    RUN(test_starts_waiting_and_stays_waiting_without_packets);
    RUN(test_first_packet_connects);
    RUN(test_clean_periods_stay_connected);
    RUN(test_degrades_at_exactly_the_threshold);
    RUN(test_just_below_the_threshold_stays_connected);
    RUN(test_state_changes_only_when_the_period_ends);
    RUN(test_recovers_at_exactly_the_threshold);
    RUN(test_just_above_the_recover_threshold_stays_degraded);
    RUN(test_loss_between_the_thresholds_keeps_either_state);
    RUN(test_each_period_starts_from_zero);
    RUN(test_watchdog_fires_at_lost_timeout);
    RUN(test_watchdog_fires_from_degraded);
    RUN(test_packet_after_lost_degrades_not_connects);
    RUN(test_clean_period_after_lost_connects);
    RUN(test_lost_resets_the_period);
    RUN(test_empty_period_changes_nothing);
    RUN(test_custom_thresholds);
    return finish();
}
