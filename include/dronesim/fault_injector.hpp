#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>

#include "dronesim/packet.hpp"

namespace dronesim {

// Share of packets, in whole percent, that get each fault. The four must add
// up to 100 or less; whatever is left over is sent unchanged.
struct FaultConfig {
    std::uint32_t drop_pct{0};
    std::uint32_t duplicate_pct{0};
    std::uint32_t reorder_pct{0};
    std::uint32_t corrupt_pct{0};
};

// What was actually done. This is the ground truth the receiver's detection
// is compared against.
struct FaultStats {
    std::uint64_t packets_in{0};   // packets given to process()
    std::uint64_t packets_out{0};  // packets returned by process() and flush()
    std::uint64_t dropped{0};
    std::uint64_t duplicated{0};
    std::uint64_t reordered{0};    // packets that were held back
    std::uint64_t corrupted{0};
};

// The packets to send now, in this order. Never more than three: a
// duplicated packet twice, then a held packet. Fixed size, so no allocation
// per packet.
struct FaultOutput {
    std::array<PacketBytes, 3> packets{};
    std::size_t count{0};
};

// Breaks packets on purpose, on the sending side, after the CRC was computed,
// the way a real link would.
//
// For every packet one number in [0, 100) is drawn, and it picks exactly one
// fault, in this order:
//   [0, drop)                              drop: nothing is sent
//   [.., + duplicate)                      duplicate: sent twice in a row
//   [.., + reorder)                        reorder: held back, see below
//   [.., + corrupt)                        corrupt: one random bit of the 136 is flipped
//   the rest                               sent unchanged
// One fault per packet keeps the counts easy to compare with what the
// receiver detects.
//
// Reorder: the packet is held and goes out right after the next packet that
// is sent. Only one packet is held at a time. A reorder drawn while a packet
// is already held is sent as a normal packet and not counted. A dropped
// packet does not release the held one.
//
// The seed makes a run repeatable. Not thread-safe: owned by the transmit thread.
class FaultInjector {
public:
    // Throws std::invalid_argument if the percentages add up to more than 100.
    FaultInjector(FaultConfig config, std::uint32_t seed);

    // One packet in, zero to three packets out.
    FaultOutput process(const PacketBytes& packet);

    // Releases the held packet, if there is one. Call it when sending stops.
    std::optional<PacketBytes> flush();

    FaultStats stats() const { return stats_; }

private:
    FaultConfig config_;
    std::mt19937 rng_;
    std::uniform_int_distribution<std::uint32_t> percent_{0, 99};
    std::uniform_int_distribution<std::size_t> bit_{0, kPacketSize * 8 - 1};
    std::optional<PacketBytes> held_;
    FaultStats stats_{};
};

}  // namespace dronesim
