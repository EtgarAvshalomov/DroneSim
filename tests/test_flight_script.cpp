#include <cstdint>
#include <initializer_list>

#include "check.h"
#include "dronesim/flight_script.hpp"

using namespace dronesim;

// The message at `ms` milliseconds into the run (a multiple of kTickMs).
static Message at_ms(std::uint32_t ms) { return flight_message(ms / kTickMs); }

static bool on_ground(const Message& m) {
    return m.altitude_dm == 0 && m.speed_cms == 0 && !m.armed && !m.camera_on;
}

// ---- seq and time ----

static void test_seq_and_time_follow_the_tick() {
    CHECK(flight_message(0).seq == 0);
    CHECK(flight_message(0).time_ms == 0);
    CHECK(flight_message(1).seq == 1);
    CHECK(flight_message(1).time_ms == 20);
    CHECK(flight_message(1000).time_ms == 20'000);
}

static void test_seq_wraps_but_time_keeps_counting() {
    CHECK(flight_message(65535).seq == 65535);
    CHECK(flight_message(65536).seq == 0);
    CHECK(flight_message(65537).seq == 1);
    CHECK(flight_message(65536).time_ms == 65536u * 20u);
}

// ---- phases ----

static void test_starts_on_the_ground() {
    CHECK(on_ground(at_ms(0)));
    CHECK(on_ground(at_ms(kTakeoffMs - kTickMs)));
}

static void test_climb() {
    const Message start = at_ms(kTakeoffMs);
    CHECK(start.armed);
    CHECK(start.altitude_dm == 0);
    CHECK(start.speed_cms == kClimbSpeedCms);
    CHECK(!start.camera_on);

    // Half way up: 1200 * 15000 / 30000
    CHECK(at_ms(20'000).altitude_dm == 600);
    // One tick in: 1200 * 20 / 30000 = 0.8, rounded down
    CHECK(at_ms(kTakeoffMs + 20).altitude_dm == 0);
    // Two ticks in: 1200 * 40 / 30000 = 1.6
    CHECK(at_ms(kTakeoffMs + 40).altitude_dm == 1);
    // Last tick of the climb: 1200 * 29980 / 30000 = 1199.2
    CHECK(at_ms(kCruiseMs - kTickMs).altitude_dm == 1199);
}

static void test_climb_never_goes_down() {
    std::uint16_t previous = 0;
    for (std::uint32_t ms = kTakeoffMs; ms < kCruiseMs; ms += kTickMs) {
        const std::uint16_t altitude = at_ms(ms).altitude_dm;
        CHECK(altitude >= previous);
        CHECK(altitude <= kCruiseAltitudeDm);
        previous = altitude;
    }
}

static void test_cruise() {
    for (std::uint32_t ms : {kCruiseMs, 60'000u, kDescentMs - kTickMs}) {
        const Message m = at_ms(ms);
        CHECK(m.armed);
        CHECK(m.camera_on);
        CHECK(m.altitude_dm == kCruiseAltitudeDm);
        CHECK(m.speed_cms == kCruiseSpeedCms);
    }
}

static void test_descent() {
    const Message start = at_ms(kDescentMs);
    CHECK(start.armed);
    CHECK(!start.camera_on);
    CHECK(start.altitude_dm == kCruiseAltitudeDm);
    CHECK(start.speed_cms == kClimbSpeedCms);

    CHECK(at_ms(110'000).altitude_dm == 600);
    // Last tick of the descent: 1200 * 20 / 30000 = 0.8
    CHECK(at_ms(kLandingMs - kTickMs).altitude_dm == 0);
    CHECK(at_ms(kLandingMs - kTickMs).armed);
}

static void test_lands_and_repeats() {
    CHECK(on_ground(at_ms(kLandingMs)));
    CHECK(on_ground(at_ms(kCycleMs - kTickMs)));
    // The second cycle is the same flight again.
    CHECK(on_ground(at_ms(kCycleMs)));
    CHECK(at_ms(kCycleMs + 20'000).altitude_dm == 600);
    CHECK(at_ms(kCycleMs + 60'000).camera_on);
    CHECK(at_ms(kCycleMs * 3 + 110'000).altitude_dm == 600);
}

// ---- over the whole run ----

static void test_gps_fix() {
    CHECK(!at_ms(0).gps_fix);
    CHECK(!at_ms(kGpsFixMs - kTickMs).gps_fix);
    CHECK(at_ms(kGpsFixMs).gps_fix);
    CHECK(at_ms(kCycleMs).gps_fix);  // not lost when a new cycle starts
}

static void test_battery() {
    CHECK(at_ms(0).battery_pct == 100);
    CHECK(at_ms(kBatteryStepMs - kTickMs).battery_pct == 100);
    CHECK(at_ms(kBatteryStepMs).battery_pct == 99);
    CHECK(at_ms(kBatteryStepMs * 80).battery_pct == 20);
    CHECK(at_ms(kBatteryStepMs * 100 - kTickMs).battery_pct == 1);
    CHECK(at_ms(kBatteryStepMs * 100).battery_pct == 0);
    CHECK(at_ms(kBatteryStepMs * 300).battery_pct == 0);  // stays at 0, does not wrap to 255
}

int main() {
    RUN(test_seq_and_time_follow_the_tick);
    RUN(test_seq_wraps_but_time_keeps_counting);
    RUN(test_starts_on_the_ground);
    RUN(test_climb);
    RUN(test_climb_never_goes_down);
    RUN(test_cruise);
    RUN(test_descent);
    RUN(test_lands_and_repeats);
    RUN(test_gps_fix);
    RUN(test_battery);
    return finish();
}
