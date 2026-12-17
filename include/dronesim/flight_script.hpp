#pragma once

#include <cstdint>

#include "dronesim/message.hpp"

namespace dronesim {

// The made-up flight the sender reports. Message number `tick` describes the
// drone at time tick * kTickMs. A pure function of `tick`: the same tick always
// gives the same message, so it can be tested without threads or clocks.
//
// The flight repeats every kCycleMs. Within one cycle (t = time in the cycle):
//
//   phase    from         to           altitude_dm               speed_cms        armed  camera_on
//   ground   0            kTakeoffMs   0                         0                no     no
//   climb    kTakeoffMs   kCruiseMs    0 -> kCruiseAltitudeDm    kClimbSpeedCms   yes    no
//   cruise   kCruiseMs    kDescentMs   kCruiseAltitudeDm         kCruiseSpeedCms  yes    yes
//   descent  kDescentMs   kLandingMs   kCruiseAltitudeDm -> 0    kClimbSpeedCms   yes    no
//   ground   kLandingMs   kCycleMs     0                         0                no     no
//
// Each phase includes its start and excludes its end. During climb and descent
// the altitude changes linearly with time, in whole decimeters, rounded down:
// climb:   kCruiseAltitudeDm * (t - kTakeoffMs) / (kCruiseMs - kTakeoffMs)
// descent: kCruiseAltitudeDm * (kLandingMs - t) / (kLandingMs - kDescentMs)
//
// Over the whole run, not per cycle:
//   seq          tick, wrapping 65535 -> 0
//   time_ms      tick * kTickMs
//   gps_fix      from kGpsFixMs on
//   battery_pct  starts at 100 and drops by 1 every kBatteryStepMs, never below 0
constexpr std::uint32_t kTickMs = 20;  // 50 messages a second

constexpr std::uint32_t kTakeoffMs = 5'000;
constexpr std::uint32_t kCruiseMs = 35'000;
constexpr std::uint32_t kDescentMs = 95'000;
constexpr std::uint32_t kLandingMs = 125'000;
constexpr std::uint32_t kCycleMs = 130'000;

constexpr std::uint16_t kCruiseAltitudeDm = 1200;  // 120 m
constexpr std::uint16_t kClimbSpeedCms = 500;      // 5 m/s
constexpr std::uint16_t kCruiseSpeedCms = 1500;    // 15 m/s

constexpr std::uint32_t kGpsFixMs = 3'000;
constexpr std::uint32_t kBatteryStepMs = 3'000;  // 100% lasts 5 minutes

Message flight_message(std::uint32_t tick);

}  // namespace dronesim
