#pragma once

#include <cstdint>

namespace dronesim {

// What a single arriving sequence number turned out to be.
enum class SeqEvent {
    First,      // the very first packet
    InOrder,    // exactly one ahead of the highest seen so far
    Gap,        // more than one ahead: the numbers in between are counted as lost
    Duplicate,  // already received
    Late,       // behind the highest, not received before: it arrived out of order
    Stale,      // behind the window, or older than the first packet: cannot be classified
};

struct SequenceStats {
    std::uint64_t received{0};    // every call to on_packet
    std::uint64_t lost{0};        // numbers skipped by a gap and not (yet) arrived late
    std::uint64_t duplicates{0};
    std::uint64_t late{0};
    std::uint64_t stale{0};
};

// Classifies the 16-bit sequence numbers of arriving packets.
//
// Numbers wrap from 65535 to 0, so "ahead" and "behind" are decided by the
// shorter way around the circle: a number up to 32767 steps ahead of the
// highest seen is ahead, otherwise it is behind.
//
// The last kWindowSize numbers (the highest seen and the ones below it) are
// remembered as one bit each, so a packet that arrives behind can be told
// apart as Late (bit clear: it was counted lost, now it is not) or Duplicate
// (bit set). A number below the window, or below the first packet ever seen,
// was never counted lost: it is Stale and only `stale` and `received` change.
//
// Not thread-safe: owned by the single thread that processes packets.
class SequenceTracker {
public:
    static constexpr int kWindowSize = 64;

    SeqEvent on_packet(std::uint16_t seq);
    SequenceStats stats() const { return stats_; }

private:
    bool started_{false};
    std::uint16_t highest_{0};  // highest sequence number seen so far
    std::uint64_t window_{0};   // bit i set: (highest_ - i) was received
    int covered_{0};            // bits 1..covered_ of window_ are meaningful (at most kWindowSize - 1)
    SequenceStats stats_{};
};

}  // namespace dronesim
