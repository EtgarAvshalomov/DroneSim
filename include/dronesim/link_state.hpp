#pragma once

#include <chrono>
#include <cstdint>

namespace dronesim {

enum class LinkState {
    Waiting,    // no packet received yet
    Connected,
    Degraded,   // packets arrive, but too many are lost
    Lost,       // no packet for lost_timeout
};

struct LinkConfig {
    std::chrono::milliseconds lost_timeout{1000};  // watchdog: silence this long -> Lost
    std::chrono::milliseconds eval_period{1000};   // loss is measured over periods this long
    std::uint32_t degrade_loss_pct{20};            // Connected -> Degraded at this loss or more
    std::uint32_t recover_loss_pct{5};             // Degraded -> Connected at this loss or less
};

// Decides the state of the link from packet arrivals and the passage of time.
//
// Transitions:
//   Waiting   -> Connected  on the first packet
//   Connected -> Degraded   when a period ends with loss >= degrade_loss_pct
//   Degraded  -> Connected  when a period ends with loss <= recover_loss_pct
//   any but Waiting -> Lost when no packet arrived for lost_timeout (watchdog)
//   Lost      -> Degraded   on the next packet; it starts a fresh period
//
// Loss of a period = lost / (received + lost), compared in integers. Between
// the two thresholds the state stays as it is (hysteresis), so a link hovering
// around one value does not flip back and forth. A period with no packets and
// no losses changes nothing.
//
// Time is passed in by the caller instead of read from a clock, so tests can
// run hours of link time instantly. Not thread-safe: owned by one thread.
class LinkMonitor {
public:
    using Clock = std::chrono::steady_clock;

    explicit LinkMonitor(LinkConfig config = {});

    // A valid packet arrived at `now`. `lost_before` is how many packets the
    // SequenceTracker counted as lost just before it (0 unless it was a Gap).
    void on_packet(Clock::time_point now, std::uint32_t lost_before);

    // Runs the watchdog and, when a period has ended, the loss check.
    // Call it regularly (for example, from the display thread). Returns the state.
    LinkState update(Clock::time_point now);

    LinkState state() const { return state_; }

private:
    LinkConfig config_;
    LinkState state_{LinkState::Waiting};
    Clock::time_point last_packet_{};
    Clock::time_point period_start_{};
    std::uint64_t received_in_period_{0};
    std::uint64_t lost_in_period_{0};
};

}  // namespace dronesim
