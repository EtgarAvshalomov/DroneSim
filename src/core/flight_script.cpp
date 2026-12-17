#include "dronesim/flight_script.hpp"

namespace dronesim {

Message flight_message(std::uint32_t tick) {
    Message msg{};
    msg.seq = static_cast<std::uint16_t>(tick);
    const std::uint32_t time_ms = tick * kTickMs;
    msg.time_ms = time_ms;
    if(time_ms >= kGpsFixMs) msg.gps_fix = true;
    const std::uint32_t battery_used = time_ms / kBatteryStepMs;
    if(battery_used >= 100) msg.battery_pct = 0;
    else msg.battery_pct = static_cast<std::uint8_t>(100 - battery_used);
    const std::uint32_t cycle_time_ms = time_ms % kCycleMs;
    if(kTakeoffMs <= cycle_time_ms && cycle_time_ms < kCruiseMs) {
        msg.altitude_dm = static_cast<std::uint16_t>(kCruiseAltitudeDm * (cycle_time_ms - kTakeoffMs) / (kCruiseMs - kTakeoffMs));
        msg.speed_cms = kClimbSpeedCms;
        msg.armed = true;
    }
    else if(kCruiseMs <= cycle_time_ms && cycle_time_ms < kDescentMs) {
        msg.altitude_dm = kCruiseAltitudeDm;
        msg.speed_cms = kCruiseSpeedCms;
        msg.armed = true;
        msg.camera_on = true;
    }
    else if(kDescentMs <= cycle_time_ms && cycle_time_ms < kLandingMs) {
        msg.altitude_dm = static_cast<std::uint16_t>(kCruiseAltitudeDm * (kLandingMs - cycle_time_ms) / (kLandingMs - kDescentMs));
        msg.speed_cms = kClimbSpeedCms;
        msg.armed = true;
    }
    return msg;
}

}  // namespace dronesim
