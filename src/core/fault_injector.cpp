#include "dronesim/fault_injector.hpp"

#include <stdexcept>

namespace dronesim {

FaultInjector::FaultInjector(FaultConfig config, std::uint32_t seed) : config_(config), rng_(seed) {
    if(config_.drop_pct + config_.duplicate_pct + config_.reorder_pct + config_.corrupt_pct > 100) throw std::invalid_argument("fault percentages must add up to 100 or less");
}

FaultOutput FaultInjector::process(const PacketBytes& packet) {
    stats_.packets_in++;
    FaultOutput out;
    const std::uint32_t roll = percent_(rng_);
    const std::uint32_t drop_end = config_.drop_pct;
    const std::uint32_t duplicate_end = drop_end + config_.duplicate_pct;
    const std::uint32_t reorder_end = duplicate_end + config_.reorder_pct;
    const std::uint32_t corrupt_end = reorder_end + config_.corrupt_pct;
    if(roll < drop_end) {
        stats_.dropped++;
    }
    else if(roll < duplicate_end) {
        out.packets[out.count++] = packet;
        out.packets[out.count++] = packet;
        stats_.duplicated++;
    }
    else if(roll < reorder_end && !held_) {
        held_ = packet;
        stats_.reordered++;
    }
    else if(reorder_end <= roll && roll < corrupt_end) {
        const std::size_t bit = bit_(rng_);
        PacketBytes corruptedPacket = packet;
        corruptedPacket[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
        out.packets[out.count++] = corruptedPacket;
        stats_.corrupted++;
    }
    else out.packets[out.count++] = packet;
    if(held_ && out.count > 0) {
        out.packets[out.count++] = held_.value();
        held_.reset();
    }
    stats_.packets_out += out.count;
    return out;
}

std::optional<PacketBytes> FaultInjector::flush() {
    if(held_) {
        std::optional<PacketBytes> out = held_.value();
        held_.reset();
        stats_.packets_out++;
        return out;
    }
    return std::nullopt;
}

}  // namespace dronesim
