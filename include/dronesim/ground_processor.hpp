#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "dronesim/link_state.hpp"
#include "dronesim/message.hpp"
#include "dronesim/sequence_tracker.hpp"

namespace dronesim {

constexpr std::uint8_t kLowBatteryPct = 20;  // below this, a BatteryLow event

enum class EventKind {
    LinkChanged,  // the link state changed; Event::link is the new state
    BatteryLow,   // battery dropped below kLowBatteryPct; Event::battery_pct is the value
};

struct Event {
    std::chrono::steady_clock::time_point time{};
    EventKind kind{EventKind::LinkChanged};
    LinkState link{LinkState::Waiting};
    std::uint8_t battery_pct{0};
};

struct GroundStats {
    std::uint64_t datagrams{0};    // every call to on_datagram
    std::uint64_t valid{0};        // unpacked with UnpackStatus::Ok
    std::uint64_t bad_length{0};
    std::uint64_t bad_sync{0};
    std::uint64_t bad_version{0};
    std::uint64_t bad_crc{0};
    SequenceStats sequence{};      // valid packets only
    LinkState link{LinkState::Waiting};
    std::optional<Message> last_message{};  // the newest valid message
};

// Everything the ground station does with a datagram, without threads,
// sockets or clocks: unpack it, classify its sequence number, feed the link
// monitor, and report events.
//
// Only valid packets reach the SequenceTracker and the LinkMonitor: a packet
// that fails unpack cannot be trusted, not even its sequence number. Its
// number is counted as lost when the next valid packet shows the gap.
//
// "Newest" means the sequence number was First, InOrder or Gap. Duplicate,
// Late and Stale packets are counted, but their data is older than what is
// already known, so they do not replace last_message and do not raise a
// battery alert.
//
// Battery alert: one BatteryLow event when the newest battery value goes
// below kLowBatteryPct. It is raised again only after a newest value of
// kLowBatteryPct or more was seen.
//
// Link events: one LinkChanged event every time the state of the link
// monitor changes, from on_datagram or from update.
//
// Events are appended to `events`, which is never cleared here.
// Time is passed in by the caller. Not thread-safe: owned by one thread.
class GroundProcessor {
public:
    using Clock = std::chrono::steady_clock;

    explicit GroundProcessor(LinkConfig link_config = {});

    // A datagram of `size` bytes arrived at `now`.
    void on_datagram(const std::uint8_t* data, std::size_t size, Clock::time_point now,
                     std::vector<Event>& events);

    // Runs the link monitor's watchdog and loss check. Call it regularly,
    // also when nothing arrives, or a silent link is never noticed.
    void update(Clock::time_point now, std::vector<Event>& events);

    GroundStats stats() const;

private:
    LinkMonitor link_;
    SequenceTracker tracker_;
    GroundStats stats_{};
    bool battery_alerted_{false};
};

}  // namespace dronesim
