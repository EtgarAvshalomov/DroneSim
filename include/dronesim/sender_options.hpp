#pragma once

#include <cstdint>
#include <optional>

#include "dronesim/fault_injector.hpp"

namespace dronesim {

constexpr std::uint16_t kDefaultPort = 5000;

// The command line of drone_sim.
struct SenderOptions {
    std::uint16_t port{kDefaultPort};      // --port: the ground station's port on 127.0.0.1
    FaultConfig faults{};                  // --drop, --dup, --reorder, --corrupt (percent)
    std::uint32_t count{0};                // --count: messages to send, 0 = until Ctrl+C
    std::optional<std::uint32_t> seed{};   // --seed: fault injector seed, random if not given
};

// Every option is "--name value" with a whole number. Throws
// std::invalid_argument, with a message meant for the user, on an unknown
// option, a missing or malformed value, a value out of range, or fault
// percentages that add up to more than 100.
// argv[0] is the program name and is skipped.
SenderOptions parse_sender_options(int argc, const char* const argv[]);

// Lists the options, for printing after a parse error.
const char* sender_usage();

}  // namespace dronesim
