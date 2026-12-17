#pragma once

#include <cstdint>

namespace dronesim {

// One status update from the drone. This is the data itself;
// packet.hpp (later) turns it into the 17 bytes that go over the network.
// Whole numbers in fixed units instead of float, so every field has an exact size.
struct Message {
    std::uint16_t seq{0};          // +1 for every message, wraps 65535 -> 0
    std::uint32_t time_ms{0};      // milliseconds since the sender started
    std::uint8_t battery_pct{0};   // 0..100
    std::uint16_t altitude_dm{0};  // decimeters: 123.4 m is sent as 1234
    std::uint16_t speed_cms{0};    // ground speed (horizontal), centimeters per second
    bool armed{false};             // flag bit 0
    bool gps_fix{false};           // flag bit 1
    bool camera_on{false};         // flag bit 2
};

}  // namespace dronesim
