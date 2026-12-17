#include "dronesim/sender_options.hpp"

#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>

namespace dronesim {

namespace {

// The whole of `text` as a number in [min, max], or a std::invalid_argument
// that names the option.
std::uint32_t parse_number(std::string_view option, std::string_view text, std::uint32_t min,
                           std::uint32_t max) {
    std::uint32_t value = 0;
    const char* const end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || stop != end || value < min || value > max) {
        throw std::invalid_argument(std::string(option) + " needs a whole number from " +
                                    std::to_string(min) + " to " + std::to_string(max) +
                                    ", got '" + std::string(text) + "'");
    }
    return value;
}

}  // namespace

SenderOptions parse_sender_options(int argc, const char* const argv[]) {
    SenderOptions options;
    for (int i = 1; i < argc; i += 2) {
        const std::string_view option = argv[i];
        if (i + 1 >= argc) throw std::invalid_argument(std::string(option) + " needs a value");
        const std::string_view value = argv[i + 1];

        if (option == "--port") {
            options.port = static_cast<std::uint16_t>(parse_number(option, value, 1, 65535));
        } else if (option == "--drop") {
            options.faults.drop_pct = parse_number(option, value, 0, 100);
        } else if (option == "--dup") {
            options.faults.duplicate_pct = parse_number(option, value, 0, 100);
        } else if (option == "--reorder") {
            options.faults.reorder_pct = parse_number(option, value, 0, 100);
        } else if (option == "--corrupt") {
            options.faults.corrupt_pct = parse_number(option, value, 0, 100);
        } else if (option == "--count") {
            options.count = parse_number(option, value, 0, UINT32_MAX);
        } else if (option == "--seed") {
            options.seed = parse_number(option, value, 0, UINT32_MAX);
        } else {
            throw std::invalid_argument("unknown option '" + std::string(option) + "'");
        }
    }
    const FaultConfig& f = options.faults;
    if (f.drop_pct + f.duplicate_pct + f.reorder_pct + f.corrupt_pct > 100) {
        throw std::invalid_argument("--drop, --dup, --reorder and --corrupt add up to more than 100");
    }
    return options;
}

const char* sender_usage() {
    return "usage: drone_sim [--port N] [--drop P] [--dup P] [--reorder P] [--corrupt P]\n"
           "                 [--count N] [--seed N]\n"
           "  --port N      ground station port on 127.0.0.1 (default 5000)\n"
           "  --drop P      percent of packets not sent\n"
           "  --dup P       percent of packets sent twice\n"
           "  --reorder P   percent of packets sent after the next one\n"
           "  --corrupt P   percent of packets with one bit flipped\n"
           "                (the four percentages add up to 100 or less)\n"
           "  --count N     send N messages and stop (default: until Ctrl+C)\n"
           "  --seed N      fault injector seed, to repeat a run (default: random)\n";
}

}  // namespace dronesim
